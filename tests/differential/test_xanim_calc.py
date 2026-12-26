"""Store animation sampling. Exercise sparse nonuniform tables and separate cosmetic matrices."""
import random
from struct import pack, pack_into

from harness import HEAP, SCRATCH
from xanim_fixture import POOL, STRIDE, setup_tree


def clear():
    r = random.Random(0x142404D00)

    def setup(seed):
        def init(w):
            w.write(SCRATCH + 0x18030, random.Random(seed).randbytes(48))

        return init

    for n in (0, 1, 2, 7, 31, 32, 33, 64, 128, 383, 384):
        for seed in range(3):
            obj = bytearray(0x130)
            pack_into("<H", obj, 0x11A, n // 3)
            pack_into("<h", obj, 0x120, n)
            mats = r.randbytes(32 * n + 16)
            yield {"args": [bytes(obj), mats, SCRATCH, 0], "setup": setup(seed)}
            yield [bytes(obj), mats, 0, r.randbytes(len(mats))]


def extra_channel():
    def setup(seed):
        def init(w):
            setup_tree(seed)(w)
            for i in range(4, 8):
                data = bytearray(0x40)
                data[0x2A] = (seed >> (i - 4)) & 1
                w.u64(POOL + i * STRIDE + 8, w.alloc(bytes(data)))

        return init

    for seed in range(16):
        for i in range(8):
            yield {"args": [POOL + i * STRIDE], "setup": setup(seed)}


def keys(code):
    r = random.Random(0x1424065D0)
    for _ in range(50):
        frames = r.randrange(8, 256) if code == "B" else r.randrange(256, 65536)
        indices = [0] + sorted(r.sample(range(1, frames), r.randrange(min(16, frames)))) + [frames]
        for frame in (0, indices[-2], r.random() * frames, frames - 0.5):
            yield [pack("<ffI", frame / frames, frame, int(frame)), pack(f"<{len(indices)}{code}", *indices),
                   len(indices) - 1, b"\xcc" * 8, b"\xcc" * 8]


def merges():
    r = random.Random(0x142406560)
    for i in range(64):
        yield [r.randbytes(64), r.randbytes(64) if i % 2 else HEAP + 4 * (i % 5)]


def layered(additive, masked):
    def setup(seed):
        def init(w):
            w.write(SCRATCH + 0x18030, random.Random(seed).randbytes(48))

        return init

    r = random.Random(0x142406ED0)
    for i in range(96):
        n = (0, 1, 2, 5, 9, 12, 31, 35)[i % 8]
        source, dest = bytearray(32 * n + 16), bytearray(32 * n + 16)
        for j in range(n):
            for buf in (source, dest):
                pack_into("<8f", buf, j * 32, *(r.uniform(-2, 2) for _ in range(8)))
            if j % 7 == 3:
                source[j * 32:j * 32 + 16] = bytes(16)
            if j % 6 == 4:
                pack_into("<f", source, j * 32 + 28, 0)
        weight = ("f", (0, 1, 0.5, -1, 0.33)[i % 5])
        if additive:
            args = [bytes(dest), bytes(source), weight, n] + ([SCRATCH] if masked else [])
        else:
            args = [n, SCRATCH if masked else 0, weight, bytes(source), bytes(dest)]
        yield {"args": args, "setup": setup(i)}


CASES = [
    {"symbol": "?sub_142406ED0@@YAXHPEBUXAnimCalcAnimInfo@@MPEBUDObjAnimMat@@PEAU2@@Z", "ret": "void", "inputs": list(layered(False, True))},
    {"symbol": "?sub_142407170@@YAXHPEBUXAnimCalcAnimInfo@@MPEBUDObjAnimMat@@PEAU2@@Z", "ret": "void", "inputs": list(layered(False, False))},
    {"symbol": "?sub_1424073B0@@YAXPEAUDObjAnimMat@@0MHPEBUXAnimCalcAnimInfo@@@Z", "ret": "void", "inputs": list(layered(True, True))},
    {"symbol": "?sub_1424076D0@@YAXPEAUDObjAnimMat@@0MH@Z", "ret": "void", "inputs": list(layered(True, False))},
    {"symbol": "?XAnimClearRotTransArray@@YAXPEBUDObj@@PEAUDObjAnimMat@@PEBUXAnimCalcAnimInfo@@1@Z", "ret": "void", "inputs": list(clear())},
    {"symbol": "?DObjAnimHasExtraChannel_r@@YA_NPEBUXAnimInfo@@@Z", "ret": "char", "inputs": list(extra_channel())},
    {"symbol": "?XAnimMergePartBits@@YAXPEAIPEBI@Z", "ret": "void", "inputs": list(merges())},
    {"symbol": "?XAnim_GetTimeIndex8@@YAXPEBUXAnimTime@@PEBEHPEAHPEAM@Z", "ret": "void", "inputs": list(keys("B"))},
    {"symbol": "?XAnim_GetTimeIndex16@@YAXPEBUXAnimTime@@PEBGHPEAHPEAM@Z", "ret": "void", "inputs": list(keys("H"))},
]
