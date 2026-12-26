"""The lit draw lists, their callbacks and common shader setup."""
import itertools
import random
import struct

import syms
from harness import SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

VIEW = SCRATCH + 0x10000
LISTS = SCRATCH + 0x1000


def draw_state(mode, device, fill=255):
    state = bytearray([fill]) * 0x8110
    struct.pack_into("<I", state, 0x566C, mode & 0xFFFFFFFF)
    struct.pack_into("<Q", state, 0x40B8, 0x100000001 if device else 0)
    struct.pack_into("<Q", state, 0x80F0, SCRATCH)
    struct.pack_into("<I", state, 0x22B8, mode & 0xFFFFFFFF)
    return bytes(state)


MODES = (-1, 0, 1, 2, 3)
STATES = [draw_state(mode, device) for mode, device in itertools.product(MODES, (0, 1))]
VIEWPORT = {"observe": {"sub_141D4A790": "qqff"}, "fakes": {"sub_141D4A790": lambda mu: None}}


def scene(w, count):
    w.u64(VIEW + 0x1428, LISTS)
    w.u32(LISTS + 0x1C8, count)
    w.u64(syms.va("unk_1486EFA98"), 0x100000045)
    w.write(VIEW + 0xB0E64, struct.pack("<HH", 123, 456))


CASES = [
    {"symbol": "?sub_141D4A810@@YAXPEADH@Z", "ret": "void", **VIEWPORT,
     "inputs": [[state, mode] for state, mode in itertools.product(STATES, MODES)]},
    {"symbol": "?sub_141DF18A0@@YAXPEADHHH@Z", "ret": "void", **VIEWPORT,
     "inputs": [[state, one, mode, camera] for state, one, mode, camera in itertools.product(STATES, (1, 7), MODES, (0, 1, 3))]},
    {"symbol": "?RB_SetSonarCodeImages@@YAXPEADPEBD@Z", "ret": "void",
     "inputs": [{"args": [state, VIEW], "setup": lambda w, count=count: scene(w, count)}
                for state, count in itertools.product((bytes(0x2200), random.Random(0x141D8F970).randbytes(0x2200)), (0, 1, -1, 0x100))]},
]


def target_combo(mu):
    _MACHINES[id(mu)].observed.append(("targets", mu.reg_read(UC_X86_REG_RCX), bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 44))))


def lit_scene(w, count, oit, enabled):
    scene(w, count)
    w.u64(VIEW + 0x400, SCRATCH + 0x2000)
    w.write(SCRATCH + 0x2000 + 0x1D30, bytes([enabled]))
    w.write(VIEW + 0xB2674, bytes([oit]))
    w.write(VIEW + 0xB0DAC, struct.pack("<32H", *range(1000, 1032)))
    w.u64(VIEW + 0xB2718, 0x100000234)
    w.u64(VIEW + 0xB2720, 0x200000567)
    w.u64(SCRATCH + 0x8A350, 0x1007890AB)
    w.write(VIEW + 0x290, struct.pack("<4i", 17, 12, 1920, 1080))


def callback_inputs():
    result = []
    for mode, device in itertools.product((0, 1, 2), (0, 1)):
        state = bytearray(draw_state(mode, device))
        struct.pack_into("<I", state, 0x8100, mode)
        struct.pack_into("<4f", state, 0x470, 1.0, 1.0, -0.0 if mode == 0 else float("nan") if mode == 1 else 3.0, 1.0)
        state = bytes(state)
        for which in (0, 1, 2, 3, 4, 5, 6, 22, 23):
            for enabled in (0, 1):
                def setup(w, enabled=enabled):
                    lit_scene(w, 0, enabled, enabled)
                    w.write(LISTS + 8, struct.pack("<QIIii", 0x100100100, 7, 0, -31, 255))
                result.append({"args": [struct.pack("<i", which), state, VIEW, LISTS], "setup": setup})
    return result


CALLBACK_CALLS = {"RB_SetRenderTarget": "qh", "sub_141D8D9B0": "qq", "R_SetDrawListCodeTextures": "qqbii",
                  "sub_141D4A790": "qqff", "R_SetConstantBuffer": "qiq", "R_DrawSurfs": "qq",
                  "sub_141DC7F90": "q", "sub_141DC8040": "q"}
CALLBACKS = callback_inputs()
for name in ("R_DrawGBufferCallback", "R_DrawSonarCallback", "R_DrawTransCallback", "R_DrawViewModelTransCallback",
             "sub_141D90660", "sub_141D90700", "sub_141D907A0", "sub_141D90850", "sub_141D90900"):
    CASES.append({"symbol": f"?{name}@@YAXPEBHPEADPEBDPEAX@Z", "ret": "void", "inputs": CALLBACKS,
                  "observe": CALLBACK_CALLS, "fakes": {**dict.fromkeys(CALLBACK_CALLS, lambda mu: None),
                                                       "RB_SetRenderTargetCombo": target_combo}})
