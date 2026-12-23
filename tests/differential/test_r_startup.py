"""Hand-written cases for the renderer's start (gfx_d3d/r_startup.cpp) and for making the device (gfx_d3d/r_device.cpp).

Direct3D, DXGI and the drivers' interfaces are model COM objects (com.py); every other callee is replaced by a recorder that
notes its arguments, descriptions by content. Memory the functions ask for comes from writable image memory, filled with
garbage, so what they write there is compared like any global; the large clears are noted instead of made.

- sub_141DC9950 / R_InitLightingData / sub_141E07710: every buffer, view and allocation in order; allocations that fail, one
  by one; $white with one mip level and several.
- FontCache_Init: made before or not, FreeType failing.
- sub_141DA7EB0: the lookup table there already or not, its texture without a resource, no meshes, each fence failing.
- sub_141DAB5A0: borderless or not, the start failing, no thread handle.
- sub_141DA8D60: no driver, no entry point, each version answer, each interface there or not, one GPU to four.
- sub_141DA8FC0: every maker; NvAPI failing at each step, the adapter among the GPUs or not; displays with and without a
  primary one; versions old and new, known and not.
- sub_141DAA790: adapters without a device or monitors, up to nine monitors, mode lists with small, unsorted and nearly equal
  entries (only lists that leave a mode: with none, or a list that fails, the original reads outside its list, B0117), no card
  at all (the error call ends it, as in the game), a remote desktop, every maker, driver features missing one by one, Windows versions around the limit, names that fill the buffer.
"""
import random
import struct

import syms
from com import ComModel
from harness import _MACHINES
from test_r_cmdbuf import Later, big, int_dvars, low, note, reg, set_dvars
from test_r_device_layer import lock_fakes
from unicorn.x86_const import (UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_RSP, UC_X86_REG_XMM1,
                               UC_X86_REG_XMM2, UC_X86_REG_XMM3)

RCX, RDX, R8, R9 = UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9
DEV, CTX, VIEW, RES, QUERY = "ID3D11Device", "ID3D11DeviceContext", "ID3D11View", "ID3D11Resource", "ID3D11Query"
FAC, ADP, OUT, UNK = "IDXGIFactory", "IDXGIAdapter", "IDXGIOutput", "IUnknown"
STAGING = "ID3D11Resource"


def stack(mu, i):  # argument i (from 4) of the call that has just been made
    return struct.unpack("<Q", bytes(mu.mem_read(reg(mu, UC_X86_REG_RSP) + 8 + 8 * i, 8)))[0]


def mem(mu, at, n):
    return bytes(mu.mem_read(at, n))


def text(mu, at):
    out = b""
    while at and (c := mem(mu, at + len(out), 1)) != b"\0":
        out += c
    return out


def place(mu, at):  # an address, or that it is on the caller's stack
    return "stack" if abs(at - reg(mu, UC_X86_REG_RSP)) < 0x4000 else at


def noted(name, *which):
    """A recorder: letters q (64 bits), i (32), h (16), b (8), s (text), "memory" (four pointers pointed at, noted one by one so that
    code is compared by what it is), a number (that many bytes pointed at)."""
    def fake(mu):
        got = []
        for i, w in enumerate(which):
            raw = reg(mu, (RCX, RDX, R8, R9)[i]) if i < 4 else stack(mu, i)
            if w == "memory":
                got += struct.unpack("<4Q", mem(mu, raw, 32))
                continue
            got.append(raw if w == "q" else raw & 0xFFFFFFFF if w == "i" else raw & 0xFFFF if w == "h" else raw & 0xFF if w == "b" else None if w is None
                       else text(mu, raw) if w == "s" else mem(mu, raw, w) if raw else None)
        note(mu, name, *got)
    return fake


def returns(value, *args):
    fake = noted(*args)

    def run(mu):
        fake(mu)
        return value
    return run


def ends(fake):
    """For a call that never returns in the game: the function under test ends there, as if it had returned."""
    def run(mu):
        fake(mu)
        mu.reg_write(UC_X86_REG_RSP, _MACHINES[id(mu)].entry_sp)
    return run


def allocator(fail=None):
    """Memory in order; every one of a size over 0x1000 at the same place. `fail`: the number of the one that isn't there."""
    count = {}

    def fake(mu):
        n = count[id(mu)] = count.get(id(mu), -1) + 1
        size = reg(mu, RCX)
        note(mu, "PMem_Alloc", size, reg(mu, RDX) & 0xFFFFFFFF, reg(mu, R9) & 0xFFFFFFFF)
        if n == fail:
            return 0
        if size > 0x1000:
            return big() + 0x400000
        at = fake.next.get(id(mu), big() + 0x1000)
        fake.next[id(mu)] = at + ((size + 31) & ~15)
        return at

    def reset(mu):
        count.pop(id(mu), None)
        fake.next.pop(id(mu), None)
    fake.next = {}
    fake.reset = reset
    return fake


def no_memset(mu):
    note(mu, "memset", reg(mu, RCX), low(mu, RDX), reg(mu, R8))
    return reg(mu, RCX)


MEMSET = "VCRUNTIME140.dll!memset"


