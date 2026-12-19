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


def test_cpu_wide_poses(env):
    """Use the Store implementation as oracle for the native SIMD path, beyond Unicorn's ISA."""
    import ctypes as ct
    import os
    import platform
    import subprocess
    import tempfile
    from pathlib import Path

    if platform.system() != "Linux" or platform.machine() != "x86_64":
        return
    rng = random.Random(610)
    cpu = Path(__file__).resolve().parents[2] / "enhanced" / "cpu"
    with tempfile.TemporaryDirectory() as tmp:
        cc = [os.environ.get("CXX", "clang++"), "-std=c++17", "-O3", "-ffp-contract=off", "-fPIC"]
        objects = []
        for unit in ("pose", "pose_avx2"):
            obj = str(Path(tmp) / (unit + ".o"))
            flags = ["-mavx2"] if unit.endswith("_avx2") else []
            subprocess.run(cc + flags + ["-c", str(cpu / (unit + ".cpp")), "-o", obj], check=True)
            objects.append(obj)
        library = str(Path(tmp) / "pose.so")
        subprocess.run(cc + ["-shared"] + objects + ["-o", library], check=True)
        native = ct.CDLL(library)
        for masked in (False, True):
            name = "sub_142406ED0" if masked else "sub_142407170"
            blend = getattr(native, name)
            blend.argtypes = [ct.c_int, ct.c_void_p, ct.c_float, ct.c_void_p, ct.c_void_p]
            blend.restype = None
            for n in (8, 9, 31, 32, 33, 63, 128, 131):
                for mask in ((0, 0x01802040, 0x55555555, 0xffffffff) if masked else (0,)):
                    ctx = bytes(0x18030) + struct.pack("<I", mask)*5
                    src = [rng.uniform(-2, 2) for _ in range(n*8)]
                    for i in range(0, n, 7):
                        src[8*i:8*i+4] = [0.0]*4
                    for i in range(1, n, 5):
                        src[8*i+7] = -0.0
                    src = struct.pack(f"<{8*n}f", *src)
                    dst = struct.pack(f"<{8*n}f", *(rng.uniform(-2, 2) for _ in range(8*n)))
                    weight = rng.uniform(-1, 1)
                    args = [n, ctx if masked else 0, ("f", weight), src, dst]
                    value, buffers, _, _ = env.call(name, args, "void", original=True)
                    assert value is None, (name, n, mask, value)
                    output = ct.create_string_buffer(dst, len(dst))
                    blend(n, ctx if masked else None, weight, src, output)
                    assert output.raw == buffers[-1], (name, n, mask)
                    # Additive layers write back to both arrays, even when only the
                    # base contributes to the final animation.
                    add_name = "sub_1424073B0" if masked else "sub_1424076D0"
                    add = getattr(native, add_name)
                    args = [dst, src, ("f", weight), n]
                    types = [ct.c_void_p, ct.c_void_p, ct.c_float, ct.c_int]
                    base = ct.create_string_buffer(dst, len(dst))
                    delta = ct.create_string_buffer(src, len(src))
                    params = [base, delta, weight, n]
                    if masked:
                        args.append(ctx)
                        types.append(ct.c_void_p)
                        params.append(ctx)
                    add.argtypes = types
                    add.restype = None
                    value, buffers, _, _ = env.call(add_name, args, "void", original=True)
                    assert value is None, (add_name, n, mask, value)
                    add(*params)
                    assert base.raw == buffers[0], (add_name, n, mask, "base")
                    assert delta.raw == buffers[1], (add_name, n, mask, "delta")


def test_cpu_additive(env):
    rng = random.Random(63)
    for masked in (False, True):
        name = "sub_1424073B0" if masked else "sub_1424076D0"
        for i in range(32):
            n = i % 8
            src = [rng.uniform(-2, 2) for _ in range(56)]
            dst = [rng.uniform(-2, 2) for _ in range(56)]
            if i & 2:
                src[:4] = [-0.0, 0.0, 0.0, 0.0]
            w = (0.0, 1.0, -.75, rng.uniform(-1, 1))[i//8]
            args = [struct.pack("<56f", *dst), struct.pack("<56f", *src), ("f", w), n]
            if masked:
                args.append(bytes(0x18030) + struct.pack("<I", rng.getrandbits(32) if i & 8 else 0))
            compare(env, name, args, "void")


def test_cpu_fx_segment(env):
    rng = random.Random(64)
    for i in range(128):
        n = i % 17
        start, end = (struct.pack("<3f", *(rng.uniform(-2, 2) for _ in range(3))) for _ in range(2))
        radius = rng.uniform(0, 1)
        planes = bytes(16) + struct.pack("<68f", *(rng.uniform(-1, 1) for _ in range(68)))
        if i % 3 == 0 and n:
            planes = bytes(16) + struct.pack("<4f", 1, 0, 0, -2)*(n-1) + struct.pack("<4f", 1, 0, 0, 1)
            radius = .5
            start = struct.pack("<3f", .5, 0, 0)
            end = struct.pack("<3f", .5 if i%2 else .75, 0, 0)
        compare(env, "sub_141574CB0", [planes, n, start, end, ("f", radius)], "char")


def test_cpu_forces(env):
    """Compare all body bytes, including the fourth float next to each XYZ field."""
    rng = random.Random(65)
    name = "sub_1424AC650"
    assert name in env.dll.exports
    for count in (-1, 0, 1, 2, 3, 4, 5, 7, 8, 13, 32, 65, 128):
        for mode in ("same", "alternating", "runs", "missing", "mixed"):
            bodies = [struct.pack("<60f", *(rng.uniform(-10, 10) for _ in range(60))) for _ in range(8)]
            entries = []
            for i in range(count):
                index = {"same": 1, "alternating": i%2, "runs": (i//5)%8,
                         "missing": -1, "mixed": rng.randrange(-1, 8)}[mode]
                entries.append((index, struct.pack("<6f", *(rng.uniform(-10, 10) for _ in range(6)))))

            def run(original):
                pointers = []

                def setup(writer):
                    pointers.extend(writer.alloc(body) for body in bodies)
                    writer.u32(0x149380304, count)
                    for i, (index, payload) in enumerate(entries):
                        handle = writer.alloc(struct.pack("<QQ", 0, pointers[index] if index >= 0 else 0))
                        writer.write(0x1493C0630 + 32*i, struct.pack("<Q", handle) + payload)

                result = env.call(name, [], "void", setup=setup, original=original)
                assert result[0] is None, (mode, count, result[0])
                return result, [bytes(env.machine.mu.mem_read(p, 240)) for p in pointers]

            assert run(True) == run(False), (count, mode)
