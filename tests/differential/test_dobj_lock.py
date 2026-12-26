"""Exercise uncontended DObj locks and releases after multiple Sleep(0) yields."""
from struct import pack, unpack

from harness import HEAP


SLEEP = "KERNEL32.dll!Sleep"


def release(mu):
    remaining, = unpack("<I", mu.mem_read(HEAP + 0x100, 4))
    mu.mem_write(HEAP + 0x100, pack("<I", remaining - 1))


CASES = [
    {"symbol": "?DObjLock@@YAXPEAUDObj@@@Z", "ret": "void", "fakes": {SLEEP: release}, "observe": {SLEEP: "i"},
     "inputs": [[bytes([seed]) * 0x100 + pack("<I", seed) + bytes(0x24)] for seed in range(24)]},
]
