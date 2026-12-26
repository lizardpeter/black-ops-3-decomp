"""AA selection, work queues and transitions between linear render targets."""
import itertools
import struct

import syms
from harness import _MACHINES, program_write
from unicorn.x86_const import UC_X86_REG_RCX

FXAA = ("unk_14FEB3A20", "unk_14FEB3B40", "unk_14FEB3A18")
SMAA = ("unk_14FEB3A28", "unk_14FEB3B38", "unk_14FEB3A10")


def setting(mu):
    return struct.unpack("<I", mu.mem_read(mu.reg_read(UC_X86_REG_RCX), 4))[0]


def technique_inputs():
    for mode, players, gpus, override in itertools.product((-1, 0, 1, 2, 3, 4, 5, 6, 0x80000000), (None, -1, 1, 2), (-1, 1, 2), (0, 1)):
        def setup(w, mode=mode, players=players, gpus=gpus, override=override):
            for name, value in (("unk_1486BF4D0", mode), ("splitscreen_playerCount", players), ("unk_1486BEEC0", override)):
                w.u64(syms.va(name), w.alloc(struct.pack("<I", value & 0xFFFFFFFF)) if value is not None else 0)
            w.u32(syms.va("dx_gpuCount"), gpus)
        yield {"args": [], "setup": setup}


def buffers(w):
    for i, name in enumerate(FXAA + SMAA):
        w.u64(syms.va(name), 0x100000001 + i)


def snapshot(mu):
    _MACHINES[id(mu)].observed.append(tuple(bytes(mu.mem_read(syms.va(name), 8)) for name in FXAA + SMAA))


def create(mu):
    snapshot(mu)
    # Change the two pointers that the second and third SMAA creates read after the first call.
    if mu.reg_read(UC_X86_REG_RCX) == syms.va("g_smaaMorphologicalWorkQueueHBuffer"):
        for i, name in enumerate(SMAA):
            program_write(mu, syms.va(name), struct.pack("<Q", 0x200000001 + i))


def buffer_inputs():
    sizes = [(0, 0), (3, 5), (1920, 1080), (4096, 4096), (4097, 1080), (1920, 4097), (0xFFFFFFFF, 3), (65536, 65536)]
    return [{"args": size, "setup": buffers, "fakes": {"sub_141D634D0": lambda mu, mode=mode: mode}}
            for size in sizes for mode in (-1, 0, 1, 2, 3, 4, 5, 6)]


def ping_pong_inputs():
    at = syms.va("unk_144F55D60")
    for source, dest, flag, target in itertools.product((0, 101, 202, 303), (0, 101, 202), (0, 1, 0x80), (0, 101, 0xFFFF)):
        def setup(w, source=source, dest=dest, flag=flag):
            w.write(at + 0xB0E48, struct.pack("<HH6sHHBB", 101, 202, b"abcdef", source, dest, flag, 77))
        yield {"args": [at, target], "setup": setup}


CASES = [
    {"symbol": "?sub_141D634D0@@YAHXZ", "ret": "int", "inputs": list(technique_inputs()),
     "observe": {"Dvar_GetInt": "q", "Dvar_GetBool": "q"}, "fakes": {"Dvar_GetInt": setting, "Dvar_GetBool": setting}},
    {"symbol": "?sub_141D63660@@YAXXZ", "ret": "void", "inputs": [{"args": [], "setup": buffers}],
     "observe": {"R_ReleaseGfxBuffer": "q"}, "fakes": {"R_ReleaseGfxBuffer": snapshot}},
    {"symbol": "?RB_FxLinearPingPong@@YAXPEADG@Z", "ret": "void", "inputs": list(ping_pong_inputs())},
]
for name in ("R_InitSMAABuffers", "R_InitFXAABuffers"):
    CASES.append({"symbol": f"?{name}@@YAXII@Z", "ret": "void", "inputs": buffer_inputs(),
                  "observe": {"R_CreateGfxBuffer": "qiqiibb", "R_ReleaseGfxBuffer": "q", "sub_141D634D0": ""},
                  "fakes": {"R_CreateGfxBuffer": create, "R_ReleaseGfxBuffer": snapshot}})
