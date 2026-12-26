"""Type changes and equality suppression for UI model updates."""
import struct

from harness import SCRATCH, _MACHINES
import syms
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9


HUNK, OLD, COPY, ALLOC, FREE = (SCRATCH + i * 0x1000 for i in range(1, 6))


def setup(index, kind, bits):
    def apply(w):
        w.write(syms.va("s_modelNodePool") + 40 * index + 8, struct.pack("<i4xQ", kind, bits))
        w.u64(syms.va("s_modelStringHunk"), HUNK)
        w.u32(HUNK, index % 2)
        w.write(syms.va("s_modelAllocators") + (index % 2) * 40, struct.pack("<QQ", ALLOC, FREE))
        w.write(OLD, b"old\0")
    return apply


def notify(mu):
    index = mu.reg_read(UC_X86_REG_RCX) & 65535
    value = bytes(mu.mem_read(syms.va("s_modelNodePool") + 40 * index + 8, 16))
    text = _MACHINES[id(mu)].read_cstr(COPY) if value[0] == 5 else None
    _MACHINES[id(mu)].observed.append(("notify", index, value, text))


def allocate(mu):
    hunk, size, alignment, label = (mu.reg_read(r) for r in
                                    (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9))
    _MACHINES[id(mu)].observed.append(("alloc", hunk, size, alignment & 0xFFFFFFFF, _MACHINES[id(mu)].read_cstr(label)))
    return COPY


def release(mu):
    _MACHINES[id(mu)].observed.append(("free", mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX)))


def cases(args):
    return [{"args": [i, *a], "setup": setup(i, kind, value)} for i in (0, 1, 32, 401)
            for kind, value in ((0, 0), (1, 0), (1, 1), (3, 42), (3, 0xFFFFFFFF), (4, 0), (4, 0x3F800000),
                                (4, 0x7FC00000), (5, OLD), (5, 0)) for a in args]


FAKES = {"UI_Model_NotifySubscriptions": notify, ALLOC: allocate, FREE: release}
CASES = [
    {"symbol": "?UI_Model_GetInt@@YAHG@Z", "ret": "int", "inputs": cases([[]])},
    {"symbol": "?UI_Model_SetInt@@YA_NGH@Z", "ret": "char", "inputs": cases([[0], [-1], [42], [-2**31]]), "fakes": FAKES},
    {"symbol": "?UI_Model_SetReal@@YA_NGM@Z", "ret": "char", "fakes": FAKES,
     "inputs": cases([[("f", v)] for v in (0.0, -0.0, 1.0, 1.5, float("nan"))])},
    {"symbol": "?UI_Model_SetString@@YA_NGPEBD@Z", "ret": "char", "fakes": FAKES,
     "inputs": cases([[0], [b"\0"], [b"old\0"], [b"OLD\0"], [b"new value\0"]])},
    {"symbol": "?UI_Model_SetBool@@YA_NG_N@Z", "ret": "char", "inputs": cases([[0], [1]]), "fakes": FAKES},
]


def tree_setup(free=6, variant=0):
    def apply(w):
        from harness import TLS_BLOCK
        from test_com_stringtable import cell_hash

        w.write(TLS_BLOCK + 0x10, b"\x01")
        w.u64(TLS_BLOCK + 0x20, 0)
        w.u64(syms.va("unk_1490FC520"), 0xCAFE)
        w.write(syms.va("s_firstFreeModelNode"), struct.pack("<H", free))
        for i, (key, child, sibling) in enumerate([(b"", 0, 0), (b"global", 2, 0), (b"a", 0, 3),
                                                  (b"menu", 4, 0), (b"score", 0, 5), (b"status", 0, 0),
                                                  (b"", 0, 7), (b"", 0, 8), (b"", 0, 0)]):
            node = bytearray(40)
            struct.pack_into("<i", node, 0, cell_hash(key))
            struct.pack_into("<5H", node, 24, 0, child, i, sibling, variant if i == 3 else 0)
            w.write(syms.va("s_modelNodePool") + 40 * i, node)
        for i in range(1, 6):
            w.write(syms.va("s_subscriptionPool") + 16 * i, struct.pack("<QiHH", 0, 99 + i, 3, i + 1 if i < 5 else 0))
    return apply


