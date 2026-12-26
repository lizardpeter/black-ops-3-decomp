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


def axes():
    r = random.Random(0x1423889F0)
    yield struct.pack("<9f", *(float(i % 4 == 0) for i in range(9)))
    yield struct.pack("<9f", 0, 1, 0, -1, 0, 0, 0, 0, 1)
    yield struct.pack("<9f", 1, 2, 3, 4, 5, 6, 7, 8, 9)  # singular
    yield bytes(36)
    for _ in range(120):
        yield floats(r, 9)  # non-orthogonal axes distinguish inversion from transposition


def inverses():
    r = random.Random(0x142388CA0)
    singular = struct.pack("<16f", *range(16))
    nearly = struct.pack("<16f", 1, 2, 3, 4, 1, 2 + 2**-22, 3, 4, 0, 0, 1, 0, 0, 0, 0, 1)
    cases = [[matrix, OUT] for matrix in (IDENTITY, bytes(64), singular, nearly)]
    cases.append([floats(r), HEAP])  # in-place inverse
    return cases + [[floats(r), OUT] for _ in range(120)]


def transforms():
    r = random.Random(0x142388BA0)
    for axis in axes():
        yield axis + bytes(12)
        yield axis + floats(r, 3)


def points():
    r = random.Random(0x142388F40)
    return [[floats(r, 3), transform, OUT] for transform in transforms()]


def quats():
    r = random.Random(0x142388FD0)
    # Unit quaternions, a quarter turn around Z and non-unit inputs (there is no normalization).
    for i in range(4):
        yield [struct.pack("<4f", *(float(i == j) for j in range(4))), OUT]
    yield [struct.pack("<4f", 0, 0, 0.5**0.5, 0.5**0.5), OUT]
    for _ in range(120):
        yield [floats(r, 4), OUT]


def views():
    r = random.Random(0x1423899C0)
    return [[origin, axis, OUT] for axis in axes() for origin in (bytes(12), floats(r, 3))]


def set_inputs():
    r = random.Random(0x142387EC0)
    return [[OUT, floats(r, 3), axis, ("f", r.choice([0.0, -1.0, r.uniform(-10, 10)]))] for axis in axes()]


def project_inputs():
    r = random.Random(0x142388290)
    ins = [[IDENTITY, floats(r, 3), OUT], [bytes(64), floats(r, 3), OUT]]
    for _ in range(90):
        matrix, point = floats(r), floats(r, 3)
        ins.append([matrix, point, OUT])
        ins.append([matrix, point, HEAP + 0x1000])  # project in place
    return ins


def multiply_inputs(n, inplace=False):
    r = random.Random(0x142387F60 + n)
    return [[floats(r, n), floats(r, n)] + ([] if inplace else [OUT]) for _ in range(96)]


def rotations():
    # Identity and half turns about Z, X, Y exercise each candidate in AxisToQuat.
    inputs = []
    for x, y, z in ((1, 1, 1), (-1, -1, 1), (1, -1, -1), (-1, 1, -1)):
        inputs.append([struct.pack("<9f", x, 0, 0, 0, y, 0, 0, 0, z), OUT])
    return inputs + [[a, OUT] for a in axes()]


def interpolation():
    r = random.Random(0x1423892A0)
    identity = struct.pack("<4f", 0, 0, 0, 1)
    cases = []
    for w in (1, 0.95001, 0.95, 0.5, 0, -0.5, -0.95, -0.95001, -1):
        target = struct.pack("<4f", (1 - w * w)**0.5, 0, 0, w)
        for t in (-0.25, 0, 0.25, 0.5, 1, 1.25):
            cases.append([identity, target, ("f", t), OUT])

    def unit():
        q = [r.uniform(-1, 1) for _ in range(4)]
        norm = sum(x*x for x in q)**0.5
        return struct.pack("<4f", *(x / norm for x in q))

    for _ in range(96):
        cases.append([unit(), unit(), ("f", r.random()), OUT])
    return cases


def rotated_points():
    r = random.Random(0x142389100)
    return [[q, floats(r, 3), dest] for q, _ in quats() for dest in (OUT, HEAP + 0x1000)]


def probabilities():
    r = random.Random(0x142386F40)
    data = [1e-100, 1e-10, 0.1, 0.4999999999, 0.5, 0.5000000001, 0.9, 1 - 1e-12]
    return [[("d", p)] for p in data + [r.random() for _ in range(100)]]


