"""Packed per-bone scalar channels. Check skipped runs, cosmetic routing, masks and weighted accumulation."""
import random
from struct import pack, pack_into

from harness import HEAP, SCRATCH
from xanim_fixture import POOL, STRIDE, setup_tree


VALUES = b"\x3e" * (80 * 4)
MAP = pack("<10H", 0, 0x17F, 32, 0x8000, 0x8021, 5, 6, 31, 0x803F, 0)


def parts(seed, frames, address):
    r = random.Random(seed)
    buf = bytearray(0x100)
    pack_into("<HH", buf, 0x20, frames, 10)
    pack_into("<Q", buf, 0xA0, address + 0x100)
    buf[0x2A] = int(seed % 6 != 0)
    for i in range(10):
        if i == 5:
            buf.extend(pack("<H", 0x8001))  # skip this bone and the next
        elif i != 6:
            n = r.randrange(2, 9) if frames else 1
            buf.extend(pack("<Hff", n, r.uniform(-1, 1), r.uniform(-2, 2)))
            keys = [0] + sorted(r.sample(range(1, frames), n - 2)) + [frames] if frames else [0]
            code = "B" if frames < 256 else "H"
            buf.extend(pack(f"<{n}{code}", *keys))
            buf.extend(r.randbytes(n))
    return bytes(buf)


def mapping(w):
    w.u64(0x143B1F308, SCRATCH + 0xE000)
    w.write(SCRATCH + 0xE000 + 28 + 4 + 0x32, MAP)


def direct(width, add):
    for seed in range(80):
        frames = {8: 210, 16: 965}.get(width, (0, 255, 256, 930)[seed % 4])
        time = (0, 0.1, 0.46, 0.9, 0.995)[seed % 5]
        if not width and seed % 7 == 0:
            time = 1.0
        args = [parts(seed, frames, HEAP), MAP if width else 1, ("f", time),
                ("f", seed / 31), VALUES, pack("<12I", *([0x55] * 12)), VALUES]
        if not add:
            args.append(pack("<24I", *([0x55] * 24)))
        yield {"args": args, "setup": mapping}


def traversal(leaf):
    def setup(seed):
        def init(w):
            setup_tree(seed)(w)
            mapping(w)
            for i in range(4, 8):
                address = SCRATCH + i * 0x800
                w.write(address, parts(seed + i, 800 if i % 2 else 64, address))
                w.u64(POOL + i * STRIDE + 8, address)
                w.u32(POOL + i * STRIDE + 0x30, 1)

        return init

    for seed in range(24):
        for i in (range(4, 8) if leaf else range(1, 8)):
            args = [] if leaf else [0]
            args.extend([POOL + i * STRIDE, ("f", 0.75), VALUES, 52, VALUES, 67, bytes([seed % 2])])
            yield {"args": args, "setup": setup(seed)}


CASES = [
    {"symbol": "?XAnimAccumulateExtra8@@YAXPEBUXAnimParts@@PEBGMMPEAMPEAI2@Z", "ret": "void", "inputs": list(direct(8, True))},
    {"symbol": "?XAnimAccumulateExtra16@@YAXPEBUXAnimParts@@PEBGMMPEAMPEAI2@Z", "ret": "void", "inputs": list(direct(16, True))},
    {"symbol": "?XAnimSetExtra8@@YAXPEBUXAnimParts@@PEBGMMPEAMPEAI23@Z", "ret": "void", "inputs": list(direct(8, False))},
    {"symbol": "?XAnimSetExtra16@@YAXPEBUXAnimParts@@PEBGMMPEAMPEAI23@Z", "ret": "void", "inputs": list(direct(16, False))},
    {"symbol": "?XAnimAccumulateExtra@@YAXPEBUXAnimParts@@IMMPEAMPEAI1@Z", "ret": "void", "inputs": list(direct(0, True))},
    {"symbol": "?XAnimSetExtra@@YAXPEBUXAnimParts@@IMMPEAMPEAI12@Z", "ret": "void", "inputs": list(direct(0, False))},
    {"symbol": "?XAnimCalcExtraLeaf@@YAXPEBUXAnimInfo@@MPEAMF1GPEA_N@Z", "ret": "void", "inputs": list(traversal(True))},
    {"symbol": "?XAnimCalcExtra@@YAXPEBUDObj@@PEBUXAnimInfo@@MPEAMF2GPEA_N@Z", "ret": "void", "inputs": list(traversal(False))},
]
