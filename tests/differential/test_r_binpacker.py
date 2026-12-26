"""The complete skyline is in image memory so every insertion, removal, merge and clip is compared."""
import itertools
import random
import struct

import syms


SEGMENTS = syms.va("unk_144F55D60")
NEW = "??_U@YAPEAX_K@Z"
DELETE = "??_V@YAXPEAX@Z"


def packer(width, count, allocated=False):
    return struct.pack("<QiiQiB3s", 0x111100000001, width, 64, SEGMENTS, count, allocated, b"abc")


def skyline(segments):
    data = b"".join(struct.pack("<iii", x, y, width) for x, y, width in segments)
    return lambda w: w.write(SEGMENTS, data + b"\xCC" * 48)


def trials():
    rng = random.Random(0x141D9C100)
    pack, fits, place = [], [], []
    for i in range(192):
        segments = []
        x = 0
        for j in range(1 + i % 9):
            width = rng.randrange(1, 20)
            segments.append((x, rng.randrange(8) * 4, width))
            x += width
        setup = skyline(segments)
        obj = packer(x, len(segments))
        width = rng.choice((1, x - 1, x, x + 1, rng.randint(1, x)))
        height = rng.choice((4, 8, 32, 64, rng.randint(1, 64)))
        pack.append({"args": [obj, width, height, bytes(12)], "setup": setup})
        index = rng.randrange(len(segments))
        left, y, span = segments[index]
        top = rng.choice((y + height, 0, 1000))
        best = struct.pack("<6i", -1, -1, 255, span + (i % 3) - 1, top, -1)
        fits.append({"args": [obj, index, width, height, best], "setup": setup})
        if left + 1 < x:
            size = rng.randint(1, x - left - 1)
            candidate = struct.pack("<6i", left, y, 0, span, y + height, index)
            place.append({"args": [obj, candidate, size, height], "setup": setup})

    # Exercise both directions of the merge loop, including index zero and the first segment after it.
    segments = [(0, 8, 4), (4, 8, 3), (7, 4, 4), (11, 8, 6), (17, 0, 13)]
    for width in range(1, 23):
        candidate = struct.pack("<6i", 7, 4, 0, 4, 8, 2)
        place.append({"args": [packer(30, 5), candidate, width, 4], "setup": skyline(segments)})
    pack.append({"args": [packer(30, 0), 1, 1, b"X" * 12], "setup": skyline([])})
    return pack, fits, place


PACK, FIT, PLACE = trials()
CASES = [
    {"symbol": "?sub_141D9C070@@YAPEAUOnlineBinPacker@@PEAU1@HHPEAUSkylineSegment@@@Z", "ret": "int64",
     "inputs": [[b"X" * 32, width, height, ptr] for width, height, ptr in itertools.product((0, 1, 1024, 3072), (0, 1680), (0, SEGMENTS + 64))],
     "observe": {NEW: "q"}, "fakes": {NEW: lambda mu: SEGMENTS}},
    {"symbol": "?sub_141D9C490@@YAPEAUOnlineBinPacker@@PEAU1@I@Z", "ret": "int64",
     "inputs": [[packer(256, 4, allocated), flags] for flags, allocated in itertools.product((0, 1, 2, 3, 255), (False, True))],
     "observe": {DELETE: "q", "sub_142CFDB50": "qq"}, "fakes": {DELETE: lambda mu: None, "sub_142CFDB50": lambda mu: None}},
    {"symbol": "?sub_141D9C1E0@@YA_NPEBUOnlineBinPacker@@HHHPEAUSkylinePlacement@@@Z", "ret": "char", "inputs": FIT},
    {"symbol": "?sub_141D9C2C0@@YAXPEAUOnlineBinPacker@@PEBUSkylinePlacement@@HH@Z", "ret": "void", "inputs": PLACE},
    {"symbol": "?OnlineBinPacker_Pack@@YA_NPEAUOnlineBinPacker@@HHPEAUPackedBin@@@Z", "ret": "char", "inputs": PACK},
]
