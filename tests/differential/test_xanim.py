"""Store XAnim entries, leaf flags, script string and model-bone lookups."""
import random
from struct import pack_into

from harness import HEAP


NAMES = (b"", b"run", b"Run", b"walk", b"idle", b"jump", b"slide", b"end")


def strings(w):
    table = bytearray(28 * len(NAMES))
    for i, name in enumerate(NAMES):
        pack_into("<20s", table, i * 28 + 4, name)
    w.u64(0x143B1F308, w.alloc(table))


def notes(buf, base, seed):
    pack_into("<QB", buf, base + 0xC0, HEAP + base + 0xD0 if seed % 7 else 0, seed % 5)
    for j, time in enumerate((0, 0.25, 0.5, 1)):
        pack_into("<IfII", buf, base + 0xD0 + j * 16, 100 + j, time, 1 + j % 3, 5)


def anims(seed, size=8, sorted_list=False):
    buf = bytearray(0x200 + 0x140 * size)
    pack_into("<i", buf, 4, size)
    if sorted_list:
        pack_into("<Q", buf, 0x20, HEAP + 0x140)
    for i in range(size):
        pack_into("<IH", buf, 0x140 + 8 * i, 3 * i + 1, size - 1 - i)
        entry = 0x28 + 24 * i
        base = 0x200 + i * 0x140
        if i < 2:
            pack_into("<HH4xH6xH", buf, entry, 1, 3, 0, (seed + i) & 0x3F)
        else:
            pack_into("<HH4xH6xQ", buf, entry, (seed + i) % 3, 0, i % 2, HEAP + base)
            name = NAMES[(seed + i) % len(NAMES)]
            pack_into("<Q", buf, base, HEAP + base + 0x120 if name else 0)
            pack_into("<8s", buf, base + 0x120, name)
            pack_into("<B", buf, base + 0x24, (seed ^ i) & 1)
            notes(buf, base, seed + i)
    return bytes(buf)


def by_id():
    for seed in range(9):
        for name in range(len(NAMES)):
            yield [anims(seed), name]
    for size in range(1, 11):
        for name in range(3 * size + 2):
            yield [anims(0, size, True), name]


def model_maps():
    r = random.Random(0x1423FDD50)
    for seed in range(48):
        n = seed % 6
        buf = bytearray(0x30 + 0x100 * n)
        for i in range(n):
            base = 0x30 + 0x100 * i
            pack_into("<Q", buf, i * 8, HEAP + base)
            regular, cosmetic = r.randrange(10), r.randrange(10)
            pack_into("<BBH4xQ", buf, base + 8, regular, 1, cosmetic, HEAP + base + 0x40)
            for j in range(regular + cosmetic):
                # Probe keys with the same low bits, including wrap from slot 2047 to slot 0.
                pack_into("<I", buf, base + 0x40 + 4 * j, r.choice((1, 2047, 4095, r.randrange(1, 99999))))
        yield [bytes(buf), n, b"\xcc" * 0x4010]


def flags():
    return [[anims(seed), i] for seed in (0, 1, 2, 3, 4, 9, 15, 18, 25, 31, 32, 33, 34, 35, 36, 48, 63)
            for i in range(8)]


def note_times():
    for seed in range(25):
        buf = bytearray(0x120)
        notes(buf, 0, seed)
        for name in (b"RUN\0", b"Walk\0", b"missing\0", 0):
            yield [bytes(buf), name]


def windows():
    for seed in range(8):
        for index in (0, 2, 3, 4, 6):
            for name in (1, 2, 3, 100):
                for start, end in ((-1, 1.5), (0, 0.5), (0.25, 1), (1, 0)):
                    yield [anims(seed), index, name, ("f", start), ("f", end)]
    yield [bytes(0x40), 0, 1, ("f", 0), ("f", 1)]  # null leaf parts


CASES = [
    {"symbol": "?XAnimGetAnimIndex@@YAHPEBUXAnim@@I@Z", "ret": "int",
     "inputs": [{"args": args, "setup": strings} for args in by_id()]},
    {"symbol": "?XAnimGetAnimIndex@@YAHPEBUXAnim@@PEBD@Z", "ret": "int",
     "inputs": [[anims(seed), name] for seed in range(16)
                for name in (0, b"run\0", b"Run\0", b"RUN\0", b"walk\0", b"end\0", b"\0")]},
    {"symbol": "?XAnimInitModelMap@@YAXPEBQEBUXModel@@IPEAUXModelNameMap@@@Z", "ret": "void", "inputs": list(model_maps())},
    {"symbol": "?XAnimHasTime@@YA_NPEBUXAnim@@H@Z", "ret": "char", "inputs": flags()},
    {"symbol": "?XAnimIsLooped@@YA_NPEBUXAnim@@H@Z", "ret": "char", "inputs": flags()},
    {"symbol": "?XAnimIsClientNode@@YA_NPEBUXAnim@@H@Z", "ret": "char", "inputs": flags()},
    {"symbol": "?XAnimGetNotetrackTimeFromPartsCharString@@YAMPEBUXAnimParts@@PEBD@Z", "ret": "float",
     "inputs": [{"args": args, "setup": strings} for args in note_times()]},
    {"symbol": "?XAnimDoesNoteTrackExistAtPosAfterTime@@YA_NPEBUXAnim@@HIMM@Z", "ret": "char", "inputs": list(windows())},
]
