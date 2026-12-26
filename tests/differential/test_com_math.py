"""Store matrix routines in universal/com_math.cpp. Compare each output byte, including the sign of zero."""
import random
import struct
from harness import HEAP


IDENTITY = struct.pack("<16f", *(float(i % 5 == 0) for i in range(16)))
OUT = b"\xcc" * 80  # 16 floats and a guard against stores past the last row


def floats(r, n=16):
    def draw():
        if r.randrange(8) == 0:
            return r.choice([-0.0, 0.0])
        return r.uniform(-1.0, 1.0) * (2 ** r.randrange(-10, 11))

    return struct.pack(f"<{n}f", *(draw() for _ in range(n)))


def products():
    r = random.Random(0x142388870)
    data = struct.pack("<16f", *range(16))
    cases = [[IDENTITY, data, OUT], [data, IDENTITY, OUT], [bytes(64), data, OUT]]
    cases.extend([[data, floats(r), HEAP], [floats(r), data, HEAP + 0x1000]])  # out aliases in1 or in2
    # Cancellation distinguishes left-to-right summation from a tree of pairwise adds.
    cases.append([struct.pack("<16f", *([2**25, 1, -(2**25), 1] * 4)), struct.pack("<16f", *([1] * 16)), OUT])
    return cases + [[floats(r), floats(r), OUT] for _ in range(120)]


CASES = [
    {"symbol": "?MatrixMultiply44@@YAXPEBM0PEAM@Z", "ret": "void", "inputs": products()},
]
