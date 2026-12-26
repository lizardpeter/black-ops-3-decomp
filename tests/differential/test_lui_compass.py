"""Compass colors, explicit dimensions, fallback dvars and scale bounds."""
import struct

from harness import SCRATCH, _MACHINES
import syms
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_XMM0


def colors(w):
    for client in (0, 1):
        base = syms.va("unk_1599AE1E0") + 300 * client
        for offset in (80, 100):
            w.write(base + offset, struct.pack("<4f", client, offset / 128, 1.25, -0.5))


def scales(global_scale, local_scale):
    def setup(w):
        for i, suffix in enumerate(("77B528", "7B7B18", "7B7B00", "7B7B10", "7B7AF8", "7B7AD8")):
            w.u64(syms.va("unk_143" + suffix), 100 + i)
        w.write(syms.va("unk_14A2165CC"), struct.pack("<f", global_scale))
        w.write(SCRATCH, struct.pack("<f", local_scale))
    return setup


def dvar(mu):
    key = mu.reg_read(UC_X86_REG_RCX)
    _MACHINES[id(mu)].observed.append(("Dvar_GetFloat", key))
    value = (61.5, 39.125, 16, 18, 40, 8)[key - 100]
    mu.reg_write(UC_X86_REG_XMM0, struct.unpack("<I", struct.pack("<f", value))[0])


VALUES = (-2, 0, 1, 2, 4.99, 5, 10, float("nan"))
CASES = [
    {"symbol": "?sub_142135780@@YAXHHPEAM_N@Z", "ret": "void",
     "inputs": [{"args": [i, sel, struct.pack("<4f", 0, 0, 0, alpha), keep], "setup": colors}
                for i in (0, 1) for sel in (-1, 0, 1, 2, 3) for alpha in VALUES for keep in (0, 1)]},
    {"symbol": "?sub_142137340@@YA_NHPEAM0PEBM@Z", "ret": "char", "fakes": {"Dvar_GetFloat": dvar},
     "inputs": [{"args": [mode, bytes(4), bytes(4), struct.pack("<2f", x, y)], "setup": scales(0, 0)}
                for mode in (0, 1, 2) for x in VALUES for y in VALUES]},
    {"symbol": "?sub_142137430@@YAMPEBD@Z", "ret": "float", "fakes": {"Dvar_GetFloat": dvar},
     "inputs": [{"args": [SCRATCH - 0x2E7590], "setup": scales(x, y)} for x in VALUES for y in VALUES]},
]
