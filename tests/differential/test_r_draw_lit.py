"""The lit draw lists, their callbacks and common shader setup."""
import itertools
import random
import struct

import syms
from harness import SCRATCH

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