def make_buffer(mu):
    init = reg(mu, RDX)
    note(mu, "R_CreateBufferEx", mem(mu, reg(mu, RCX), 24), mem(mu, init, 16) if init else None, place(mu, reg(mu, R8)), low(mu, R9))
    mu.mem_write(reg(mu, R8), struct.pack("<Q", 0xB0F0000 + len(_MACHINES[id(mu)].observed)))


SIGS = {(DEV, 0x18): "ppp", (DEV, 0x28): "ppp", (DEV, 0x38): "ppp", (DEV, 0x40): "ppp", (DEV, 0xC0): "pp", (DEV, 0x00): "pp",
        (VIEW, 0x38): "p", (VIEW, 0x10): "", (RES, 0x10): "", (CTX, 0x170): "piiiipip", (CTX, 0xC0): "i", (UNK, 0x10): "",
        (UNK, 0x60): "i", (FAC, 0x60): "ip", (FAC, 0x10): "", (ADP, 0x10): "", (ADP, 0x38): "ip", (ADP, 0x40): "p", (OUT, 0x38): "p",
        (OUT, 0x40): "iipp", (OUT, 0x10): "", (DEV, 0x10): "", (CTX, 0x10): ""}
DUMPS = {(DEV, 0x18): {0: 24}, (DEV, 0x28): {0: 44}, (DEV, 0x38): {1: 24}, (DEV, 0x40): {1: 20}, (DEV, 0xC0): {0: 8}, (DEV, 0x00): {0: 16}}


def out(i, kind):
    def result(call):
        call.out_object(i, kind)
        return 0
    return result


def world(w, results=None, resource=True):
    def get_resource(call):
        if resource:
            call.out_object(0, RES)

    m = ComModel(SIGS, {(DEV, 0x18): out(2, RES), (DEV, 0x28): out(2, RES), (DEV, 0x38): out(2, VIEW), (DEV, 0x40): out(2, VIEW),
                        (DEV, 0xC0): out(1, QUERY), (VIEW, 0x38): get_resource, **(results or {})}, DUMPS)
    m.install(w.m)
    w.u64(syms.va("dx_device"), m.new(DEV))
    w.u64(syms.va("dx_context"), m.new(CTX))
    return m


def garbage(w, size=0x8000):
    w.write(big(), random.Random(5).randbytes(size))


def dirty(*globals_):
    """Setup that leaves garbage in globals the function is to fill, so that a zero it writes shows."""
    def fill(w, *_):
        for name, size in globals_:
            w.write(syms.va(name), b"\xCC" * size)
    return fill


GFX_BUFFER = noted("R_CreateGfxBuffer", "q", "i", "q", "i", "i", "b", "b")
STATISTICS = noted("sub_141DD34C0", "q", 24, "i")
IMAGE_SETUP = noted("Image_Setup", "q", "i", "i", "i", "i", "i", "i")


# ---- buffers --------------------------------------------------------------------------------------------------
def buffer_case(symbol, seeds, extra, setup_more=None, limit=2_000_000):
    inputs = []
    for fail in seeds:
        memory = allocator(fail)

        def setup(w, memory=memory, fail=fail):
            memory.reset(w.m.mu)
            m = world(w)
            garbage(w)
            if setup_more:
                setup_more(w, m, fail)
        inputs.append({"args": [], "setup": setup, "fakes": {"_PMem_Alloc": memory}})
    return {"symbol": symbol, "ret": "void", "inputs": inputs, "limit": limit,
            "fakes": {**lock_fakes(), MEMSET: no_memset, "?R_CreateBufferEx@@YAXPEBX0PEAPEAXH@Z": make_buffer, "sub_141DD34C0": STATISTICS,
                      "?R_CreateGfxBuffer@@YAXPEAUGfxBuffer@@IPEBXHH_N2@Z": GFX_BUFFER, **extra}}


def quad(mu):
    note(mu, "R_SetQuadMesh", reg(mu, RCX), *[low(mu, r) for r in (UC_X86_REG_XMM1, UC_X86_REG_XMM2, UC_X86_REG_XMM3)],
         *[stack(mu, i) & 0xFFFFFFFF for i in range(4, 9)])


def white(w, m, fail):
    dirty(("unk_14A503FA0", 4 * 0x11A0), ("unk_14A503F40", 0x60), ("unk_14A503A60", 0x60), ("unk_15488FA50", 0xA0), ("unk_15488F9B0", 0xA0),
          ("unk_1486C3970", 0x108))(w)
    at = big() + 0x800
    w.write(at, bytes(0x108))
    w.u64(at + 0xA8, m.new(VIEW))
    w.write(at + 0xC4, struct.pack("<HH", 8, 4))
    w.write(at + 0xD0, bytes([(fail or 0) % 4, 0, 7]))
    w.u32(at + 0xF0, 0x1C)
    w.u64(syms.va("unk_1486C3970") + 0xA8, m.new(VIEW))


