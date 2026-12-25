"""Hand-written cases for applying the graphics settings (gfx_d3d/r_settings.cpp).

The settings are dvars in image memory with a value and a waiting one; setting a dvar really changes it, so that a setting in two of
the function's lists is seen the way it is in the game. Every callee is a recorder; the textures and the device are model COM objects.

- nothing waiting; each setting alone, also as a dvar of the session mode; many at once.
- samplers there or not, the callback there or not; a device without IDXGIDevice1; every latency against fewer and more GPUs.
- images being loaded already; every highest bit; textures there or not; sizes of the scene there or not.
- the GPUs' turn at its end and past it; on the main thread and on another, the thread's id known or not.
- the materials: no map, no change, the event not set, not allowed yet; none, some, with and without techniques, more than 16 bits
  don't occur; a map without surfaces, one that says it has none (-1), surfaces of materials with every flag.
"""
import random
import struct

import syms
from com import ComModel
from test_r_cmdbuf import big, low, note, reg
from test_r_startup import CTX, DEV, R8, R9, RCX, RDX, UNK, VIEW, RES, mem, noted, returns
from test_r_device_layer import lock_fakes

SIGS = {(DEV, 0x00): "pp", (UNK, 0x60): "i", (UNK, 0x10): "", (VIEW, 0x10): "", (RES, 0x10): "", (CTX, 0x378): ""}
SINGLE = ["r_texFilterQuality", "r_maxFrameLatency", "unk_1486BF710"]
FOR_TARGETS = ["unk_1486BF4D0", "unk_1486BEEC0", "unk_1486BF1C8", "unk_1486BF220", "unk_1486BF690", "unk_1486BF190", "unk_1486BF7A8", "unk_1486BF5A0",
               "unk_1486BF6F8", "dvar_F16300C0", "dvar_DC4A3483", "unk_1486BF310", "unk_1486BF848"]
DVARS = [*SINGLE, *FOR_TARGETS, "r_forceLod"]
SESSION_MODE, SESSION_SPECIFIC = 15, 0x4000
MAIN, OTHER = 0x1234, 0x5678


def dvar_at(i):
    return big() + 0x1000 + i * 0x100


def world_at():
    return big() + 0x10000


def materials_at(i):
    return big() + 0x20000 + i * 0x300


def cases():
    r = random.Random(0x141DCC390)
    out = [dict()] + [dict(new=[n]) for n in DVARS[:-1]] + [dict(new=[n], session=True) for n in DVARS[:-1]]
    out += [dict(new=["r_maxFrameLatency"], latency=v, gpus=g) for v, g in ((0, 1), (0, 3), (1, 1), (1, 2), (2, 1), (4, 2), (-1, 1))]
    out += [dict(new=["r_maxFrameLatency"], no_dxgi=True), dict(new=["r_texFilterQuality"], callback=False), dict(new=["unk_1486BF310"], loading=1)]
    out += [dict(new=["unk_1486BF690"], latency=v) for v in (0, 1, 2, 3, 0x100, 0x7FFFFFFF, -1)]
    out += [dict(turn=t, gpus=g) for t, g in ((0, 1), (0, 2), (1, 2), (2, 3), (0xFFFFFFFF, 3), (7, 4))] + [dict(repeated=1), dict(thread=OTHER)]
    out += [dict(known=True), dict(known=True, thread=OTHER)]
    sort = dict(map=True, changed=1, allowed=1, event=0)
    out += [{**sort, **c} for c in (dict(), dict(map=False), dict(changed=0), dict(allowed=0), dict(event=0x102), dict(count=0), dict(count=1), dict(count=40),
                                    dict(surfaces=0), dict(surfaces=1), dict(surfaces=33), dict(whole=-1), dict(thread=OTHER), dict(known=True))]
    for _ in range(40):
        out.append({**sort, "new": r.sample(DVARS[:-1], r.choice([0, 1, 2, 5, 16])), "gpus": r.choice([1, 2, 4]), "count": r.randrange(30), "surfaces": r.randrange(30),
                    "session": r.random() < 0.3, "repeated": r.choice([0, 1]), "event": r.choice([0, 0, 0x102]), "turn": r.randrange(4)})
    return out


