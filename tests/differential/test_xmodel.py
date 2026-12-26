"""Store model-space bounds, pose conversion and flattened submodel bone operations."""
import random
from struct import pack, pack_into

from harness import HEAP


def transforms():
    yield [bytes(32), b"\xcc" * 56]
    yield [pack("<8f", 0, -0.0, 0, 1, 2, -3, 5, 2), b"\xcc" * 56]
    r = random.Random(0x1424189F0)
    for _ in range(128):
        yield [pack("<8f", *(r.uniform(-10, 10) for _ in range(8))), b"\xcc" * 56]


def models():
    r = random.Random(0x14241B6D0)
    for seed in range(12):
        buf = bytearray(0xC00)
        pack_into("<i4xQ", buf, 0x140, seed % 4, HEAP + 0x150)
        for i, bones in enumerate((6, 0, 9, 5)):
            base = 0x300 * i
            if i:
                pack_into("<Q", buf, 0x150 + (i - 1) * 0x28, HEAP + base)
            roots = min(bones, 1 + seed % 2)
            pack_into("<BB6xQQ", buf, base + 8, bones, roots, HEAP + base + 0x200, HEAP + base + 0x240)
            for j in range(bones):
                pack_into("<I", buf, base + 0x200 + j * 4, j % 5 + 1)
                if j >= roots:
                    buf[base + 0x240 + j - roots] = j - r.randrange(j)
        yield bytes(buf)


def bounds():
    r = random.Random(0x14241B020)
    out = b"\xcc" * 20
    for seed in range(100):
        buf = bytearray(0x300)
        pack_into("<Qi", buf, 0xD8, HEAP + 0x150, seed % 8)
        for i in range(seed % 8):
            pack_into("<6f", buf, 0x15C + 0x30 * i, *(r.uniform(-100, 100) for _ in range(6)))
        axis = pack("<9f", *(r.uniform(-3, 3) for _ in range(9)))
        yield [bytes(buf), axis if seed % 3 else bytes(36), out, out]


CASES = [
    {"symbol": "?ConvertQuatToInverseMat@@YAXPEBUDObjAnimMat@@QEAY02M@Z", "ret": "void", "inputs": list(transforms())},
    {"symbol": "?XModelGetStaticBounds@@YAHPEBUXModel@@QEAY02$$CBMPEAM2@Z", "ret": "int", "inputs": list(bounds())},
    {"symbol": "?XModelGetNextDObjBoneIndex@@YAHPEBUXModel@@IPEAF@Z", "ret": "int",
     "inputs": [[model, name, pack("<h", index)] for model in models() for name in (1, 2, 5, 6)
                for index in (-2, 0, 5, 6, 14, 15, 20)]},
    {"symbol": "?XModelGetAllChildBones@@YAHPEBUXModel@@FPEAFHH@Z", "ret": "int",
     "inputs": [[model, parent, b"\xcc" * 52, limit, 3] for model in models()
                for parent in (0, 1, 3, 6, 9, 10, 15, 16, 20) for limit in (1, 3, 16)]},
]