# ---- the glyph cache ------------------------------------------------------------------------------------------
def font_inputs():
    result = []
    for made, fails in ((False, 0), (True, 0), (False, 1), (False, 7)):
        def setup(w, made=made):
            world(w)
            w.u64(syms.va("unk_150446E68"), 0x1234 if made else 0)
            w.u64(syms.va("unk_14310FEC0"), syms.va("sub_141DA93E0"))  # a function the test can stand in for

        result.append({"args": [], "setup": setup, "fakes": {
            "sub_141DA93E0": returns(0x9990, "heap", "q", "i", "i", "i", "q", "s", "i"),
            "FT_New_Library": returns(fails, "FT_New_Library", "memory", "q")}})
    return result


# ---- 141DA7EB0 -------------------------------------------------------------------------------------------------
def resources_inputs():
    result = []
    for there, resource, plain, fail in ((True, True, 0, None), (False, True, 0, None), (False, False, 1, None), (True, True, 1, 0), (False, True, 0, 7),
                                         (False, True, 0, 3)):
        memory = allocator()
        state = {}

        def query(call, fail=fail, state=state):
            n = state["n"] = state.get("n", -1) + 1
            if n == fail:
                return 0x80070057
            call.out_object(1, QUERY)
            return 0

        def setup(w, there=there, resource=resource, plain=plain, memory=memory, state=state, query=query):
            memory.reset(w.m.mu)
            state.clear()
            m = world(w, {(DEV, 0xC0): query}, resource)
            garbage(w)
            w.write(syms.va("unk_143B1F343"), bytes([plain]))
            w.u64(syms.va("unk_14FEB3A30") + 0xA8, m.new(VIEW) if there else 0)
            w.u64(syms.va("unk_14FE33198"), m.new(VIEW) if there else 0)
            dirty(("unk_148C14060", 0x158), ("occlusionQueryArray", 40 * 0x38), ("unk_1484B2B00", 0x40), ("gfxBuf_dynamicVertexBuffer", 0x18),
                  ("unk_14A32C1E0", 0x10), ("unk_150446E7B", 1), ("unk_1548A2C88", 8))(w)
            for i, n in enumerate(("vidConfig_sceneWidth", "vidConfig_sceneHeight", "vidConfig_displayWidth", "vidConfig_displayHeight")):
                w.u32(syms.va(n), 100 + i)
            w.u32(syms.va("unk_1486F0F58"), 5)

            w.m.lut = m.new(VIEW)

        def setup_image(mu):  # makes the lookup table's texture
            IMAGE_SETUP(mu)
            mu.mem_write(reg(mu, RCX) + 0xA8, struct.pack("<Q", _MACHINES[id(mu)].lut))

        def noise(mu):
            at = reg(mu, RCX)
            note(mu, "sub_14156A7D0", struct.unpack("<Q", mem(mu, at, 8))[0], struct.unpack("<Q", mem(mu, at + 0x38, 8))[0] - at)

        def raw(mu):
            note(mu, "sub_141D7F210", struct.unpack("<Q", mem(mu, reg(mu, RDX), 8))[0], mem(mu, reg(mu, R8), 4))

        def clock(mu):
            note(mu, "clock")
            mu.mem_write(reg(mu, RCX), struct.pack("<Q", 0x123456789AB))
            return 1

        result.append({"args": [], "setup": setup, "fakes": {
            "_PMem_Alloc": memory, "Image_Setup": setup_image, "sub_14156A7D0": noise, "?sub_141D7F210@@YAXPEAXPEBQEBXPEBH@Z": raw,
            "KERNEL32.dll!QueryPerformanceCounter": clock}})
    return result


# ---- 141DAB5A0 -------------------------------------------------------------------------------------------------
def start_inputs():
    result = []
    for mode, made, handle in ((0, 1, 0x77), (2, 1, 0x77), (1, 1, 0), (2, 0, 0x77)):
        def setup(w, handle=handle):
            world(w)
            set_dvars(w, ["r_fullscreen"])
            dirty(("unk_14F2B48B6", 1), ("unk_14A333F7C", 4))(w)
            w.u32(syms.va("vidConfig_displayWidth"), 1920)
            w.u32(syms.va("vidConfig_displayHeight"), 1080)
            w.u64(syms.va("backEndData"), 0x4321)
            w.u64(syms.va("sys_threadHandle") + 15 * 8, handle)
            w.u64(syms.va("unk_1486EFA90"), 0x5A5A0)
            w.u64(syms.va("unk_1486EFAA8"), 0x5A5A8)
            w.write(syms.va("gfxCmdBufSourceState") + 0x22D8, b"\xCC" * 16)
            w.write(syms.va("unk_1484B11A0"), b"\xCC" * 0x1960)
            w.write(syms.va("unk_143B10F80"), b"\xCC" * 0x22D0)

        def restart(mu):
            state = reg(mu, RCX)
            note(mu, "sub_141DF1770", state, reg(mu, RDX), reg(mu, R8), mem(mu, state + 0x40B8, 8), mem(mu, reg(mu, R8), 0x1960))
            mu.mem_write(state + 0x22D8, b"\xEE" * 16)

        result.append({"args": [0x5150], "setup": setup, "fakes": {
            "Dvar_GetInt": int_dvars({0: mode}), "?sub_141DA7EB0@@YA_NXZ": returns(made, "sub_141DA7EB0"), "?sub_141DF1770@@YAXPEAD0PEAX@Z": restart,
            "KERNEL32.dll!CreateEventA": returns(0x808, "CreateEventA", "q", "i", "i", "q"),
            "KERNEL32.dll!ResumeThread": returns(1, "ResumeThread", "q")}})
    return result


