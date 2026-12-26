"""Distance, LOD bias and mesh selection. Check request counts and bitsets in the streaming buffers."""
import random
from struct import pack, pack_into


POOL = 0x147428A30
BITS = 0x148B7E980
REQUESTS = 0x148B82F80
INDEX = 0x148C0EF88
SLOTS = (0, 31, 32, 43, 96, 301, 4095, 16001)


def streaming(flags, frame):
    def setup(w):
        w.u32(INDEX, frame)
        for i, state in enumerate(flags):
            slot = SLOTS[i]
            w.u64(POOL + 0x78 * slot + 0x70, w.alloc(pack("<I", state)) if state is not None else 0)
            w.u32(BITS + frame * 0x1180 + 4 * (slot // 32), 0x1024)
            w.u32(REQUESTS + frame * 0x23000 + 4 * slot, 23 + i)

    return setup


def model(n):
    buf = bytearray(0x150)
    pack_into("<I8f", buf, 0x40, n, 1.25, 0.5, 0.4, 1.1, 1.25, 1.75, 0, 1)
    pack_into("<8f", buf, 0x64, 100, 50, 25, 16, 9, 4, 2, 1)
    pack_into("<bb", buf, 0x84, min(n - 1, 2), min(n - 1, 4))
    for i, slot in enumerate(SLOTS[:n]):
        pack_into("<Q", buf, 0x88 + i * 8, POOL + slot * 0x78)
    return bytes(buf)


def params(i):
    buf = bytearray(0x30)
    pack_into("<B3x4fi3f", buf, 0xC, i % 3, 0.5 + i % 4, i % 5, 0, 1.5, i % 4,
              (-1, 0, 0.5, 1.5)[i % 4], (0, 10, 20, 40, 80)[i % 5], 2.5)
    return bytes(buf)


def selectors():
    r = random.Random(0x14241B330)
    yield [model(0), -1]
    for flags in ((3, 1, 1, 1), (1, 1, 3, 1), (1, 1, 1, 1), (None, 1, 1, 1), (1, 0, 3, 7)):
        for lod in range(-1, 4):
            yield {"args": [model(4), lod], "setup": streaming(flags, 1)}
    for i in range(150):
        flags = [r.choice((None, 0, 1, 1, 3, 7, 19, 0x23)) for _ in SLOTS]
        yield {"args": [model(8), r.randrange(-1, 8)], "setup": streaming(flags, i % 4)}


def distances():
    r = random.Random(0x14241B1B0)
    for i in range(200):
        count = 1 + i % 8
        dist, radius = r.uniform(-2, 50), r.uniform(0, 10)
        yield [params(i), ("f", dist), ("f", r.uniform(-1, 2)), ("f", radius), ("f", r.uniform(0, 5)),
               count, pack("<8f", 100, 75, 50, 25, 16, 8, 4, 1)]
        status = [r.choice((0, 1, 3, 7)) for _ in SLOTS]
        yield {"args": [params(i), model(count), ("f", radius), ("f", dist), ("f", r.random()), i % 8],
               "setup": streaming(status, i % 4)}


CASES = [
    {"symbol": "?XModelSelectStreamableLod@@YACPEBUXModel@@C@Z", "ret": "char", "inputs": list(selectors())},
    {"symbol": "?XModelCalcLodForDist@@YAHPEBUGfxLodParms@@MMMMHPEBM@Z", "ret": "int",
     "inputs": [args for args in distances() if isinstance(args, list)]},
    {"symbol": "?XModelGetLodForDist@@YACPEBUGfxLodParms@@PEBUXModel@@MMMH@Z", "ret": "char",
     "inputs": [args for args in distances() if isinstance(args, dict)]},
]