def inputs():
    out = []
    for seed, c in enumerate(cases()):
        count, surfaces = c.get("count", 12), c.get("surfaces", 20)

        def setup(w, c=c, seed=seed, count=count, surfaces=surfaces):
            r = random.Random(seed)

            def query(call):
                if not c.get("no_dxgi"):
                    call.out_object(1, UNK)
                return 0x80004002 if c.get("no_dxgi") else 0

            m = ComModel(SIGS, {(DEV, 0): query}, {(DEV, 0): {0: 16}})
            m.install(w.m)
            w.u64(syms.va("dx_device"), m.new(DEV))
            w.u64(syms.va("dx_context"), m.new(CTX))
            w.write(big(), bytes(0x1000))
            for i, name in enumerate(DVARS):
                w.u64(syms.va(name), dvar_at(i))
                where = [dvar_at(i)]
                if c.get("session"):
                    w.write(where[0] + 0x1C, struct.pack("<I", SESSION_MODE))
                    where = [where[0] + SESSION_SPECIFIC]
                w.write(where[0] + 0x1C, struct.pack("<I", 1 + i % 9))
                current = r.randbytes(32)
                w.write(where[0] + 0x28, current)
                w.write(where[0] + 0x48, r.randbytes(32) if name in c.get("new", ()) else current)
            w.u32(syms.va("com_sessionModeState"), 0x7E)
            for i in (0, 1, 77, 0x3FFF):
                w.u64(syms.va("dx_samplerStates") + i * 8, m.new(RES))
            w.u64(syms.va("dx_videoChangeCallback"), syms.va("sub_141DA93E0") if c.get("callback", True) else 0)
            w.u32(syms.va("dx_gpuCount"), c.get("gpus", 1))
            w.write(syms.va("unk_14FEB3B6D"), bytes([c.get("loading", 0)]))
            w.write(syms.va("unk_154896E7A"), b"\x05")
            for i in range(8):
                at = syms.va("unk_14FEB3190") + i * 0x110
                w.u64(at + 0xA8, m.new(VIEW) if i % 3 else 0)
                w.u64(at + 0x108, m.new(VIEW) if i % 4 else 0)
            for name in ("unk_14FEB3A20", "unk_14FEB3B40", "unk_14FEB3A18"):
                w.u64(syms.va(name), 0x99)
            targets = big() + 0x80000
            w.u64(syms.va("gfx_renderTargetState"), targets)
            w.u64(targets + 3 * 0xAE0 + 0x48, big() + 0x100)
            w.u64(big() + 0x100, m.new(VIEW))
            for i in range(110):
                w.write(targets + i * 0xAE0 + 0xA78, r.randbytes(0x68))
            for i in range(8):
                w.write(targets + 10 * 0xAE0 + i * 0x150, struct.pack("<HH", r.choice([0, 640 + i]), 360 + i))
            for i, name in enumerate(("vidConfig_sceneWidth", "vidConfig_sceneHeight", "vidConfig_displayWidth", "vidConfig_displayHeight", "unk_1546836B0",
                                      "unk_1546790BC")):
                w.u32(syms.va(name), 0x111 * (i + 1))
            w.u32(syms.va("unk_15465FC60"), c.get("turn", 0))
            w.write(syms.va("dx_afrIndexRepeated"), bytes([c.get("repeated", 0)]))
            w.u64(syms.va("s_mainThreadId"), MAIN)
            w.u64(THREAD_ID(), c.get("thread", MAIN) if c.get("known") else 0)
            w.u64(syms.va("unk_1598046E8"), 0x46E8)
            w.u64(0x1598047C8, 0x47C8)
            w.write(syms.va("unk_1486EFA80"), bytes([c.get("changed", 0), c.get("allowed", 0)]))
            w.u32(syms.va("unk_1486EFA84"), 0xCCCCCCCC)
            at = world_at()
            w.u64(syms.va("unk_1486EFDA0"), at if c.get("map") else 0)
            w.u64(at + 0x2B8, at + 0x500)
            w.write(at + 0x538, struct.pack("<ii", surfaces, c.get("whole", 3)))
            for field, where in ((0x430, 0x1000), (0x440, 0x2000), (0x450, 0x2800), (0x460, 0x2C00)):
                w.u64(at + field, at + where)
            w.write(at + 0x2000, b"\xCC" * 0x1000)
            for i in range(40):
                material = materials_at(i)
                w.write(material, r.randbytes(0x18))
                w.u64(material + 0x278, material + 0x280 if i % 5 or i >= count else 0)
                w.u32(material + 0x288, r.choice([0, 8, 0x800000, 0x800008, 0xFFFFFFFF, 0xFF7FFFF7]))
            with_techniques = [i for i in range(40) if i % 5]
            for i in range(surfaces):
                w.u64(at + 0x1000 + i * 0x60 + 0x48, materials_at(r.choice(with_techniques)))
                w.write(at + 0x1000 + i * 0x60 + 0x50, r.randbytes(2))

        def equal(mu):
            a, b = mem(mu, reg(mu, RDX), 32), mem(mu, reg(mu, R8), 32)
            note(mu, "Dvar_ValuesEqual", low(mu, RCX), a, b)
            return int(a == b)

        def set_variant(mu):
            value = mem(mu, reg(mu, RDX), 32)
            note(mu, "Dvar_SetVariant", reg(mu, RCX), value, low(mu, R8))
            mu.mem_write(reg(mu, RCX) + 0x28, value)

        def specific(mu):
            note(mu, "session mode", reg(mu, RCX), low(mu, RDX))
            return reg(mu, RCX) + SESSION_SPECIFIC

        def list_assets(mu, count=count):
            note(mu, "sub_14238CB50", low(mu, RCX), reg(mu, RDX))
            mu.mem_write(reg(mu, RDX), struct.pack(f"<{count}Q", *map(materials_at, range(count))))
            return count

        def sort(mu):
            begin, end = reg(mu, RCX), reg(mu, RDX)
            note(mu, "sort", begin, end, reg(mu, R8), reg(mu, R9))
            data = mem(mu, begin, end - begin)
            mu.mem_write(begin, b"".join(data[i:i + 8] for i in range(len(data) - 8, -1, -8)))

        waits = {}

        def wait(mu, c=c, waits=waits):
            handle = reg(mu, RCX)
            note(mu, "wait", handle, low(mu, RDX))
            waits[handle] = waits.get(handle, 0) + 1
            return c.get("event", 0) if handle == 0x46E8 else waits[handle] % 3

        out.append({"args": [], "setup": setup, "fakes": {
            "Dvar_ValuesEqual": equal, "Dvar_SetVariant": set_variant, "Dvar_GetSessionModeSpecificDvarInternal": specific,
            "Dvar_GetInt": returns(c.get("latency", 2), "Dvar_GetInt", "q"), "sub_14238CB50": list_assets, "sub_141DC5C00": sort,
            "KERNEL32.dll!WaitForSingleObject": wait, "KERNEL32.dll!GetCurrentThreadId": returns(c.get("thread", MAIN), "GetCurrentThreadId")}})
    return out