# ---- AMD's extension ------------------------------------------------------------------------------------------
AMD_SIGS = {(kind, 0x18 if kind == UNK else 0): "p" for kind in (UNK,)}
AMD_SIGS.update({(UNK, 0x08): "", (UNK, 0x18): "p", (UNK, 0x20): "i", (OUT, 0x08): "", (OUT, 0x28): "p", (ADP, 0x20): "i", (ADP, 0x28): "",
                 (ADP, 0x08): "", (FAC, 0x48): "", (FAC, 0x20): "", (FAC, 0x08): ""})


def amd_inputs():
    result = []
    cases = [dict(), dict(module=0), dict(entry=0), dict(hr=-1), dict(none=True), dict(version=(0, 9)), dict(version=(1, 1)), dict(version=(1, 2)),
             dict(version_hr=0x80004005), dict(overlap=(0, 5)), dict(overlap=(1, 1)), dict(overlap=(1, 7)), dict(overlap_hr=0x80004005),
             dict(missing=(15,)), dict(missing=(20,)), dict(missing=(21,)), dict(missing=(15, 20, 21)), dict(wanted=False), dict(codes=1)]
    cases += [dict(gpus=n) for n in range(6)]
    for c in cases:
        def setup(w, c=c):
            def version(which, key):
                def run(call):
                    call.write(call.arg(0), struct.pack("<II", *c.get(which, (2, 0))))
                    return c.get(key, 0)
                return run

            def interface(call):
                kind = {15: OUT, 20: FAC, 21: ADP}[call.arg(0)]
                return 0 if call.arg(0) in c.get("missing", ()) else call.model.new(kind, call.mu)

            m = ComModel(AMD_SIGS, {(UNK, 0x18): version("version", "version_hr"), (OUT, 0x28): version("overlap", "overlap_hr"),
                                    (UNK, 0x20): interface, (ADP, 0x20): lambda call: c.get("codes", 0), (FAC, 0x48): lambda call: c.get("gpus", 2)})
            m.install(w.m)
            w.m.amd = 0 if c.get("none") else m.new(UNK)
            set_dvars(w, ["unk_1486BF140"])
            for n in ("unk_1486F0E60", "unk_1486F0E68", "unk_1486F0E70", "unk_1486F0E78"):
                w.u64(syms.va(n), 0x99)

        def create(mu, c=c):
            note(mu, "AmdDxExtCreate11", reg(mu, RCX))
            mu.mem_write(reg(mu, RDX), struct.pack("<Q", _MACHINES[id(mu)].amd))
            return c.get("hr", 0) & 0xFFFFFFFF

        result.append({"args": [0xDE71CE], "setup": setup, "fakes": {
            "KERNEL32.dll!GetModuleHandleA": returns(c.get("module", 0x51), "GetModuleHandleA", "s"),
            "KERNEL32.dll!GetProcAddress": lambda mu, c=c: (note(mu, "GetProcAddress", reg(mu, RCX), text(mu, reg(mu, RDX))),
                                                         syms.va("sub_141DA93E0") if c.get("entry", 1) else 0)[1],
            "sub_141DA93E0": create, "Dvar_GetBool": returns(1 if c.get("wanted", True) else 0, "Dvar_GetBool", "q")}})
    return result


# ---- the driver -----------------------------------------------------------------------------------------------
LUID = (0x1234, -5)


def adapter_desc(vendor=0x10DE, memory=8 << 30, name="Some card", luid=LUID):
    return name.encode("utf-16-le")[:256].ljust(256, b"\0") + struct.pack("<IIIIQQQIi", vendor, 1, 2, 3, memory, 5, 6, *luid)


