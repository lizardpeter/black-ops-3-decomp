"""Delta channels with missing, constant and keyed quaternion and translation tracks."""
import random
from struct import pack_into

from harness import HEAP, SCRATCH
from xanim_fixture import POOL, STRIDE, setup_tree, tree


OUT = b"\xcc" * 24


def init_mask(w):
    # The startup copy used by the original to clear the fourth position coordinate.
    w.write(0x14C752EC0, w.m.mu.mem_read(0x142F88810, 16))


def clip(seed, frames, with_parts, address=HEAP):
    r = random.Random(seed + frames)
    buf = bytearray(0x500)
    delta = 0x100 if with_parts else 0
    if with_parts:
        pack_into("<H", buf, 0x20, frames)
        pack_into("<Q", buf, 0xF0, address + delta)
    for i, components in enumerate((3, 2, 4)):
        if (seed + i) % 7 == 0:
            continue
        base = 0x180 + i * 0x100
        pack_into("<Q", buf, delta + i * 8, address + base)
        size = (seed + i) % 9 if frames else 0
        pack_into("<H", buf, base, size)
        data = base + 0x60
        if size:
            indices = [0] + sorted(r.sample(range(1, frames), size - 1)) + [frames]
            width = "B" if frames < 256 else "H"
            pack_into(f"<{size + 1}{width}", buf, base + (0x28 if i == 0 else 0x10), *indices)
            pack_into("<Q", buf, base + (0x20 if i == 0 else 8), address + data)
        if i == 0:
            small = seed & 1
            buf[base + 2] = small
            pack_into("<6f", buf, base + 8, *(r.uniform(-5, 5) for _ in range(6)))
            buf[data:data + 64] = r.randbytes(64)
        else:
            for j in range((size + 1) * components):
                word = r.choice((0, 0x8000, 1, 0x3C00, 0xBC00, r.randrange(65536)))
                pack_into("<H", buf, (data if size else base + 8) + j * 2, word)
    return bytes(buf)


def during(frames):
    for seed in range(100):
        time = (0.0, 0.1, 0.5, 0.99, (seed % 19) / 19)[seed % 5]
        yield {"args": [clip(seed, frames, False), ("f", time), frames, OUT], "setup": init_mask}


def sample():
    for frames in (0, 31, 255, 256, 1320):
        for seed in range(36):
            time = (0.0, 0.2, 0.57, 0.98, 1.0)[seed % 5]
            yield {"args": [clip(seed, frames, True), ("f", time), OUT, OUT], "setup": init_mask}


def motion(kind):
    r = random.Random(0x1423FDFB0)
    for seed in range(140):
        buf = bytearray(clip(seed, 54 if seed % 2 else 552, True))
        pack_into("<4B", buf, 0x24, int(seed % 3 != 0), 0, int(seed % 4 != 0), int(seed % 5 != 0))
        time1 = ("f", r.random())
        time2 = ("f", 1.0 if seed % 7 == 0 else r.random())
        scale = ("f", r.uniform(-2, 2))
        initial = bytes(32) if seed % 3 else bytes([0x3E]) * 32
        if kind == "relative":
            args = [bytes(buf), scale, time1, time2, initial, seed % 2]
        elif kind == "absolute":
            args = [bytes(buf), scale, time2, initial]
        elif kind == "leaf":
            # Entry 1 points back to these parts. Its fields occupy an unused range in the fixture.
            pack_into("<H", buf, 0x42, int(seed % 5 == 0))
            pack_into("<Q", buf, 0x50, HEAP)
            args = [bytes(buf), 1, OUT, OUT, time1, time2]
        else:
            args = [bytes(buf), OUT, OUT, time2]
        yield {"args": args, "setup": init_mask}