def THREAD_ID():  # noqa: N802
    from harness import TLS_BLOCK
    return TLS_BLOCK + 0x2B0


def sync(mu):
    note(mu, "sub_141DCCEF0", mem(mu, reg(mu, RCX), 1))
    mu.mem_write(reg(mu, RCX), b"\0")


PLAIN = {name: noted(name, *which) for name, which in {
    "sub_141DA93E0": ("b",), "sub_1414DA910": ("i", "q", 8, "i"), "sub_141E08740": ("i",), "sub_141DC86D0": (), "sub_14156BF50": ("b",),
    "sub_141D63660": (), "R_ReleaseGfxBuffer": ("q",), "sub_141DCA670": (), "sub_141DB2310": (), "sub_141DD3730": ("q", "i"),
    "R_ShutDownSingleRenderTargetPart": ("q", "i"), "sub_141DCDA90": ("i", "i", "i", "i", "b", "b"), "sub_141DD1F90": (), "sub_141DD1DB0": ("i", "i"),
    "sub_141D86C50": (), "sub_141DB5010": (), "sub_141DC8770": ("i", "i", "i"), "?sub_141DCAC80@@YAXXZ": ()}.items()}

CASES = [{"symbol": "?sub_141DCC390@@YA_NXZ", "ret": "char", "inputs": inputs(), "limit": 5_000_000,
          "fakes": {**lock_fakes(), **PLAIN, "sub_141DCCEF0": sync}}]