def driver_inputs():
    result = []
    cases = [dict(vendor=v) for v in (0, 1, 2, 3)]
    cases += [dict(vendor=1, start=-1), dict(vendor=1, version_hr=-3), dict(vendor=1, version=35877, last=35877), dict(vendor=1, version=35877, last=1),
              dict(vendor=1, version=35878, last=1), dict(vendor=1, version=60000, last=1), dict(vendor=1, list_hr=-1), dict(vendor=1, gpus=[]),
              dict(vendor=1, gpus=[None, (1, 2), LUID, LUID]), dict(vendor=1, gpus=[(0x1234, 5), (0x1235, -5)]), dict(vendor=1, gpus=[None])]
    cases += [dict(vendor=2, adl=a) for a in (0, -1, -2)]
    cases += [dict(vendor=2, displays=d) for d in ([], [0], [4], [0, 0, 5], [1, 4, 4], [0, 0, 0])]
    cases += [dict(vendor=2, text=t, last=n) for t, n in (("15.20.1", 1), ("15.19.99", 1), ("15.19.99", 150019), ("9.3", 7), ("16.0.0", 0))]
    cases += [dict(vendor=2, text_result=0), dict(vendor=2, count_result=0)] + [dict(vendor=2, count=n) for n in (1, 2, 4, 5, -1)]
    for c in cases:
        def setup(w, c=c):
            def describe(call):
                call.write(call.arg(0), adapter_desc(luid=w.m.luids[call.obj]))
                return 0

            m = ComModel({(ADP, 0x40): "p", (ADP, 0x10): ""}, {(ADP, 0x40): describe})
            m.install(w.m)
            w.m.luids, w.m.gpus = {}, []
            for luid in c.get("gpus", [LUID]):
                va = m.new(ADP) if luid else 0
                w.m.luids[va] = luid
                w.m.gpus.append(va)
            w.u32(syms.va("dx_vendor"), c["vendor"])
            set_dvars(w, ["unk_1486BF0E8", "unk_1486BEF90"])

        def version(mu, c=c):
            note(mu, "NvAPI version")
            mu.mem_write(reg(mu, RCX), struct.pack("<I", c.get("version", 40000)))
            return c.get("version_hr", 0) & 0xFFFFFFFF

        def gpus(mu, c=c):
            note(mu, "NvAPI GPUs", mem(mu, reg(mu, RDX), 4))
            n = len(_MACHINES[id(mu)].gpus)
            mu.mem_write(reg(mu, RCX), struct.pack(f"<{n}Q", *range(0x100, 0x100 + n)))
            mu.mem_write(reg(mu, RDX), struct.pack("<I", n))
            return c.get("list_hr", 0) & 0xFFFFFFFF

        def gpu_adapter(mu):
            note(mu, "NvAPI adapter", reg(mu, RCX), mem(mu, reg(mu, RDX), 8))
            mu.mem_write(reg(mu, RDX), struct.pack("<Q", _MACHINES[id(mu)].gpus[reg(mu, RCX) - 0x100]))

        def display(mu, c=c):
            i, flags = low(mu, RDX), c.get("displays", [4])
            note(mu, "EnumDisplayDevicesA", reg(mu, RCX), i, mem(mu, reg(mu, R8), 4), low(mu, R9))
            if i >= len(flags):
                return 0
            mu.mem_write(reg(mu, R8) + 0xA4, struct.pack("<I", flags[i]))
            return 1

        def versions(mu, c=c):
            note(mu, "ADL versions", mem(mu, reg(mu, RCX), 0x300))
            mu.mem_write(reg(mu, RCX), c.get("text", "20.1.2").encode() + b"\0")
            return c.get("text_result", 1)

        def scan(mu):
            got = [int(x) for x in text(mu, reg(mu, RCX)).split(b".")]
            note(mu, "sscanf", text(mu, reg(mu, RDX)), got)
            for at, value in zip((reg(mu, R8), reg(mu, R9), stack(mu, 4)), got):
                mu.mem_write(at, struct.pack("<i", value))
            return len(got)

        def count(mu, c=c):
            note(mu, "ADL GPUs", low(mu, RCX), mem(mu, reg(mu, RDX), 4))
            mu.mem_write(reg(mu, RDX), struct.pack("<i", c.get("count", 2)))
            return c.get("count_result", 1)

        result.append({"args": [adapter_desc()], "setup": setup, "fakes": {
            "NvAPI_Initialize": returns(c.get("start", 0), "NvAPI_Initialize"), "NvAPI_SYS_GetDriverAndBranchVersion": version,
            "NvAPI_EnumPhysicalGPUs": gpus, "sub_14002DBB0": gpu_adapter, "Dvar_GetInt": int_dvars({0: c.get("last", 40000), 1: c.get("last", 200102)}),
            "Dvar_SetInt": noted("Dvar_SetInt", "q", "i", "i"), "sub_141DA8F50": noted("sub_141DA8F50"),
            "sub_140007E50": returns(c.get("adl", 1), "ADL start"), "sub_140008080": versions, "sub_140007D90": count,
            "sub_140007FF0": noted("ADL end"), "sscanf": scan, "USER32.dll!EnumDisplayDevicesA": display}})
    return result


# ---- the device -----------------------------------------------------------------------------------------------
def modes(r, n, bad=0.3):
    sizes = [(800, 600), (1920, 1080), (1920, 1200), (1280, 720)]
    result = []
    for _ in range(n):
        width, height = r.choice(sizes) if r.random() > bad else r.choice([(640, 480), (799, 700), (900, 599), (720, 600)])
        result.append((width, height, *r.choice([(60, 1), (60000, 1000), (59940, 1000), (144, 1), (240, 2)]), 28, r.randrange(4), r.randrange(3)))
    return result