def lock(name):
    def callback(mu):
        _MACHINES[id(mu)].observed.append((name, mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF))
    return callback


LOCKS = {"Sys_EnterCriticalSection": lock("enter"), "Sys_LeaveCriticalSection": lock("leave"),
         "Dvar_GetInt": lambda mu: 0}


def reset_setup(w):
    w.write(syms.va("s_subscriptionPool"), b"\xCC" * (10000 * 16))
    w.write(syms.va("s_modelNodePool"), b"\xDD" * (0x9000 * 40))
    w.write(syms.va("s_firstFreeSubscription"), b"\xAA\xAA")


CASES.extend([
    {"symbol": "?UI_Model_AllocateNode@@YAGGPEBD_N@Z", "ret": "short", "fakes": LOCKS,
     "inputs": [{"args": [parent, name, persistent], "setup": tree_setup(free)}
                for parent in (0, 1, 2) for free in (0, 6, 8) for persistent in (0, 1)
                for name in (0, b"\0", b"score\0", b"PLAYER\0", b"k" * 63 + b"\0", b"k" * 64 + b"\0")]},
    {"symbol": "?UI_Model_GetModelFromPath@@YAGGPEBD_N1@Z", "ret": "short", "fakes": LOCKS,
     "inputs": [{"args": [parent, path + b"\0", create, persist], "setup": tree_setup(free)}
                for parent in (0, 1, 3) for free in (0, 6) for create in (0, 1) for persist in (0, 1)
                for path in (b"", b"a", b"MENU", b"menu.score", b"Menu.Status", b"score", b"new.label",
                             b"menu.extra.value", b"a..value", b"trailing.")]},
    {"symbol": "?sub_142134D10@@YAXXZ", "ret": "void", "inputs": [{"args": [], "setup": reset_setup}]},
    {"symbol": "?sub_1421355D0@@YAXG@Z", "ret": "void",
     "inputs": [{"args": [i], "setup": tree_setup(variant=head)} for head in (0, 1, 2, 5) for i in range(6)]},
])


def release_tree(head, kind, value):
    def apply(w):
        tree_setup(variant=head)(w)
        for index, parent in ((2, 1), (3, 1), (4, 3), (5, 3)):
            address = syms.va("s_modelNodePool") + index * 40
            w.write(address + 24, struct.pack("<H", parent))
            w.write(address + 8, struct.pack("<i4xQ", kind, value))
        w.u64(syms.va("UI_luaVM"), SCRATCH + 0x9000)
        w.u64(syms.va("s_modelStringHunk"), HUNK)
        w.u32(HUNK, 0)
        w.write(syms.va("s_modelAllocators"), struct.pack("<QQ", ALLOC, FREE))
    return apply


def registry(write):
    def call(mu):
        args = [mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
                mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF]
        if write:
            args.append(mu.reg_read(UC_X86_REG_R9))
        _MACHINES[id(mu)].observed.append(("registry", *args))
        return 0x100000015
    return call


for function in ("UI_Model_FreeModel", "UI_Model_UnsubscribeAndFreeModel"):
    CASES.append({"symbol": f"?{function}@@YAXG@Z", "ret": "void",
                  "fakes": {**LOCKS, FREE: release, "sub_141E19DE0": registry(False), "sub_141E19EB0": registry(True)},
                  "inputs": [{"args": [i], "setup": release_tree(head, kind, value)}
                             for i in range(6) for head in (0, 1, 4)
                             for kind, value in ((3, 42), (5, OLD), (6, 0xFFFFFFFE), (6, 8))]})


