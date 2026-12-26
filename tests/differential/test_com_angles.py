"""Degree wrapping, tracking and sampled curves in universal/com_math.cpp."""
import random
import struct


def args(*values):
    return [("f", x) for x in values]


def tracks():
    r = random.Random(0x142387070)
    inputs = []
    for target in (0.0, 0.0009, 0.001, 0.0011, -7, 7, 180, -180, 540, -900):
        for rate in (-3, 0, 0.25, 1, 7, 10):
            inputs.append(args(target, 0, rate, 1))
    for _ in range(120):
        inputs.append(args(r.uniform(-1080, 1080), r.uniform(-1080, 1080), r.uniform(-5, 20), r.uniform(0, 0.5)))
    return inputs


def graph():
    r = random.Random(0x1423872A0)
    inputs = [[0, 0, ("f", 0.5)], [1, 0, ("f", 0.5)]]
    for n in range(2, 15):
        knots = [(i / (n - 1), r.uniform(-10, 10)) for i in range(n)]
        data = b"".join(struct.pack("<2f", x, y) for x, y in knots)
        for frac in (-1.0, 0.0, 0.5, r.random(), 1.0, 1.25):
            inputs.append([n, data, ("f", frac)])
    # An exact duplicate at the first knot divides by zero.
    inputs.append([2, struct.pack("<4f", 0, 1, 0, 2), ("f", 0.0)])
    return inputs


def angles():
    r = random.Random(0x142389BE0)
    values = [0.0, -0.0, -1e-7, 1e-7, 179.99998, 180.0, -180.0, 359.99997, 360.0, -720.0, 540.0]
    values.extend(r.uniform(-1e5, 1e5) for _ in range(96))
    return values


def subtract():
    vectors = [struct.pack("<3f", a, -a, 180.0) for a in angles()]
    return [[a, b, b"\xcc" * 16] for a, b in zip(vectors, reversed(vectors))]


CASES = [
    {"symbol": "?LinearTrack@@YAMMMMM@Z", "ret": "float", "inputs": tracks()},
    {"symbol": "?LinearTrackAngle@@YAMMMMM@Z", "ret": "float", "inputs": tracks()},
    {"symbol": "?DiffTrackAngle@@YAMMMMM@Z", "ret": "float", "inputs": tracks()},
    {"symbol": "?GraphGetValueFromFraction@@YAMHQEAY01$$CBMM@Z", "ret": "float", "inputs": graph()},
    {"symbol": "?AnglesSubtract@@YAXPEBM0PEAM@Z", "ret": "void", "inputs": subtract()},
    {"symbol": "?AngleNormalize360@@YAMM@Z", "ret": "float", "inputs": [args(a) for a in angles()]},
    {"symbol": "?AngleDelta@@YAMMM@Z", "ret": "float", "inputs": [args(a, b) for a in angles() for b in (0, 45)]},
]