def device_inputs():
    r = random.Random(0x141DAA790)
    good = [(1920, 1080, 60, 1, 28, 1, 0)]
    cases = [dict(monitors=[good]), dict(factory=0x80004005), dict(adapters=[dict(hr=0x887A0004), dict(monitors=[good])]),
             dict(adapters=[dict(monitors=[]), dict(monitors=[good, good])]), dict(monitors=[good] * 9),
             dict(monitors=["remote", good], remote=1), dict(monitors=["remote"], remote=1, desktop=None),
             dict(monitors=["remote"], remote=1, desktop=(640, 480)), dict(monitors=[good, [(640, 480, 60, 1, 28, 1, 0)] * 2 + good]),
             dict(adapters=[]), dict(adapters=[dict(monitors=[]), dict(hr=0x887A0004)])]
    cases += [dict(vendor=v, monitors=[good]) for v in (0x1002, 0x10DE, 0x8086, 0x1414)]
    cases += [dict(vendor=v, monitors=[good], safe=s, known=k, plain=p) for v, s, k, p in ((0x1002, 1, 0, 1), (0x10DE, 0, 0, 1), (0x8086, 0, 1, 0), (0x8086, 1, 1, 0))]
    cases += [dict(vendor=0x10DE, monitors=[good], nvapi=0), *[dict(vendor=0x10DE, monitors=[good], sli=n) for n in (0, 1, 3, 4, 7)], dict(vendor=0x10DE, monitors=[good], sli_hr=-1),
              dict(vendor=0x10DE, monitors=[good], stereo_hr=-1), dict(vendor=0x10DE, monitors=[good], stereo=0),
              *[dict(vendor=0x10DE, monitors=[good], code_missing=n) for n in (1, 3, 4, 5, 6, 7, 8)]]
    cases += [dict(monitors=[good], vendor=v, windows=w, gpus=g, memory=m) for v in (0x10DE, 0x1002, 0x8086) for w in ((6, 7601), (10, 14392), (10, 14393), (11, 1)) for g, m in ((1, 8 << 30), (3, (11 << 30) + 12345))]
    cases += [dict(monitors=[good], latency=n, gpus=g) for n, g in ((0, 2), (1, 3), (5, 2), (2, 2))] + [dict(monitors=[good], no_dxgi=True)]
    cases += [dict(monitors=[good], name="N" * n) for n in (0, 1, 127)] + [dict(monitors=[good], long_name=n) for n in (510, 511, 512)]
    for _ in range(60):
        lists = []
        for _ in range(r.randrange(1, 4)):
            m = modes(r, r.choice([1, 2, 3, 5, 9, 20]), r.choice([0, 0.3, 0.6]))
            if not any(a >= 800 and b >= 600 for a, b, *_ in m):
                m.append(good[0])
            lists.append(m)
        cases.append(dict(monitors=lists, vendor=r.choice([0x1002, 0x10DE, 0x8086])))

    result = []
    for c in cases:
        def setup(w, c=c):
            adapters = c.get("adapters", [c])
            state = w.m.device = {"made": {}, "outputs": {}, "heap": 0}

            def enum_adapter(call):
                i = call.arg(0)
                if i >= len(adapters):
                    return 0x887A0002
                state["made"][call.out_object(1, ADP)] = adapters[i]
                return 0

            def enum_output(call):
                monitors = state["made"][call.obj]["monitors"]
                if call.arg(0) >= len(monitors):
                    return 0x887A0002
                state["outputs"][call.out_object(1, OUT)] = monitors[call.arg(0)]
                return 0

            def describe(call):
                call.write(call.arg(0), adapter_desc(c.get("vendor", 0x8086), c.get("memory", 4 << 30), c.get("name", "Card")))
                return 0

            def list_modes(call):
                monitor = state["outputs"][call.obj]
                if monitor == "remote":
                    call.write(call.arg(2), struct.pack("<I", 0))
                    return 0x887A0022
                call.write(call.arg(2), struct.pack("<I", len(monitor)))
                if call.arg(3):
                    call.write(call.arg(3), b"".join(struct.pack("<7I", *m) for m in monitor))
                return 0

            def query(call):
                if not c.get("no_dxgi"):
                    call.out_object(1, UNK)
                return 0

            m = ComModel(SIGS, {(FAC, 0x60): enum_adapter, (ADP, 0x38): enum_output, (ADP, 0x40): describe, (OUT, 0x40): list_modes, (DEV, 0x00): query}, DUMPS)
            m.install(w.m)
            state["model"] = m
            w.u32(syms.va("dx_gpuCount"), 9)
            w.write(syms.va("dx_nvapiInitialized"), bytes([c.get("nvapi", 1)]))
            w.write(syms.va("unk_1486F0F00"), bytes([c.get("plain", 0)]))
            w.write(syms.va("unk_158835227"), bytes([c.get("safe", 0)]))
            w.write(syms.va("unk_159B7FA4C"), b"\xCC" * 0x200)
            w.write(big(), b"\xCC" * 0x4000)
            set_dvars(w, ["r_maxFrameLatency", "unk_1486BEFB8", "r_monitorCount"])

        def factory(mu, c=c):
            note(mu, "CreateDXGIFactory1", mem(mu, reg(mu, RCX), 16))
            if c.get("factory"):
                return c["factory"]
            mu.mem_write(reg(mu, RDX), struct.pack("<Q", _MACHINES[id(mu)].device["model"].new(FAC, mu)))
            return 0

        def create(mu):
            state = _MACHINES[id(mu)].device
            adapter = reg(mu, RCX)
            note(mu, "D3D11CreateDevice", adapter, low(mu, RDX), reg(mu, R8), low(mu, R9), mem(mu, stack(mu, 4), 4), stack(mu, 5) & 0xFFFFFFFF, stack(mu, 6) & 0xFFFFFFFF)
            hr = state["made"][adapter].get("hr", 0)
            if not hr:
                mu.mem_write(stack(mu, 7), struct.pack("<Q", state["model"].new(DEV, mu)))
                mu.mem_write(stack(mu, 8), struct.pack("<I", 0xB000))
                mu.mem_write(stack(mu, 9), struct.pack("<Q", state["model"].new(CTX, mu)))
            return hr

        def metrics(mu, c=c):
            note(mu, "GetSystemMetrics", low(mu, RCX))
            return {0: 2560, 1: 1440, 0x1000: c.get("remote", 0)}[low(mu, RCX)]

        def new(mu):
            state = _MACHINES[id(mu)].device
            note(mu, "new", reg(mu, RCX))
            state["heap"] += 0x400
            return big() + state["heap"]

        def desktop(mu, c=c):
            note(mu, "EnumDisplaySettingsA", reg(mu, RCX), low(mu, RDX), mem(mu, reg(mu, R8) + 36, 2))
            size = c.get("desktop", (1280, 1024))
            if not size:
                mu.mem_write(big() + 0x400, struct.pack("<14I", 1000, 1000, 60, 1, 28, 1, 0, 1000, 1000, 75, 1, 28, 1, 0))
                return 0
            mu.mem_write(reg(mu, R8) + 108, struct.pack("<II", *size))
            return 1

        def driver(mu, c=c):
            note(mu, "sub_141DA8FC0", mem(mu, reg(mu, RCX), 0x130))
            mu.mem_write(syms.va("dx_gpuCount"), struct.pack("<I", c.get("gpus", 2)))

        def sli(mu, c=c):
            note(mu, "SLI", reg(mu, RCX), mem(mu, reg(mu, RDX), 4))
            mu.mem_write(reg(mu, RDX) + 4, struct.pack("<II", 9, c.get("sli", 2)))
            return c.get("sli_hr", 0) & 0xFFFFFFFF

        def stereo(mu, c=c):
            note(mu, "stereo", reg(mu, RCX))
            mu.mem_write(reg(mu, RDX), struct.pack("<Q", 0x57E0))
            return c.get("stereo_hr", 0) & 0xFFFFFFFF

        def stereo_on(mu, c=c):
            note(mu, "stereo on", reg(mu, RCX))
            mu.mem_write(reg(mu, RDX), bytes([c.get("stereo", 3)]))
            return 0

        def code(mu, c=c):
            note(mu, "code", reg(mu, RCX), low(mu, RDX), mem(mu, reg(mu, R8), 1))
            mu.mem_write(reg(mu, R8), bytes([low(mu, RDX) != c.get("code_missing")]))
            return 0

        def narrow(mu, c=c):
            wide = mem(mu, reg(mu, RDX), 256).decode("utf-16-le").split("\0")[0]
            note(mu, "wcstombs", wide, reg(mu, R8))
            name = b"x" * c["long_name"] if "long_name" in c else wide.encode()
            mu.mem_write(reg(mu, RCX), (name + b"\0")[:0x200])
            return len(name)

        def windows(mu, c=c):
            at = reg(mu, RCX)
            note(mu, "GetVersionExA", mem(mu, at, 0x94))
            major, build = c.get("windows", (10, 19045))
            mu.mem_write(at + 4, struct.pack("<III", major, 0, build))
            return 1

        def sort(mu):
            at, n, size = reg(mu, RCX), reg(mu, RDX), reg(mu, R8)
            note(mu, "qsort", at, n, size, reg(mu, R9))
            items = [struct.unpack("<7I", mem(mu, at + i * size, size)) for i in range(n)]
            items.sort(key=lambda m: (m[0], m[1], m[2] / m[3]))
            mu.mem_write(at, b"".join(struct.pack("<7I", *m) for m in items))

        result.append({"args": [], "setup": setup, "fakes": {
            "dxgi.dll!CreateDXGIFactory1": factory, "d3d11.dll!D3D11CreateDevice": create, "USER32.dll!GetSystemMetrics": metrics,
            "??2@YAPEAX_K@Z": new, "USER32.dll!EnumDisplaySettingsA": desktop, "?sub_141DA8FC0@@YAXPEBUDXGI_ADAPTER_DESC@@@Z": driver, "NvAPI_D3D_GetCurrentSLIState": sli,
            "NvAPI_Stereo_CreateHandleFromIUnknown": stereo, "NvAPI_Stereo_IsActivated": stereo_on,
            "NvAPI_D3D11_IsNvShaderExtnOpCodeSupported": code, "NvAPI_D3D11_SetNvShaderExtnSlot": noted("slot", "q", "i"),
            "?sub_141DA8D60@@YA_NPEAX@Z": noted("sub_141DA8D60", "q"), "Dvar_GetInt": int_dvars({0: c.get("latency", 1)}),
            "Dvar_GetBool": returns(c.get("known", 0), "Dvar_GetBool", "q"), "Dvar_SetBool": noted("Dvar_SetBool", "q", "b", "i"),
            "Dvar_SetInt": noted("Dvar_SetInt", "q", "i", "i"), "sub_141DD2FF0": noted("sub_141DD2FF0"), "sub_141DA7670": ends(noted("sub_141DA7670", "s")), "va": lambda mu: reg(mu, RCX), "sub_141DAA490": noted("sub_141DAA490"),
            "sub_141DA9940": noted("sub_141DA9940", "b"), "sub_142211480": noted("sub_142211480", "q"),
            "api-ms-win-crt-convert-l1-1-0.dll!wcstombs": narrow, "KERNEL32.dll!GetVersionExA": windows, "api-ms-win-crt-utility-l1-1-0.dll!qsort": sort}})
    return result


