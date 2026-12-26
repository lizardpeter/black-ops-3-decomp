"""Differential cases for bounds, frustum culling and segment intersections."""
import random
import struct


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


CASES = [
    {"symbol": "?ExpandBoundsToWidth@@YAXPEAM0@Z", "ret": "void", "inputs": bounds()},
    {"symbol": "?AddPointToBounds@@YAXPEBMPEAM1@Z", "ret": "void", "inputs": add_points()},
    {"symbol": "?ConvexHullIntersectsAABB@@YAHQEAY03$$CBMIPEBM1@Z", "ret": "int", "inputs": hulls()},
    {"symbol": "?IntersectLineSegments2D@@YAHPEBM000PEAM@Z", "ret": "int", "inputs": segments()},
    {"symbol": "?ObbSphereIntersect@@YA_NQEAY02$$CBMPEBM1M@Z", "ret": "char", "inputs": spheres()},
]
