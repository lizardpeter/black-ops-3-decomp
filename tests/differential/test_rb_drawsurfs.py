"""Surface list walkers: multielement runs, missing techniques, depth state choices and UI3D constants."""
import itertools
import random
import struct

import syms
from harness import SCRATCH
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RDX

VIEW = SCRATCH + 0x10000
SURFS = SCRATCH + 0x1000
PARTS = bytes(0x7E0) + random.Random(0x141E0A030).randbytes(6 * 16)


def draw_run(mu):
    index = mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF
    count = struct.unpack("<I", mu.mem_read(mu.reg_read(UC_X86_REG_RDX) + 16, 4))[0]
    return min(1 + index % 3, count - index)


def draw_setup(w, extra, technique, missing):
    w.write(VIEW + 0xB24C8, bytes([extra]))
    w.write(VIEW + 0xB0E70, PARTS)
    for i in range(8):
        draw = SURFS + 0x80 + i * 8
        material = SCRATCH + 0x2000 + i * 0x1000
        table, shader, mapping = material + 0x300, material + 0x600, material + 0xA00
        key = 65535 - i
        w.u64(SURFS + 8 * i, draw)
        w.u64(draw, (key << 27) | 0x8000000002000001)
        w.u64(syms.va("unk_1486C3A80") + key * 8, material)
        w.u64(material + 0x278, table)
        w.u64(table + 0x10 + technique * 8, 0 if missing and i % 2 == 0 else shader)
        w.u64(shader + 0x2C8, mapping)
        w.u32(shader + 0x50, 128 + i)
        w.u64(shader + 0x58, 0x100000111 + i)
        w.u32(mapping + 0x30, 0x10203C0 + i)
        for offset in range(0x38, 0x70, 8):
            w.u64(mapping + offset, 0x100000000 + mapping + offset)


def draws(depth):
    out = []
    for camera, dirty, extra in itertools.product((0, 256), (0, 1), (None, 0, 128)):
        state = bytearray([0xFF]) * 0x8110
        state[0x2308] = dirty
        struct.pack_into("<f", state, 0x22C8, -12.5)
        state = bytes(state)
        for flags in range(8):
            technique = 4 + flags
            count = 0 if not camera and not flags else flags + 1
            info = struct.pack("<QQIIIIIB3x", 0 if extra is None else VIEW, SURFS, count, camera, 0, 0, 1, technique)
            args = [state, info]
            if depth:
                args += [(flags >> i) & 1 for i in range(3)]
            out.append({"args": args,
                        "setup": lambda w, extra=extra, technique=technique, missing=dirty:
                            draw_setup(w, extra or 0, technique, missing)})
    return out


STEPS = {"R_Set3D": "q", "R_FlushViewportAndScissorUnconditional": "q", "R_SetGameTime": "qbf", "R_SetSubpixelOffset": "qb",
         "R_SetStateInternal": "qqqqb", "R_SetShaderPipeline": "qq", "R_SetupDrawMethodArgs": "qiq"}
FAKES = {**dict.fromkeys(STEPS, lambda mu: None), "sub_141D45D40": draw_run, "sub_141D45910": draw_run}
STEPS = {**STEPS, "sub_141E0A030": "qq", "sub_141D45D40": "qqi", "sub_141D45910": "qqi"}
CASES = [
    {"symbol": "?R_DrawSurfs@@YAXPEADPEBUGfxDrawCallList@@@Z", "ret": "void", "inputs": draws(False), "observe": STEPS, "fakes": FAKES},
    {"symbol": "?R_DrawSurfsDepthOnly@@YAXPEADPEBUGfxDrawCallList@@_N22@Z", "ret": "void", "inputs": draws(True),
     "observe": STEPS, "fakes": FAKES},
    {"symbol": "?sub_141E0A030@@YAXPEADPEBD@Z", "ret": "void",
     "inputs": [[bytes([fill]) * 0x2200, parts] for fill, parts in itertools.product((0, 255), (0, PARTS))]},
]
