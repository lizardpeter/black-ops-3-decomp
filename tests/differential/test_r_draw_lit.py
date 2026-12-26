"""The lit draw lists, their callbacks and common shader setup."""
import itertools
import random
import struct

import syms
from harness import SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RSP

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


# Observe the callback by address, the value of its local argument (if any), and all four other arguments.
# Use different lists for the worker's part and the whole, and leave sorts in place to see any reversal.
PART = SCRATCH + 0x800


def draw_call(mu):
    callback, user, state, view, stack = [mu.reg_read(reg) for reg in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8,
                                                                    UC_X86_REG_R9, UC_X86_REG_RSP)]
    if user and user != view:
        user = bytes(mu.mem_read(user, 4))
    draw_list, parms = struct.unpack("<QQ", mu.mem_read(stack + 40, 16))
    _MACHINES[id(mu)].observed.append(("draw", callback, user, state, view, draw_list, parms))


def list_setup(kind, count, oit):
    def setup(w):
        lit_scene(w, 0, oit, 0)
        data = syms.va("unk_144F55D60")
        rng = random.Random(0x141D8F3C0 + kind)
        for i, address in enumerate((PART, LISTS + 0x28 * kind, LISTS + 0x28 * 6)):
            at = data + i * 0x1000
            w.u64(address + 8, at)
            w.u32(address + 16, count)
            w.write(at, rng.randbytes(256))
    return setup


def lists(shared):
    out = []
    for kind in range(24):
        for i, oit in enumerate((0, 1, 128)):
            state = STATES[(kind + i) % len(STATES)]
            out.append({"args": [VIEW, state, kind, oit] if shared else [VIEW, PART, state, kind],
                        "setup": list_setup(kind, (kind + i) % 13, oit)})
    return out


SORT = {"sub_141D8D9B0": "qq", "sub_141D8DBA0": "qq", "sub_141D4A790": "qqff"}
SORT_FAKES = {**dict.fromkeys(SORT, lambda mu: None), "R_DrawCall": draw_call}
CASES += [
    {"symbol": "?sub_141D8F3C0@@YAXPEBUGfxDrawSurfListInfo@@E@Z", "ret": "void", "observe": SORT, "fakes": SORT_FAKES,
     "inputs": [{"args": [PART, reverse], "setup": list_setup(0, count, 0)}
                for count, reverse in itertools.product(range(32), (0, 1, 255))]},
    {"symbol": "?sub_141D90000@@YAXPEBDPEADIE@Z", "ret": "void", "observe": SORT, "fakes": SORT_FAKES, "inputs": lists(True)},
]
DRAW_INPUTS = lists(False)
for name in ("R_DrawGBuffer", "R_DrawLit", "R_DrawOIT", "R_DrawSonar", "R_DrawTrans", "R_DrawViewModelTrans"):
    CASES.append({"symbol": f"?{name}@@YAXPEBD0PEADH@Z", "ret": "void", "inputs": DRAW_INPUTS, "observe": SORT, "fakes": SORT_FAKES})


def texture_inputs():
    result = []
    for surface in (0, 3, 7):
        state = bytearray(draw_state(0, 0))
        struct.pack_into("<I", state, 0x1D40, surface)
        struct.pack_into("<H", state, 0x80C0, 71)
        state = bytes(state)
        for flags in range(64):
            def setup(w, flags=flags, surface=surface):
                lit_scene(w, flags & 1, 0, 0)
                w.write(VIEW + 0xB262D, bytes([flags & 8]))
                w.u32(SCRATCH + 0x8A364, flags - 2)
                w.write(VIEW + 0xB0E58, struct.pack("<HH", 12, 15))
                w.u32(VIEW + 0xB0E2E, 57)
                targets = syms.va("unk_144F55D60")
                w.u64(syms.va("gfx_renderTargetState"), targets)
                for target in (12, 15, 26):
                    w.write(targets + target * 0xAE0 + 0xA8A, bytes([flags & 16]))
                w.u64(syms.va("unk_1486BF5A0"), 0x700000001)
                for i, name in enumerate(("unk_1486EFA90", "unk_1486EFAA8", "unk_1486EFA88")):
                    w.u64(syms.va(name), 0x100000011 + i)
                for i in range(6):
                    w.u64(syms.va("unk_1486EFAF0") + i * 8, 0x200000022 + i)
                for i in range(4):
                    w.u64(VIEW + 0xB24A8 + i * 8, 0x300000033 + i if flags & (1 << i) else 0)
                w.u32(syms.va("unk_143B13240"), flags % 7 - 1)
                for i, kind in enumerate((5, 6, 8, 7, 6)):
                    entry = targets + 0x40000 * (1 + i)
                    w.u64(syms.va("unk_143B131A0") + i * 8, entry)
                    w.u32(entry + 0x321C8, kind)
                    w.u64(entry + 0x32168, 0 if i == 1 and surface else entry + 0x100)
            result.append({"args": [state, VIEW, flags & 1, -1 if flags & 2 else 0, 256 if flags & 4 else 0], "setup": setup,
                           "fakes": {"Dvar_GetInt": lambda mu, flags=flags: 4 if flags & 32 else 0}})
    return result


CASES.append({"symbol": "?R_SetDrawListCodeTextures@@YAXPEADPEBD_NHH@Z", "ret": "void", "inputs": texture_inputs(),
              "observe": {"sub_141D457F0": "qhbhb", "RB_SetRenderTarget": "qh", "Dvar_GetInt": "q"},
              "fakes": {"sub_141D457F0": lambda mu: None, "RB_SetRenderTarget": lambda mu: None}})
