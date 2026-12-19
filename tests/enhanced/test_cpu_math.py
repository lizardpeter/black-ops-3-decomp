"""Compare the Store math routines and enhanced DLL on identical inputs.

Short poses stay on the x64 baseline in Unicorn. tests/cpu/run.py independently
checks the AVX2 path against that baseline, including masks and overlapping poses.
"""
import random
import struct


def compare(env, name, args, ret):
    assert name in env.dll.exports, name
    reference = env.call(name, args, ret, original=True)
    actual = env.call(name, args, ret)
    assert not str(reference[0]).startswith("fault:"), (name, reference[0])
    assert actual == reference, (name, actual[0], reference[0])


def test_cpu_pose(env):
    rng = random.Random(61)
    for masked in (False, True):
        name = "sub_142406ED0" if masked else "sub_142407170"
        for i in range(32):
            n = i % 8
            ctx = bytes(0x18030) + struct.pack("<I", rng.getrandbits(32) if i & 8 else 0)
            src = [rng.uniform(-1, 1) for _ in range(8*7)]
            dst = [rng.uniform(-1, 1) for _ in range(8*7)]
            if i & 2:
                src[0:4] = [0.0]*4
            if i & 4:
                src[15] = -0.0
            args = [n, ctx if masked else 0, ("f", rng.uniform(-1, 1)),
                    struct.pack("<56f", *src), struct.pack("<56f", *dst)]
            compare(env, name, args, "void")


def test_cpu_visibility(env):
    rng = random.Random(62)
    lo, hi = struct.pack("<3f", -1, -2, -3), struct.pack("<3f", 4, 5, 6)
    for i in range(65):
        n = i % 17
        planes = bytearray()
        for j in range(17):
            coeff = [rng.uniform(-1, 1) for _ in range(3)] + [rng.uniform(-9, 9)]
            if i % 3 == 0:
                coeff = [1, 0, 0, -4 if j == n-1 else 0]
            planes.extend(struct.pack("<4fI", *coeff, 23))
        compare(env, "sub_141D81490", [lo, hi, bytes(planes), n], "int")