CASES = [
    buffer_case("?sub_141DC9950@@YAXXZ", [None, 1, 3, 5, 6, 7, 8, 27, 28], {
        "?sub_141DC9850@@YAXPEAUGfxMeshData@@HHHPEAX@Z": noted("sub_141DC9850", "q", "i", "i", "i"), "sub_141DC9760": noted("sub_141DC9760", "q", "i", "i", "i"),
        "?R_SetQuadMesh@@YAXPEAUGfxMeshData@@MMMMMMMM@Z": quad, "?R_InitBatchedQuadMesh@@YAXPEAUGfxMeshData@@@Z": noted("R_InitBatchedQuadMesh", "q"), "?R_InitLightingData@@YAXXZ": noted("R_InitLightingData"),
        "?sub_141E07710@@YAXXZ": noted("sub_141E07710"), "R_BeginFrame": noted("R_BeginFrame")},
        dirty(("unk_148704970", 16), ("unk_148704980", 0x38), ("unk_14A322870", 30 * 0xD0), ("unk_14A8607D0", 0x78), ("unk_14A860500", 0x78)), limit=40_000_000),
    buffer_case("?R_InitLightingData@@YAXXZ", [None, *range(4, 8), *range(24, 36)], {
        "DB_FindXAssetHeader": lambda mu: (note(mu, "DB_FindXAssetHeader", low(mu, RCX), text(mu, reg(mu, RDX)), low(mu, R8) & 0xFF, low(mu, R9)), big() + 0x800)[1],
        "Image_Setup": IMAGE_SETUP}, white),
    buffer_case("?sub_141E07710@@YAXXZ", [None, 0, 1, 2, 33, 34, 99], {}, dirty(("unk_14B21EE80", 4 * 0x21F0))),
    {"symbol": "?FontCache_Init@@YA_NXZ", "ret": "char", "inputs": font_inputs(),
     "fakes": {**lock_fakes(), "FT_Add_Default_Modules": noted("FT_Add_Default_Modules", "q"), "Image_Setup": IMAGE_SETUP, "sub_141D9CA40": noted("sub_141D9CA40")}},
    {"symbol": "?sub_141DA7EB0@@YA_NXZ", "ret": "char", "inputs": resources_inputs(),
     "fakes": {**lock_fakes(), MEMSET: no_memset, "?R_CreateBufferEx@@YAXPEBX0PEAPEAXH@Z": make_buffer, "?R_CreateGfxBuffer@@YAXPEAUGfxBuffer@@IPEBXHH_N2@Z": GFX_BUFFER,
               "sub_141DD3730": noted("sub_141DD3730", "q", "i"), "?R_CreateRWTexture@@YAXPEAUGfxImage@@PEAUGfxRWTexture@@IIIHIHPEBD@Z": noted("R_CreateRWTexture", "q", "q", "i", "i", "i", "i", "i", "i", "s"),
               "sub_141DCDA90": noted("sub_141DCDA90", "i", "i", "i", "i", "b", "b"), "?FontCache_Init@@YA_NXZ": noted("FontCache_Init"),
               "sub_141D6AFC0": noted("sub_141D6AFC0"), "sub_141D86C50": noted("sub_141D86C50"),
               "Dvar_SetModifiedCallback": noted("Dvar_SetModifiedCallback", "q", "q"), "?sub_141DC9950@@YAXXZ": noted("sub_141DC9950")}},
    {"symbol": "?sub_141DAB5A0@@YA_NPEBUGfxWindowParms@@@Z", "ret": "char", "inputs": start_inputs(),
     "fakes": {**lock_fakes(), "?sub_141DA94D0@@YAXXZ": noted("sub_141DA94D0"), "sub_141DAB810": noted("sub_141DAB810", "q"),
               "R_StoreWindowSettings": noted("R_StoreWindowSettings", "q"), "Sys_CreateThread": noted("Sys_CreateThread", "q", "i"),
               "?RB_SetRenderTarget@@YAXPEADG@Z": noted("RB_SetRenderTarget", "q", "i"), "sub_141DE28B0": noted("sub_141DE28B0"), "Material_Init": noted("Material_Init")}},
    {"symbol": "?sub_141DA8D60@@YA_NPEAX@Z", "ret": "char", "inputs": amd_inputs()},
    {"symbol": "?sub_141DA8FC0@@YAXPEBUDXGI_ADAPTER_DESC@@@Z", "ret": "void", "inputs": driver_inputs()},
    {"symbol": "?sub_141DAA790@@YAXXZ", "ret": "void", "inputs": device_inputs()},
]
