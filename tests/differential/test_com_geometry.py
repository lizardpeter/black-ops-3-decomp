"""Differential cases for bounds, frustum culling and segment intersections."""
import random
import struct
from harness import HEAP


def vec(*values):
    return struct.pack(f"<{len(values)}f", *values)


def box(r):
    mins = [r.uniform(-10, 10) for _ in range(3)]
    return vec(*mins), vec(*(x + r.uniform(0, 20) for x in mins))


def bounds():
    r = random.Random(0x142389C80)
    cases = [[vec(0, 0, -0.0), vec(*d)] for d in ((1, 2, 2), (2, 1, 1), (0, 0, 0), (3, 4, 5))]
    return cases + [list(box(r)) for _ in range(96)]


def add_points():
    r = random.Random(0x142389CE0)
    return [[p, lo, hi] for lo, hi in bounds() for p in (lo, hi, vec(*(r.uniform(-20, 20) for _ in range(3))))]


def hulls():
    r = random.Random(0x142387DE0)
    cube = b"".join(vec(*(sign if i == j else 0 for j in range(3)), 1) for i in range(3) for sign in (1, -1))
    cases = []
    for i in range(3):
        for sign in (1, -1):
            for edge in (1.0, 1.0001, 0.0):
                p = vec(*(edge * sign if i == j else 0 for j in range(3)))
                cases.append([cube, 0, p, p])  # the Store specialization always checks six planes
    for _ in range(96):
        planes = vec(*(r.uniform(-1, 1) for _ in range(24)))
        cases.append([planes, 6, *box(r)])
    return cases


def segments():
    r = random.Random(0x14238B2B0)
    cases = []
    for pair in (((0, 0), (2, 2), (0, 2), (2, 0)), ((0, 0), (2, 0), (2, 0), (2, 2)),
                 ((1, 2), (1, 2), (1, 2), (1, 2)), ((1, 0), (3, 0), (2, 0), (4, 0)),
                 ((0, 0), (1, 0), (0, 0), (0, 0.00099)), ((0, 0), (1, 0), (0, 0), (0, 0.001))):
        a, b, c, d = [vec(*p) for p in pair]
        for x, y in ((a, b), (b, a)):
            for z, w in ((c, d), (d, c)):
                cases.append([x, y, z, w, b"\xcc" * 16])
    for _ in range(180):
        cases.append([vec(r.uniform(-5, 5), r.uniform(-5, 5)) for _ in range(4)] + [b"\xcc" * 16])
    return cases


def spheres():
    r = random.Random(0x14238B530)
    identity = vec(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0)
    cases = [[identity, vec(1, 1, 1), vec(x, 0, 0), ("f", 1)] for x in (0, 1, -2, 2, 2.00001)]
    for _ in range(120):
        matrix = vec(*(r.uniform(-1, 1) for _ in range(12)))
        extents = vec(*(r.uniform(0, 2) for _ in range(3)))
        center = vec(*(r.uniform(-4, 4) for _ in range(3)))
        cases.append([matrix, extents, center, ("f", r.uniform(0, 4))])
    return cases


def plane_table(a, b, c):
    # Pass three pointers at the start of the first harness buffer, with the planes packed after the pointers.
    return struct.pack("<3Q", HEAP + 24, HEAP + 40, HEAP + 56) + a + b + c


def plane_intersections():
    r = random.Random(0x14238A0A0)
    cases = []
    for det in (0, -0.00099, -0.001, 0.001, 1):
        table = plane_table(vec(1, 0, 0, -1), vec(0, 1, 0, 2), vec(0, 0, det, 3))
        cases.append([table, b"\xcc" * 16])
    for _ in range(120):
        table = plane_table(*(vec(*(r.uniform(-250, 250) for _ in range(4))) for _ in range(3)))
        cases.append([table, b"\xcc" * 16])
    return cases


def snap():
    r = random.Random(0x14238A350)
    origin = plane_table(vec(1, 0, 0, 0), vec(0, 1, 0, 0), vec(0, 0, 1, 0))
    cases = [[origin, vec(-x, x, 0), ("f", 1), ("f", 0.25)] for x in (0, 0.125, 0.25, 0.5)]
    for table, _ in plane_intersections():
        point = vec(*(r.uniform(-2, 2) for _ in range(3)))
        cases.append([table, point, ("f", r.choice([0.25, 1, 2])), ("f", r.uniform(0, 1))])
    return cases


