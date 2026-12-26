"""Degree wrapping, direction vectors, tracking and sampled curves in the Store math routines."""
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


OUT = b"\xcc" * 48


def vector(x, y, z):
    return struct.pack("<3f", x, y, z)


def directions():
    inputs = [vector(x, y, z) for x in (-1, -0.0, 0.0, 1) for y in (-1, -0.0, 0.0, 1) for z in (-2, -0.0, 0.0, 2)]
    r = random.Random(0x142387B60)
    return inputs + [vector(*(r.uniform(-1000, 1000) for _ in range(3))) for _ in range(86)]


def bases():
    r = random.Random(0x14238B820)
    rotations = [vector(0, 0, 0), vector(90, 180, 270), vector(-90, 90, -180)]
    rotations.extend(vector(*(r.uniform(-540, 540) for _ in range(3))) for _ in range(96))
    return [[a, *(OUT if mask & bit else 0 for bit in (1, 2, 4))] for mask in range(8) for a in rotations[:12 if mask < 7 else 99]]


def quaternions():
    r = random.Random(0x14238BEB0)
    values = [(0, 0, 0, 0), (0, 0, 0, 1), (1, 2, -3, 4), (-2, -4, 6, -8)]
    values.extend(tuple(r.uniform(-2, 2) for _ in range(4)) for _ in range(96))
    return [[struct.pack("<4f", *q), OUT] for q in values]


def axis_inputs(padded=False):
    r = random.Random(0x142389D90)
    cases = []
    for forward, left in [((1, 0, 0), (0, 1, 0)), ((0, 0, -1), (0, -1, 0)),
                          ((1, 0, 0), (0, -1, 1)), ((1, 0, 0), (0, -1, -1))]:
        data = b"".join(vector(*v) + (b"\xcc" * 4 if padded else b"") for v in (forward, left, (0, 0, 1)))
        cases.append([data, OUT])
    n = 12 if padded else 9
    for _ in range(92):
        cases.append([struct.pack(f"<{n}f", *(r.uniform(-1, 1) for _ in range(n))), OUT])
    return cases


def rotate_angles():
    r = random.Random(0x14238A900)
    rotations = [vector(0, 0, 0), vector(90, 0, 0), vector(0, -45, 0), vector(0, 0, 180)]
    rotations.extend(vector(*(r.uniform(-360, 360) for _ in range(3))) for _ in range(96))
    return [[v, a, OUT] for v, a in zip(directions(), rotations)]


def init_trig(writer):
    # Replicate the Store startup copies of packed constants, from 140080220 through 1400804E0.
    for dst, src in (
        (0x14C7529D0, 0x142F88FB0), (0x14C752B70, 0x142F88670), (0x14C752EE0, 0x142F89630),
        (0x14C752B50, 0x142F88F90), (0x14C752D20, 0x142F88E90), (0x14C752950, 0x142F89370),
        (0x14C752C50, 0x142F88F20), (0x14C752C10, 0x142F893B0), (0x14C752930, 0x142F897D0),
        (0x14C752ED0, 0x142F894E0), (0x14C752A90, 0x142F897E0), (0x14C752D00, 0x142F894A0),
        (0x14C752EC0, 0x142F88810),
    ):
        writer.write(dst, writer.m.mu.mem_read(src, 16))


def half_angles():
    r = random.Random(0x14238BCB0)
    inputs = [vector(0, 0, 0), vector(90, 0, 0), vector(0, -90, 0), vector(0, 0, -90)]
    inputs.extend(vector(t, -t, 2 * t) for t in (-720, -540, -180, -0.0, 180, 360, 720))
    inputs.extend(vector(*(r.uniform(-1440, 1440) for _ in range(3))) for _ in range(120))
    return [{"args": [a + b"\xcc" * 4, OUT], "setup": init_trig} for a in inputs]


CASES = [
    {"symbol": "?AnglesToAxis@@YAXPEBMQEAY02M@Z", "build": "BlackOps3_MSStore", "ret": "void", "inputs": half_angles()},
    {"symbol": "?AnglesToQuat@@YAXPEBMPEAM@Z", "build": "BlackOps3_MSStore", "ret": "void", "inputs": half_angles()},
    {"symbol": "?VectorRotateAngles@@YAXPEBM0PEAM@Z", "ret": "void", "inputs": rotate_angles()},
    {"symbol": "?AxisToAngles@@YAXQEAY02$$CBMPEAM@Z", "ret": "void", "inputs": axis_inputs()},
    {"symbol": "?Axis4ToAngles@@YAXQEAY03$$CBMPEAM@Z", "ret": "void", "inputs": axis_inputs(padded=True)},
    {"symbol": "?AxisToSignedAngles@@YAXQEAY02$$CBMPEAM@Z", "ret": "void", "inputs": axis_inputs()},
    {"symbol": "?vectoyaw@@YAMPEBM@Z", "ret": "float", "inputs": [[v[:8]] for v in directions()]},
    {"symbol": "?vectopitch@@YAMPEBM@Z", "ret": "float", "inputs": [[v] for v in directions()]},
    {"symbol": "?vectoangles@@YAXPEBMPEAM@Z", "ret": "void", "inputs": [[v, OUT] for v in directions()]},
    {"symbol": "?YawVectors@@YAXMPEAM0@Z", "ret": "void",
     "inputs": [[("f", a), OUT if i & 1 else 0, OUT if i & 2 else 0] for i, a in enumerate(angles())]},
    {"symbol": "?AngleVectors@@YAXPEBMPEAM11@Z", "ret": "void", "inputs": bases()},
    {"symbol": "?QuatToAxis@@YAXPEBMQEAY02M@Z", "ret": "void", "inputs": quaternions()},
    {"symbol": "?vectosignedangles@@YAXPEBMPEAM@Z", "ret": "void", "inputs": [[v, OUT] for v in directions()]},
    {"symbol": "?vectosignedpitch@@YAMPEBM@Z", "ret": "float", "inputs": [[v] for v in directions()]},
    {"symbol": "?LinearTrack@@YAMMMMM@Z", "ret": "float", "inputs": tracks()},
    {"symbol": "?LinearTrackAngle@@YAMMMMM@Z", "ret": "float", "inputs": tracks()},
    {"symbol": "?DiffTrackAngle@@YAMMMMM@Z", "ret": "float", "inputs": tracks()},
    {"symbol": "?GraphGetValueFromFraction@@YAMHQEAY01$$CBMM@Z", "ret": "float", "inputs": graph()},
    {"symbol": "?AnglesSubtract@@YAXPEBM0PEAM@Z", "ret": "void", "inputs": subtract()},
    {"symbol": "?AngleNormalize360@@YAMM@Z", "ret": "float", "inputs": [args(a) for a in angles()]},
    {"symbol": "?AngleDelta@@YAMMM@Z", "ret": "float", "inputs": [args(a, b) for a in angles() for b in (0, 45)]},
]