def subscriptions(index, head, main, fail, quiet, detach):
    from harness import TLS_BLOCK, program_write
    vm = SCRATCH + 0x8000
    stack = SCRATCH + 0x9000

    def setup(w):
        pool = syms.va("s_subscriptionPool")
        tree_setup(variant=head)(w)
        w.u64(vm + 0x48, stack)
        w.u64(TLS_BLOCK + 0x2B0, 12345)
        w.u64(syms.va("s_mainThreadId"), 12345 if main else 99)
        w.u32(syms.va("dword_1486F0D98"), 7)
        w.u32(syms.va("s_uiWeakTableRef"), 125)
        w.u64(syms.va("unk_148DEE408"), 0x200)
        for i in range(1, 6):
            w.u64(pool + i * 16, vm)
        if head == 2:
            w.write(pool + 4 * 16 + 12, struct.pack("<H", 15))

    def call(mu):
        obj = _MACHINES[id(mu)]
        args = [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]
        top = struct.unpack("<Q", mu.mem_read(vm + 0x48, 8))[0]
        data = bytes(mu.mem_read(top - 16, 16))
        depth = bytes(mu.mem_read(syms.va("dword_1486F0D98"), 4))
        obj.observed.append(("pcall", args[0], *(x & 0xFFFFFFFF for x in args[1:]), data, depth))
        if detach:
            program_write(mu, syms.va("s_subscriptionPool") + head * 16 + 14, b"\0\0")
        return fail

    def error(mu):
        obj = _MACHINES[id(mu)]
        obj.observed.append(("error", obj.read_cstr(mu.reg_read(UC_X86_REG_RCX)), mu.reg_read(UC_X86_REG_RDX)))

    def api(name, count):
        def observe(mu):
            args = [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8)[:count]]
            _MACHINES[id(mu)].observed.append((name, args[0], *(x & 0xFFFFFFFF for x in args[1:])))
        return observe

    return {"args": [index], "setup": setup, "fakes": {
        **LOCKS, "lua_rawgeti": api("lookup", 3), "lua_remove": api("remove", 2),
        "hksi_lua_pcall": call, "Dvar_GetBool": lambda mu: quiet, "Lua_CoD_LuaStateManager_Error": error}}


CASES.append({"symbol": "?UI_Model_NotifySubscriptions@@YAXG@Z", "ret": "void",
              "inputs": [subscriptions(i, head, main, fail, quiet, detach)
                         for i in (0, 3) for head in (0, 1, 2, 5) for main in (0, 1)
                         for fail, quiet in ((0, 0), (1, 0), (1, 1)) for detach in (0, 1)]})


def init_setup(w):
    tree_setup()(w)
    reset_setup(w)
    w.u64(syms.va("unk_14310FF38"), ALLOC)


def create_hunk(mu):
    from unicorn.x86_const import UC_X86_REG_RSP
    machine = _MACHINES[id(mu)]
    buffer, size, allocator, mode = (mu.reg_read(r) for r in
                                     (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9))
    flags, label, extra = struct.unpack("<I4xQI", mu.mem_read(mu.reg_read(UC_X86_REG_RSP) + 40, 20))
    machine.observed.append(("hunk", buffer, size, allocator, mode, flags, machine.read_cstr(label), extra))
    return HUNK


def controller_key(mu):
    from harness import program_write
    fmt = _MACHINES[id(mu)].read_cstr(mu.reg_read(UC_X86_REG_R8))
    key = fmt % (mu.reg_read(UC_X86_REG_R9) & 0xFFFFFFFF)
    program_write(mu, mu.reg_read(UC_X86_REG_RCX), key + b"\0")
    return len(key)


CASES.append({"symbol": "?UI_Model_Init@@YAXXZ", "ret": "void", "limit": 4000000,
              "inputs": [{"args": [], "setup": init_setup}],
              "fakes": {**LOCKS, ALLOC: create_hunk, "Com_sprintf": controller_key,
                        "UI_Model_NotifySubscriptions": notify}})
