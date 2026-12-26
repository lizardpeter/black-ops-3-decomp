"""UI3D atlas bounds, padding, failed packs and the screen placement at each window size."""
import itertools
import random
import struct

import syms
from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9


WINDOWS = syms.va("g_ui3d_windows")
SIZES = ((0, 0), (0, 125), (125, 0), (640, 480), (3072, 1680), (4096, 1681), (-15, 256), (100, -17))


def window(index, width, height, packed):
    def setup(w):
        if 0 <= index < 126:
            data = bytearray(random.Random(0x141E09110 + index).randbytes(0xB4))
            struct.pack_into("<ii", data, 0xA0, width, height)
            data[0xB0] = packed
            w.write(WINDOWS + index * 0xB4, data)
    return setup


def pack(success):
    def fake(mu):
        packer, width, height, result = [mu.reg_read(reg) for reg in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]
        _MACHINES[id(mu)].observed.append(("pack", packer, width & 0xFFFFFFFF, height & 0xFFFFFFFF))
        mu.mem_write(result, struct.pack("<iii", 517, 233, 0))
        return success
    return fake


CASES = [
    {"symbol": "?R_UI3D_SetupTextureWindow@@YAXHHH@Z", "ret": "void",
     "inputs": [{"args": [i, x, y], "setup": window(i, x + dx, y + dy, 1)}
                for i, (x, y), (dx, dy) in itertools.product((-1, 0, 7, 125, 126), SIZES, ((0, 0), (1, 0), (0, -1)))]},
    {"symbol": "?R_UI3D_PackWindow@@YAXH@Z", "ret": "void",
     "inputs": [{"args": [i], "setup": window(i, x, y, packed), "fakes": {"OnlineBinPacker_Pack": pack(success)}}
                for i, (x, y), packed, success in itertools.product((-1, 0, 7, 125, 126), SIZES, (0, 1), (0, 1))]},
]