def tree_motion(mode):
    def setup(seed):
        def init(w):
            setup_tree(seed)(w)
            init_mask(w)
            for i in range(4, 8):
                address = SCRATCH + 0x1000 * i
                parts = bytearray(clip(seed + i, 50 if i % 2 else 888, True, address))
                pack_into("<4B", parts, 0x24, seed % 2, 0, int((seed + i) % 4 != 0), 1)
                w.write(address, parts)
                w.u64(POOL + i * STRIDE + 8, address)

        return init

    for seed in range(24):
        obj = bytearray(tree(seed))
        pack_into("<Q", obj, 0, HEAP + 0x100)
        obj[0x100:0x110] = tree(seed)[:16]
        for index in range(1, 8):
            args = [bytes(obj), index]
            if mode == "tree":
                flags = (0x1, 0x10001, 0x10101, 0x101, 0x100, 0x1010100, 0x1010001)[seed % 7]
                args.extend([("f", 0.65), flags, bytes([0x3E]) * 32])
            else:
                args.extend([OUT, OUT])
                if mode == "relative":
                    args.append(seed % 2)
            yield {"args": args, "setup": setup(seed)}


CASES = [
    {"symbol": "?XAnimCalcDeltaTree@@YAXPEBUDObj@@IMUXAnimDeltaInfo@@PEAUXAnimRotPos@@@Z", "ret": "void", "inputs": list(tree_motion("tree"))},
    {"symbol": "?XAnimCalcDelta@@YAXPEBUDObj@@HPEAM1_N@Z", "ret": "void", "inputs": list(tree_motion("relative"))},
    {"symbol": "?XAnimCalcAbsDelta@@YAXPEBUDObj@@HPEAM1@Z", "ret": "void", "inputs": list(tree_motion("absolute"))},
    {"symbol": "?XAnimCalcRelDeltaParts@@YAXPEBUXAnimParts@@MMMPEAUXAnimRotPos@@H@Z", "ret": "void", "inputs": list(motion("relative"))},
    {"symbol": "?XAnimCalcAbsDeltaParts@@YAXPEBUXAnimParts@@MMPEAUXAnimRotPos@@@Z", "ret": "void", "inputs": list(motion("absolute"))},
    {"symbol": "?XAnimGetRelDelta@@YAXPEBUXAnim@@HPEAM1MM@Z", "ret": "void", "inputs": list(motion("leaf"))},
    {"symbol": "?XAnimGetAbsDelta@@YAXPEBUXAnimParts@@PEAM1M@Z", "ret": "void", "inputs": list(motion("sample"))},
    {"symbol": "?XAnim_CalcRotDeltaDuring8@@YAXPEBUXAnimDeltaPart@@MHPEAM@Z", "ret": "void", "inputs": list(during(255))},
    {"symbol": "?XAnim_CalcRotDeltaDuring16@@YAXPEBUXAnimDeltaPart@@MHPEAM@Z", "ret": "void", "inputs": list(during(555))},
    {"symbol": "?XAnim_CalcRotDelta3DDuring8@@YAXPEBUXAnimDeltaPart@@MHPEAM@Z", "ret": "void", "inputs": list(during(66))},
    {"symbol": "?XAnim_CalcRotDelta3DDuring16@@YAXPEBUXAnimDeltaPart@@MHPEAM@Z", "ret": "void", "inputs": list(during(260))},
    {"symbol": "?XAnim_CalcPosDeltaDuring8@@YAXPEBUXAnimDeltaPart@@MHPEAM@Z", "ret": "void", "inputs": list(during(177))},
    {"symbol": "?XAnim_CalcPosDeltaDuring16@@YAXPEBUXAnimDeltaPart@@MHPEAM@Z", "ret": "void", "inputs": list(during(890))},
    {"symbol": "?XAnim_CalcDeltaForTime@@YAXPEBUXAnimParts@@MPEAM1@Z", "ret": "void", "inputs": list(sample())},
    {"symbol": "?XAnim_CalcDelta3DForTime@@YAXPEBUXAnimParts@@MPEAM1@Z", "ret": "void", "inputs": list(sample())},
]
