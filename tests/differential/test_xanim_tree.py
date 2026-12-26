"""Compare tree searches and all state writes to the original animation pool."""
import random
from struct import pack_into

from harness import HEAP
from xanim_fixture import trees


def next_notes():
    r = random.Random(0x1423FE860)
    for seed in range(20):
        count = seed % 10
        buf = bytearray(0x200)
        pack_into("<QB", buf, 0xC0, HEAP + 0xD0 if count else 0, count)
        for j in range(count):
            pack_into("<f", buf, 0xD4 + 16 * j, r.choice((0, 0.25, 0.5, 0.75, 1, 2)))
        for time in (-1, 0, 0.25, 0.49, 0.5, 0.75, 1):
            yield [bytes(buf), ("f", time)]


def lookups():
    return trees(lambda tree, i, seed: [tree, i])


def timed(first):
    return trees(lambda tree, i, seed: first(tree, i) + [("f", (-0.0, 0, 0.125, 0.7, 1, 1.5)[seed % 6])])


CASES = [
    {"symbol": "?XAnimGetAverageRateFrequency@@YAMPEBUXAnimTree@@I@Z", "ret": "float", "inputs": lookups()},
    {"symbol": "?XAnimGetNextNotifyIndex@@YAGPEBUXAnimParts@@M@Z", "ret": "short", "inputs": list(next_notes())},
    {"symbol": "?XAnimResetTime@@YAXI@Z", "ret": "void", "inputs": trees(lambda tree, i, seed: [i])},
    {"symbol": "?XAnimGetSubtreeInfoIndex@@YAIHI@Z", "ret": "int",
     "inputs": trees(lambda tree, i, seed: [i, 1 + seed % 7])},
    {"symbol": "?XAnimGetInfoIndex@@YAIPEBUXAnimTree@@H@Z", "ret": "int", "inputs": lookups()},
    {"symbol": "?XAnimGetTime@@YAMPEBUXAnimTree@@H@Z", "ret": "float", "inputs": lookups()},
    {"symbol": "?XAnimGetWeight@@YAMPEBUXAnimTree@@H@Z", "ret": "float", "inputs": lookups()},
    {"symbol": "?XAnimGetCurrentDeathAnim@@YAHPEBUXAnimTree@@I@Z", "ret": "int", "inputs": lookups()},
    {"symbol": "?XAnimGetDescendantWithGreatestWeight@@YAIPEBUXAnimTree@@I@Z", "ret": "int", "inputs": lookups()},
    {"symbol": "?XAnimSetSyncParentTime@@YAXIM@Z", "ret": "void", "inputs": timed(lambda tree, i: [i])},
    {"symbol": "?XAnimSetTime@@YAXPEAUXAnimTree@@HM@Z", "ret": "void", "inputs": timed(lambda tree, i: [tree, i])},
]