def triangles():
    r = random.Random(0x14238A620)
    cases = []
    for height in (0.0, 0.0001, 0.02, 1, 10):
        for x in (0, 1, 2):
            cases.append([b"\xcc" * 20, vec(0, 0, 0), vec(1, 0, 0), vec(x, height, 0), ("f", 0.1)])
    for _ in range(120):
        points = [vec(*(r.uniform(-1, 1) for _ in range(3))) for _ in range(3)]
        cases.append([b"\xcc" * 20, *points, ("f", r.random())])
    return cases


def directions():
    r = random.Random(0x142387D20)
    yield vec(0, -0.0, 0)
    yield vec(1, 0, 0)
    yield vec(0, 1, -0.0)
    yield vec(0, 0, -1)
    yield vec(1, 1, 1)
    for _ in range(96):
        v = [r.uniform(-1, 1) for _ in range(3)]
        length = sum(x*x for x in v)**0.5
        yield vec(*(x / length for x in v))


def rotate():
    r = random.Random(0x1423873E0)
    for axis in directions():
        for angle in (0, r.uniform(-720, 720)):
            yield [b"\xcc" * 16, axis, vec(*(r.uniform(-100, 100) for _ in range(3))), ("f", angle)]


def spotlights():
    r = random.Random(0x142389480)
    inputs = []
    for direction in directions():
        for rotation in (0.0, r.uniform(-6.3, 6.3)):
            inputs.append([direction, ("f", rotation), b"\xcc" * 80])
    return inputs


def byte_directions():
    # Include vectors on symmetry planes to check tie-breaking between equal dot products.
    return [[v] for v in directions()] + [[vec(x, y, z)] for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1)]


CASES = [
    {"symbol": "?DirToByte@@YAEPEBM@Z", "ret": "char", "inputs": byte_directions()},
    {"symbol": "?SpotLightViewMatrix@@YAXPEBMMPEAM@Z", "ret": "void", "inputs": spotlights()},
    {"symbol": "?SpotLightViewMatrixOrientedUp@@YAXPEBMMPEAM@Z", "ret": "void", "inputs": spotlights()},
    {"symbol": "?Vec3Normalize@@YAMPEAM@Z", "ret": "float", "inputs": [[v] for v in directions()]},
    {"symbol": "?PerpendicularVector@@YAXPEBMPEAM@Z", "ret": "void", "inputs": [[v, bytes(16)] for v in directions()]},
    {"symbol": "?Vec3Basis_RightHanded@@YAXPEBMPEAM1@Z", "ret": "void",
     "inputs": [[v, bytes(16), bytes(16)] for v in directions()]},
    {"symbol": "?RotatePointAroundVector@@YAXPEAMPEBM1M@Z", "ret": "void", "inputs": list(rotate())},
    {"symbol": "?RotateAroundDirection@@YAXQEAY02MM@Z", "ret": "void",
     "inputs": [[axis + b"\xcc" * 28, yaw] for _, axis, _, yaw in rotate()]},
    {"symbol": "?IntersectPlanes@@YAHPEBQEBMPEAM@Z", "ret": "int", "inputs": plane_intersections()},
    {"symbol": "?SnapPointToIntersectingPlanes@@YAXPEBQEBMPEAMMM@Z", "ret": "void", "inputs": snap()},
    {"symbol": "?PlaneFromPoints@@YAHPEAMPEBM11M@Z", "ret": "int", "inputs": triangles()},
    {"symbol": "?ExpandBoundsToWidth@@YAXPEAM0@Z", "ret": "void", "inputs": bounds()},
    {"symbol": "?AddPointToBounds@@YAXPEBMPEAM1@Z", "ret": "void", "inputs": add_points()},
    {"symbol": "?ConvexHullIntersectsAABB@@YAHQEAY03$$CBMIPEBM1@Z", "ret": "int", "inputs": hulls()},
    {"symbol": "?IntersectLineSegments2D@@YAHPEBM000PEAM@Z", "ret": "int", "inputs": segments()},
    {"symbol": "?ObbSphereIntersect@@YA_NQEAY02$$CBMPEBM1M@Z", "ret": "char", "inputs": spheres()},
]
