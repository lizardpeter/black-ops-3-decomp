"""XAnim sync inheritance, loop conflicts, default assets and debug name fallback."""
from struct import pack_into

from harness import HEAP
from xanim_fixture import POOL, STRIDE


STRINGS = POOL + 100 * STRIDE
DEFAULT = 0x1414DCB80
FORMAT = 0x1423B4CF0
ERROR = 0x142210B90


def setup(w):
    w.u64(0x143B1F308, STRINGS)
    for i in range(1, 8):
        w.write(STRINGS + i * 28 + 4, b"node%d\0" % i)
    w.u32(0x15A122D54, 19)


def entries(seed):
    data = bytearray(0x500)
    pack_into("<I", data, 0, 7)
    if seed % 2:
        pack_into("<Q", data, 0x18, HEAP + 0x100)
    for i in range(5):
        start = 0x28 + 24 * i
        pack_into("<I", data, 0x100 + 4 * i, 1 + i)
        if i < 2:
            flags = (seed // 2 if i == 0 else seed // 7) & 3
            flags |= (0x20, 0x40, 0x80, 0x10)[(seed + i) % 4]
            pack_into("<HH12xHH", data, start, 1, 2, flags, 1 + 2 * i)
        else:
            parts = 0x200 + 0x60 * i
            pack_into("<Q", data, start + 16, HEAP + parts)
            pack_into("<Q", data, parts, HEAP + parts + 0x30)
            pack_into("<B", data, parts + 0x24, (seed + i) % 2)
            pack_into("<16s", data, parts + 0x30, b"asset%d" % i)
    return bytes(data)


def sync_cases(debug):
    for seed in range(48):
        for i in range(5 if debug else 3):
            args = [entries(seed), i]
            if not debug:
                args.append((0, 0, 0, 1, 2, 0x62)[seed % 6])
            yield {"args": args, "setup": setup, "fakes": {DEFAULT: lambda mu, s=seed: int(s % 5 == 0)}}


FAKES = {FORMAT: lambda mu: HEAP + 0x4F0, ERROR: lambda mu: None}
CASES = [
    {"symbol": "?XAnimGetAnimDebugName@@YAPEBDPEBUXAnim@@H@Z", "ret": "int64", "fakes": FAKES,
     "observe": {DEFAULT: "is", FORMAT: "si"}, "inputs": list(sync_cases(True))},
    {"symbol": "?XAnimSetupSyncNodes_r@@YAXPEAUXAnim@@HH@Z", "ret": "void", "fakes": FAKES,
     "observe": {DEFAULT: "is", FORMAT: "si", ERROR: "siis"}, "inputs": list(sync_cases(False))},
]