def normals():
    r = random.Random(0x142386E30)
    data = [-36, -8, -1, -0.0, 0, 1, 8, 36]
    return [[("d", x)] for x in data + [r.uniform(-6, 6) for _ in range(100)]]


def temperatures():
    r = random.Random(0x14238AFA0)
    values = [0, 1200, 2700, 4500, 6499, 6500, 6501, 9300, 10000, 20000]
    return [("f", t) for t in values + [r.uniform(1000, 25000) for _ in range(120)]]


CASES = [
    {"symbol": "?colorTempToXYZ@@YAXMPEAM@Z", "ret": "void", "inputs": [[t, OUT] for t in temperatures()]},
    {"symbol": "?colorTempMatrix@@YAXPEAMM@Z", "ret": "void", "inputs": [[OUT, t] for t in temperatures()]},
    {"symbol": "?I_normCDF@@YANN@Z", "ret": "double", "inputs": normals()},
    {"symbol": "?I_invNormCDF@@YANN@Z", "ret": "double", "inputs": probabilities()},
    {"symbol": "?MatrixDeterminant@@YAMQEAY02$$CBM@Z", "ret": "float", "inputs": [[a] for a in axes()]},
    {"symbol": "?MatrixInverseDet@@YAXQEAY02$$CBMMQEAY02M@Z", "ret": "void",
     "inputs": [[a, ("f", det), OUT] for a in axes() for det in (-3.25, 0, 1)]},
    {"symbol": "?AxisToQuat@@YAXQEAY02$$CBMPEAM@Z", "ret": "void", "inputs": rotations()},
    {"symbol": "?QuatTransform@@YAXPEBM0PEAM@Z", "ret": "void", "inputs": rotated_points()},
    {"symbol": "?QuatLerp@@YAXPEBM0MPEAM@Z", "ret": "void", "inputs": interpolation()},
    {"symbol": "?QuatSlerp@@YAXPEBM0MPEAM@Z", "ret": "void", "inputs": interpolation()},
    {"symbol": "?MatrixIdentity33@@YAXQEAY02M@Z", "ret": "void", "inputs": [[bytes([i]) * 48] for i in range(32)]},
    {"symbol": "?MatrixSet44@@YAXPEAMPEBMQEAY02$$CBMM@Z", "ret": "void", "inputs": set_inputs()},
    {"symbol": "?MatrixMultiply@@YAXQEAY02$$CBM0QEAY02M@Z", "ret": "void", "inputs": multiply_inputs(9)},
    {"symbol": "?MatrixMultiply34@@YAXQEAY03$$CBM0QEAY03M@Z", "ret": "void", "inputs": multiply_inputs(12)},
    {"symbol": "?MatrixVecMultiplyProject@@YAXPEBM0PEAM@Z", "ret": "void", "inputs": project_inputs()},
    {"symbol": "?MatrixMultiplyEquals@@YAXQEAY02$$CBMQEAY02M@Z", "ret": "void", "inputs": multiply_inputs(9, inplace=True)},
    {"symbol": "?MatrixMultiply43@@YAXQEAY02$$CBM0QEAY02M@Z", "ret": "void", "inputs": multiply_inputs(12)},
    {"symbol": "?AxisCopy@@YAXQEAY02$$CBMQEAY02M@Z", "ret": "void", "inputs": [[a, OUT] for a in axes()]},
    {"symbol": "?MatrixMultiply44@@YAXPEBM0PEAM@Z", "ret": "void", "inputs": products()},
    {"symbol": "?MatrixTranspose@@YAXQEAY02$$CBMQEAY02M@Z", "ret": "void", "inputs": [[a, OUT] for a in axes()]},
    {"symbol": "?MatrixInverse@@YAXQEAY02$$CBMQEAY02M@Z", "ret": "void", "inputs": [[a, OUT] for a in axes()]},
    {"symbol": "?MatrixInverseOrthogonal43@@YAXQEAY02$$CBMQEAY02M@Z", "ret": "void",
     "inputs": [[m, OUT] for m in transforms()]},
    {"symbol": "?MatrixInverse44@@YAXPEBMPEAM@Z", "ret": "void", "inputs": inverses()},
    {"symbol": "?MatrixTransformVector43@@YAXPEBMQEAY02$$CBMPEAM@Z", "ret": "void", "inputs": points()},
    {"symbol": "?UnitQuatToAxis@@YAXPEBMQEAY02M@Z", "ret": "void", "inputs": list(quats())},
    {"symbol": "?MatrixForViewer@@YAXPEBMPEAY02$$CBMPEAM@Z", "ret": "void", "inputs": views()},
]
