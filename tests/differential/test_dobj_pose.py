"""Hierarchy traversal across model attachments and duplicate bone pairs."""
from struct import pack, pack_into

from unicorn.x86_const import UC_X86_REG_RDX, UC_X86_REG_R8

from dobj_fixture import dobj
from harness import HEAP


IS_IK = 0x14253D300
SET_IK_BITS = 0x142536020
BASE_SKEL = 0x1423F91D0


def setup(w):
    w.u64(0x143B1F308, HEAP + 0x180 - 32)


def cases(pose):
    for seed in range(12):
        obj = bytearray(dobj(seed, [13, 12, 14]))
        pack_into("<I", obj, 0x104, 1)
        pack_into("<3h", obj, 0x218, -1, 7, 21 if seed % 3 else -1)
        pack_into("<Q", obj, 0x338, HEAP + 0x700)
        for j in range(13):
            pack_into("<8I", obj, 0x700 + 32 * j, *(seed + j * 100 + k for k in range(8)))
        if seed % 2:
            pack_into("<II", obj, 0x180, 0x80000000 >> 16, 0x80000000 >> 3)
            pack_into("<4h", obj, 0x1B0, 16, 2, 35, 16)
        for i in (0, 9, 12, 13, 16, 22, 25, 32, 35, 38):
            yield {"args": [bytes(obj), i, b"\xa5" * (32 if pose else 48)], "setup": setup,
                   "fakes": {IS_IK: lambda mu, s=seed: int(s % 4 == 0)}}


def set_bits(mu):
    mu.mem_write(mu.reg_read(UC_X86_REG_RDX) + 44, pack("<I", 0x12345678))


def skeleton(mu):
    bits = bytes(mu.mem_read(mu.reg_read(UC_X86_REG_R8), 48))
    target = mu.reg_read(UC_X86_REG_RDX)
    for i in range(39):
        mu.mem_write(target + 32 * i, pack("<I", i) + bits[:24] + bits[-4:])


CASES = [
    {"symbol": "?DObjAddHierarchyBits@@YAXPEAUDObj@@FPEAI@Z", "ret": "void", "fakes": {SET_IK_BITS: set_bits},
     "observe": {IS_IK: "q", SET_IK_BITS: "qq"}, "inputs": list(cases(False))},
    {"symbol": "?DObjGetBasePoseMatrix@@YAXPEAUDObj@@FPEAUDObjAnimMat@@@Z", "ret": "void", "fakes": {SET_IK_BITS: set_bits, BASE_SKEL: skeleton},
     "observe": {IS_IK: "q", SET_IK_BITS: "q", BASE_SKEL: "q"}, "inputs": list(cases(True))},
]
