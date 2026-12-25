#!/usr/bin/env python3
"""What the enhanced build's shader converter (enhanced/gfx_vk/dxbc_convert.cpp) does where Direct3D defines a result and
Vulkan leaves it open, and with every kind of flow: small compute shaders put together here, converted, checked with
spirv-val, and run on this machine's Vulkan driver under the validation layer. No game files needed.

    python3 tests/vulkan/test_convert.py [-k name] [--record]

Last, what comes out for these shaders (and for the game's, where .work/shaders has them) is compared with
tests/vulkan/converter_version.tsv: players' disks hold shaders converted earlier (enhanced/gfx_vk/disk_cache.h), so when the
output changes, DXBC_CONVERTER_VERSION in dxbc_convert.h must be raised, and then `--record` notes the new output.

tests/vulkan/compare.py checks the converter on the game's own shaders. Inputs come from the constant buffer so that no
compiler works the answer out in advance.
"""
import hashlib
import math
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
OUT = ROOT / "build" / "vulkan-tests"
sys.path.insert(0, str(ROOT / "tools" / "shaders"))
import dxbc  # noqa: E402

FILE = {name: n for n, name in enumerate(dxbc.OPERANDS)}
OP = {name: n for n, name in enumerate(dxbc.OPS)}
# also check that work which reads what other work wrote waits for it
SYNC = {**os.environ, "VK_LAYER_VALIDATE_SYNC": "1"}
NAN, INF = float("nan"), float("inf")
ONES = 0xFFFFFFFF


def bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0] if isinstance(value, float) else value & ONES


# ---- a small assembler ----------------------------------------------------------------------------------------------
def reg(file, *indexes, mask=None, swizzle=None, neg=False, absolute=False):
    """An operand: `mask` ("xy") when it is written, `swizzle` ("xxyy", or one letter) when it is read. An index is a
    number or (offset, operand)."""
    letters = "xyzw"
    if mask is not None:
        token = 2 | sum(1 << letters.index(c) for c in mask) << 4
    elif swizzle is None:
        token = 2 | 1 << 2 | 0xE4 << 4
    elif len(swizzle) == 1:
        token = 2 | 2 << 2 | letters.index(swizzle) << 4
    else:
        token = 2 | 1 << 2 | sum(letters.index(c) << 2 * i for i, c in enumerate(swizzle)) << 4
    if file == "null":
        token = 0
    token |= FILE[file] << 12 | len(indexes) << 20
    words = []
    for d, index in enumerate(indexes):
        if isinstance(index, tuple):
            token |= 3 << 22 + 3 * d
            words += [index[0], *index[1]]
        else:
            words.append(index)
    if neg or absolute:
        words.insert(0, 1 | (neg | absolute << 1) << 6)
        token |= 1 << 31
    return [token, *words]


def imm(*values):
    return [0x4001 if len(values) == 1 else 0x4E02 | 0xE4 << 4 & 0, *map(bits, values)] if len(values) == 1 else \
        [0x4002, *map(bits, values)]


def ins(name, *operands, flags=0):
    words = [w for o in operands for w in o]
    return [OP[name] | flags | (len(words) + 1) << 24, *words]


def moved(name, u, v, *operands):
    """A sample or load that moves by whole texels."""
    words = ins(name, *operands)
    return [words[0] + (1 << 24) | 1 << 31, 1 | (u & 15) << 9 | (v & 15) << 13, *words[1:]]


def r(index, **k):
    return reg("temp", index, **k)


def cb(index, **k):
    return reg("constant_buffer", 0, index, **k)


SATURATE, NONZERO = 1 << 13, 1 << 18
NULL = reg("null")


def shader(body, temps=8, extra=(), table=()):
    """A compute shader of one thread with b0 (read at any index), t0-t3, u0 (words) and u1 (structured, counted)."""
    words = [0x50050, 0]
    if table:
        flat = [bits(v) for row in table for v in row]
        words += [53 | 3 << 11, len(flat) + 2, *flat]
    t = reg("resource", 0, mask="xyzw")
    words += [OP["dcl_constantbuffer"] | 1 << 11 | 4 << 24, *reg("constant_buffer", 0, 64)]
    words += [OP["dcl_resource_structured"] | 4 << 24, *t, 16]
    words += [OP["dcl_resource"] | 1 << 11 | 4 << 24, *reg("resource", 1, mask="xyzw"), 0x4444]
    words += [OP["dcl_resource"] | 8 << 11 | 4 << 24, *reg("resource", 2, mask="xyzw"), 0x5555]
    words += [OP["dcl_resource_raw"] | 3 << 24, *reg("resource", 3, mask="xyzw")]
    words += [OP["dcl_uav_raw"] | 3 << 24, *reg("uav", 0, mask="xyzw")]
    words += [OP["dcl_uav_structured"] | 1 << 23 | 4 << 24, *reg("uav", 1, mask="xyzw"), 4]
    words += [w for e in extra for w in e]
    words += [OP["dcl_temps"] | 2 << 24, temps, OP["dcl_thread_group"] | 4 << 24, 1, 1, 1]
    words += [w for i in body for w in i] + [OP["ret"] | 1 << 24]
    words[1] = len(words)
    return dxbc.container([("ISGN", struct.pack("<II", 0, 8)), ("OSGN", struct.pack("<II", 0, 8)),
                           ("SHEX", struct.pack(f"<{len(words)}I", *words))])


def store(at, operand, count=1):
    """Writes a register's first components to word `at` of the output."""
    return ins("store_raw", reg("uav", 0, mask="xyzw"[:count]), imm(at * 4), operand)


def run(name, body, constants=(), **k):
    OUT.mkdir(parents=True, exist_ok=True)
    path, data, result = OUT / f"{name}.dxbc", OUT / f"{name}.constants", OUT / f"{name}.result"
    path.write_bytes(shader(body, **k))
    rows = [bits(v) for v in constants] or [0]
    rows += [0] * (-len(rows) % 4)
    data.write_bytes(struct.pack(f"<{len(rows)}I", *rows))
    result.unlink(missing_ok=True)
    listing = OUT / f"{name}.txt"
    listing.write_text(name + "\n")
    subprocess.run([OUT / "convert_shaders", OUT, OUT, listing], check=True, capture_output=True)
    valid = subprocess.run(["spirv-val", "--target-env", "vulkan1.3", OUT / f"{name}.spv"], capture_output=True, text=True)
    if valid.returncode:
        raise AssertionError(f"spirv-val: {valid.stderr.strip()}")
    ran = subprocess.run([OUT / "run_converted", path, data, result], capture_output=True, text=True, timeout=120, env=SYNC)
    text = ran.stdout + ran.stderr
    if ran.returncode or "VUID" in text or "SYNC-HAZARD" in text or "Validation" in text:
        raise AssertionError(text.strip())
    return struct.unpack("<321I", result.read_bytes())


def expect(got, wanted, what):
    want = bits(wanted)
    if isinstance(wanted, float) and math.isnan(wanted):
        ok = got & 0x7F800000 == 0x7F800000 and got & 0x7FFFFF
    else:
        ok = got == want
    if not ok:
        raise AssertionError(f"{what}: got {got:08x}, expected {want:08x} ({wanted})")


# ---- the tests --------------------------------------------------------------------------------------------------------
# instruction, its sources, what each destination gets, flags
RESULTS = [
    ("ishl", (1, 33), (2,)), ("ushr", (0x80000000, 35), (0x10000000,)), ("ishr", (0x80000000, 63), (ONES,)),
    ("ftoi", (NAN,), (0,)), ("ftoi", (3e9,), (0x7FFFFFFF,)), ("ftoi", (-3e9,), (0x80000000,)), ("ftoi", (-1.5,), (-1,)),
    ("ftoi", (INF,), (0x7FFFFFFF,)), ("ftoi", (-2147483648.0,), (0x80000000,)),
    ("ftou", (NAN,), (0,)), ("ftou", (-1.0,), (0,)), ("ftou", (5e9,), (ONES,)), ("ftou", (3e9,), (3000000000,)),
    ("udiv", (7, 0), (ONES, ONES)), ("udiv", (17, 5), (3, 2)), ("udiv", (ONES, 2), (0x7FFFFFFF, 1)),
    ("ubfe", (8, 28, 0xF0000000), (0xF,)), ("ubfe", (0, 4, ONES), (0,)), ("ubfe", (8, 4, 0x12345678), (0x67,)),
    ("ubfe", (40, 36, 0x12345678), (0x67,)), ("ibfe", (8, 28, 0x80000000), (0xFFFFFFF8,)), ("ibfe", (4, 0, 0xF), (ONES,)),
    ("bfi", (8, 28, 0x1F, 0), (0xF0000000,)), ("bfi", (0, 3, ONES, 0x55), (0x55,)), ("bfi", (4, 8, 0xA, ONES), (0xFFFFFAFF,)),
    ("min", (NAN, 1.0), (1.0,)), ("max", (1.0, NAN), (1.0,)), ("min", (2.0, -INF), (-INF,)),
    ("add", (NAN, 1.0), (0.0,), SATURATE), ("add", (1.5, 1.0), (1.0,), SATURATE), ("mul", (-2.0, 1.0), (0.0,), SATURATE),
    ("add", (NAN, 1.0), (NAN,)), ("div", (1.0, 0.0), (INF,)), ("div", (-1.0, 0.0), (-INF,)), ("rcp", (-0.0,), (-INF,)),
    ("ne", (NAN, NAN), (ONES,)), ("eq", (NAN, NAN), (0,)), ("lt", (NAN, 1.0), (0,)), ("ge", (1.0, NAN), (0,)),
    ("ge", (1.0, 1.0), (ONES,)), ("lt", (-1.0, 0.0), (ONES,)), ("eq", (0.0, -0.0), (ONES,)),
    ("ilt", (ONES, 0), (ONES,)), ("ult", (ONES, 0), (0,)), ("ige", (0x80000000, 0), (0,)), ("uge", (0x80000000, 0), (ONES,)),
    ("ieq", (5, 5), (ONES,)), ("ine", (5, 5), (0,)), ("imin", (ONES, 1), (ONES,)), ("umin", (ONES, 1), (1,)),
    ("imax", (ONES, 1), (1,)), ("umax", (ONES, 1), (ONES,)), ("not", (0xFF,), (0xFFFFFF00,)), ("ineg", (5,), (-5,)),
    ("xor", (0xFF, 0x0F), (0xF0,)), ("imad", (3, 4, 5), (17,)), ("mad", (3.0, 4.0, 5.0), (17.0,)),
    ("imul", (0x40000000, 8), (2, 0)), ("imul", (ONES, 1), (ONES, ONES)), ("umul", (ONES, 2), (1, 0xFFFFFFFE)),
    ("firstbit_lo", (0,), (ONES,)), ("firstbit_lo", (8,), (3,)), ("countbits", (0xF0F,), (8,)), ("bfrev", (1,), (0x80000000,)),
    ("round_ne", (2.5,), (2.0,)), ("round_ne", (3.5,), (4.0,)), ("round_ni", (-1.5,), (-2.0,)), ("round_pi", (-1.5,), (-1.0,)),
    ("round_z", (-1.5,), (-1.0,)), ("frc", (-0.25,), (0.75,)), ("sqrt", (9.0,), (3.0,)), ("rsq", (0.25,), (2.0,)),
    ("exp", (3.0,), (8.0,)), ("log", (8.0,), (3.0,)), ("itof", (-3,), (-3.0,)), ("utof", (0x80000000,), (2147483648.0,)),
    ("f16tof32", (0x12343C00,), (1.0,)), ("f32tof16", (-2.0,), (0xC000,)), ("movc", (0, 1, 2), (2,)),
    ("movc", (0x80000000, 1, 2), (1,)), ("mov", (0x7FA00001,), (0x7FA00001,)), ("sincos", (0.0,), (0.0, 1.0)),
]


def test_results():
    """Each instruction on one component, in a different one each time."""
    body, constants, wanted = [], [], []
    for n, (name, sources, results, *flags) in enumerate(RESULTS):
        c = "xyzw"[n % 4]
        dest = [r(i, mask=c) for i in range(len(results))]
        read = []
        for s in sources:
            read.append(cb(len(constants) // 4, swizzle="xyzw"[len(constants) % 4] * 4))
            constants.append(s)
        body.append(ins(name, *dest, *read, flags=sum(flags)))
        for i, w in enumerate(results):
            body.append(store(len(wanted), r(i, swizzle=c)))
            wanted.append((w, f"{name} {sources} [{i}]"))
    got = run("results", body, constants)
    for n, (w, what) in enumerate(wanted):
        expect(got[n], w, what)


def test_vectors():
    """Write masks, swizzles, modifiers, scalar results, destinations that are also sources."""
    constants = [1.0, 2.0, 3.0, 4.0, -5.0, 6.0, -7.0, 8.0]
    a, b = lambda **k: cb(0, **k), lambda **k: cb(1, **k)
    body = [
        ins("mov", r(0, mask="xyzw"), a()), ins("mov", r(0, mask="yw"), b(swizzle="zzxx")), store(0, r(0), 4),
        ins("add", r(1, mask="xyz"), a(swizzle="wzyx"), b(absolute=True)), ins("mov", r(1, mask="w"), imm(9.0)), store(4, r(1), 4),
        ins("mul", r(2, mask="xyzw"), a(neg=True), b(neg=True, absolute=True)), store(8, r(2), 4),
        ins("dp3", r(3, mask="xz"), a(), b()), ins("dp4", r(3, mask="y"), a(), b()), ins("dp2", r(3, mask="w"), a(), b()),
        store(12, r(3), 4),
        ins("mov", r(4, mask="xyzw"), a()), ins("add", r(4, mask="xy"), r(4, swizzle="yxxx"), r(4, swizzle="xyxx")),
        store(16, r(4), 4),
        # a swap: both destinations are sources
        ins("mov", r(5, mask="xyzw"), a()), ins("mov", r(6, mask="xyzw"), b()),
        ins("swapc", r(5, mask="xy"), r(6, mask="xy"), imm(1, 0, 0, 0), r(5), r(6)), store(20, r(5), 4), store(24, r(6), 4),
        ins("sincos", NULL, r(7, mask="x"), imm(0.0)), ins("udiv", r(7, mask="y"), NULL, imm(9), imm(2)),
        ins("sincos", r(7, mask="z"), NULL, imm(0.0)), ins("udiv", NULL, r(7, mask="w"), imm(9), imm(5)), store(28, r(7), 4),
        ins("iadd", r(0, mask="x"), imm(3), cb(2, swizzle="x", neg=True)), store(32, r(0)),
    ]
    got = run("vectors", body, constants + [5])
    wanted = [1.0, -7.0, 3.0, -5.0, 9.0, 9.0, 9.0, 9.0, 5.0, 12.0, 21.0, 32.0, -14.0, 18.0, -14.0, 7.0, 3.0, 3.0, 3.0, 4.0,
              -5.0, 2.0, 3.0, 4.0, 1.0, 6.0, -7.0, 8.0, 1.0, 4, 0.0, 4, -2]
    for n, w in enumerate(wanted):
        expect(got[n], w, f"word {n}")


def test_indexing():
    """Constants, constant tables, temporaries and buffers indexed by a register, inside and outside."""
    at = lambda c: r(0, swizzle=c)  # noqa: E731
    table = [(10, 11, 12, 13), (20, 21, 22, 23), (30, 31, 32, 33)]
    indexable = [[OP["dcl_indexabletemp"] | 4 << 24, 0, 4, 4]]
    body = [
        ins("mov", r(0, mask="xyzw"), cb(0)),  # 1, 2, 300, 5000
        ins("mov", r(1, mask="x"), cb((1, at("x")), swizzle="y")), store(0, r(1)),
        ins("mov", r(1, mask="x"), cb((0, at("z")), swizzle="y")), store(1, r(1)),
        *(i for n, c in enumerate("xyzw") for i in (
            ins("mov", r(1, mask="x"), reg("immediate_constant_buffer", (0, at(c)), swizzle="w")), store(2 + n, r(1)))),
        *(ins("mov", reg("indexable_temp", 0, i, mask="xyzw"), imm(i + 40)) for i in range(4)),
        ins("mov", reg("indexable_temp", 0, (1, at("y")), mask="y"), imm(77)),
        *(store(6 + i, reg("indexable_temp", 0, i), 2) if False else ins("mov", r(1, mask="xy"), reg("indexable_temp", 0, i))
          if False else i_ for i in range(4) for i_ in (ins("mov", r(1, mask="xy"), reg("indexable_temp", 0, i)),
                                                      store(6 + i * 2, r(1), 2))),
        # t0: 4 structures of 4 words; t1 the same as texels; t2 and t3 aren't bound
        ins("ld_structured", r(1, mask="xyzw"), at("y"), imm(4), reg("resource", 0, swizzle="xyyx")), store(16, r(1), 4),
        ins("ld_structured", r(1, mask="x"), at("z"), imm(0), reg("resource", 0)), store(20, r(1)),
        ins("ld", r(1, mask="xyzw"), at("x"), reg("resource", 1, swizzle="wzyx")), store(24, r(1), 4),
        ins("ld", r(1, mask="xyzw"), at("w"), reg("resource", 1)), store(28, r(1), 4),
        ins("ld", r(1, mask="xyzw"), imm(0, 0, 0, 0), reg("resource", 2)), store(32, r(1), 4),
        ins("ld_raw", r(1, mask="x"), imm(0), reg("resource", 3)), store(36, r(1)),
    ]
    rows = [1, 2, 300, 5000, 0, 0, 0, 0, 0, 1234, 0, 0]
    got = run("indexing", body, rows, table=table, extra=indexable)
    word = lambda i: i * 3 + 1  # noqa: E731
    wanted = [1234, 0, 23, 33, 0, 0, 40, 40, 41, 41, 42, 42, 43, 77, None, None, word(9), word(10), word(10), word(9), 0, None,
              None, None, word(7), word(6), word(5), word(4), 0, 0, 0, 0, 0, 0, 0, None, 0]
    for n, w in enumerate(wanted):
        if w is not None and n != 31 and n != 35:  # an absent alpha may read as 1
            expect(got[n], w, f"word {n}")


def test_flow():
    """Loops, switches and early returns, nested in each other."""
    x, y, z = (r(0, swizzle=c) for c in "xyz")
    X, Y, Z = (r(0, mask=c) for c in "xyz")  # noqa: N806
    body = [
        ins("mov", r(0, mask="xyz"), imm(0)),
        # for x in 0..9: odd ones are skipped, 6 leaves
        ins("loop"), ins("uge", r(1, mask="x"), x, imm(10)), ins("breakc", r(1, swizzle="x"), flags=NONZERO),
        ins("mov", r(1, mask="y"), x), ins("iadd", X, x, imm(1)), ins("and", r(1, mask="z"), r(1, swizzle="y"), imm(1)),
        ins("continuec", r(1, swizzle="z"), flags=NONZERO), ins("ieq", r(1, mask="z"), r(1, swizzle="y"), imm(6)),
        ins("if", r(1, swizzle="z"), flags=NONZERO), ins("break"), ins("endif"), ins("iadd", Y, y, r(1, swizzle="y")),
        ins("endloop"), store(0, r(0), 2),
        # each value of a switch, in a loop: cases that share a body, a default in the middle, a switch in a case
        ins("mov", X, imm(0)),
        ins("loop"), ins("uge", r(1, mask="x"), x, imm(8)), ins("breakc", r(1, swizzle="x"), flags=NONZERO),
        ins("switch", x),
        ins("case", imm(1)), ins("case", imm(2)), ins("mov", Z, imm(12)), ins("break"),
        ins("case", imm(3)), ins("default"), ins("mov", Z, imm(3)),
        ins("ieq", r(1, mask="x"), x, imm(5)), ins("breakc", r(1, swizzle="x"), flags=NONZERO), ins("mov", Z, imm(99)), ins("break"),
        ins("case", imm(4)), ins("switch", cb(0, swizzle="x")), ins("case", imm(0)), ins("mov", Z, imm(40)), ins("break"),
        ins("default"), ins("mov", Z, imm(41)), ins("break"), ins("endswitch"), ins("iadd", Z, z, imm(100)), ins("break"),
        ins("case", imm(6)), ins("iadd", X, x, imm(1)), ins("continue"),
        ins("endswitch"),
        ins("ishl", r(1, mask="x"), x, imm(2)), ins("iadd", r(1, mask="x"), r(1, swizzle="x"), imm(16)),
        ins("store_raw", reg("uav", 0, mask="x"), r(1, swizzle="x"), z),
        ins("iadd", X, x, imm(1)), ins("endloop"),
        # an if without an else inside an else; a return from inside them
        ins("if", cb(0, swizzle="y"), flags=0), ins("mov", X, imm(1)), ins("else"), ins("mov", X, imm(2)),
        ins("if", cb(0, swizzle="z"), flags=NONZERO), ins("iadd", X, x, imm(10)), ins("endif"), ins("endif"), store(20, x),
        ins("retc", cb(0, swizzle="w"), flags=0), ins("if", imm(1), flags=NONZERO), store(21, imm(7)), ins("ret"), ins("endif"),
        store(22, imm(8)),
    ]
    got = run("flow", body, [1, 1, 1, 1])
    for n, w in enumerate([7, 6, None, None, 99, 12, 12, 99, 141, 3, None, 99]):
        if w is not None:
            expect(got[n], w, f"word {n}")
    expect(got[10], 0xEEEEEEEE, "the case that goes on with the loop")
    expect(got[20], 12, "nested ifs")
    expect(got[21], 7, "before the return")
    expect(got[22], 0xEEEEEEEE, "after the return")


def test_atomics():
    """Read-write buffers: masks, what atomics return, counters, group-shared memory."""
    shared = [[OP["dcl_tgsm_structured"] | 5 << 24, *reg("tgsm", 0, mask="xyzw"), 8, 4]]
    second = lambda mask="x": reg("uav", 1, mask=mask)  # noqa: E731
    group = lambda mask="xy": reg("tgsm", 0, mask=mask)  # noqa: E731
    body = [
        ins("imm_atomic_iadd", r(0, mask="x"), second(), imm(3, 0, 0, 0), imm(5)), store(0, r(0)),
        ins("atomic_umax", second(), imm(4, 0, 0, 0), imm(500)), ins("atomic_imin", second(), imm(5, 0, 0, 0), imm(-1)),
        ins("imm_atomic_cmp_exch", r(0, mask="x"), second(), imm(6, 0, 0, 0), imm(100), imm(7)), store(1, r(0)),
        ins("imm_atomic_cmp_exch", r(0, mask="x"), second(), imm(7, 0, 0, 0), imm(99), imm(7)), store(2, r(0)),
        ins("imm_atomic_alloc", r(0, mask="x"), second()), store(3, r(0)),
        ins("imm_atomic_alloc", r(0, mask="x"), second()), store(4, r(0)),
        ins("imm_atomic_consume", r(0, mask="x"), second()), store(5, r(0)),
        ins("store_structured", group(), imm(2), imm(0), imm(8, 9, 0, 0)), ins("sync", flags=3 << 11),
        ins("atomic_or", group("x"), imm(2, 4, 0, 0), imm(0x18)),
        ins("ld_structured", r(0, mask="xy"), imm(2), imm(0), reg("tgsm", 0, swizzle="yxxx")), store(6, r(0), 2),
        # past the end of the group's memory: it stays inside, at the last word
        ins("store_structured", group("x"), imm(0x3FFFFFF0), imm(0), imm(55)), ins("store_structured", group("x"), imm(0), imm(0), imm(3)),
        ins("sync", flags=3 << 11), ins("ld_structured", r(0, mask="x"), imm(0x100000), imm(4), reg("tgsm", 0, swizzle="xxxx")), store(20, r(0)),
        ins("ld_structured", r(0, mask="x"), imm(3), imm(4), reg("tgsm", 0, swizzle="xxxx")), store(21, r(0)),
        ins("ld_structured", r(0, mask="x"), imm(0), imm(0), reg("tgsm", 0, swizzle="xxxx")), store(22, r(0)),
        ins("store_raw", reg("uav", 0, mask="yw"), imm(40), imm(1, 2, 3, 4)),
        # nothing is bound to u2 and t3: what is written to one goes nowhere, so the other still reads 0
        ins("store_raw", reg("uav", 2, mask="x"), imm(0), imm(77)), ins("mov", r(0, mask="x"), imm(0)),
        ins("sync", flags=8 << 11),
        ins("ld_raw", r(0, mask="y"), imm(0), reg("resource", 3, swizzle="xxxx")),
        ins("bufinfo", r(0, mask="z"), reg("uav", 2, swizzle="xxxx")), ins("mov", r(0, mask="w"), imm(1)), store(16, r(0), 4),
    ]
    empty = [[OP["dcl_uav_raw"] | 3 << 24, *reg("uav", 2, mask="xyzw")]]
    got = run("atomics", body, extra=shared + empty)
    for n, w in enumerate([0, 0, 0, 1]):
        expect(got[16 + n], w, f"empty slot {n}")
    for n, w in enumerate([55, 55, 3]):
        expect(got[20 + n], w, f"group memory's end {n}")
    for n, w in enumerate([100, 100, 100, 5, 6, 6, 0x19, 8, 0xEEEEEEEE, 0xEEEEEEEE, 0xEEEEEEEE, 2, 0xEEEEEEEE, 4]):
        expect(got[n], w, f"word {n}")
    for n, w in enumerate([100, 100, 100, 105, 500, ONES, 7, 100, 100]):
        expect(got[256 + n], w, f"second buffer {n}")
    expect(got[320], 6, "the counter")


TEXTURE = [[OP["dcl_resource"] | 8 << 11 | 4 << 24, *reg("resource", 4, mask="xyzw"), 0x5555],
           [OP["dcl_sampler"] | 3 << 24, 0x00106000, 0]]
T4, S0 = reg("resource", 4), [0x00106000, 0]
T5, S1 = reg("resource", 5, swizzle="x"), [0x00106000, 1]


def test_textures():
    """Levels, gradients, offsets, gathers and sizes, on a texture whose texels say where they are."""
    first = lambda *v: imm(*v, *[0] * (4 - len(v)))  # noqa: E731
    at = first(0.3, 0.6, 1.0)  # texel 4, 4 of slice 1; 2, 2 of level 1; 1, 1 of level 2
    checks = [
        (ins("sample_l", r(0, mask="xyzw"), at, T4, S0, cb(0, swizzle="x")), (2.0, 2.0, 1.0, 1.0)),
        (ins("sample_l", r(0, mask="xyzw"), at, T4, S0, cb(0, swizzle="y")), (1.0, 1.0, 1.0, 2.0)),
        (moved("sample_l", -1, 2, r(0, mask="xyzw"), at, T4, S0, imm(0.0)), (3.0, 6.0, 1.0, 0.0)),
        (ins("sample_d", r(0, mask="xyzw"), at, T4, S0, first(1 / 16, 0.0), first(0.0, 4 / 8)), (1.0, 1.0, 1.0, 2.0)),
        (ins("sample_d", r(0, mask="xyzw"), at, T4, S0, first(2 / 16, 0.0), first(0.0, 1 / 8)), (2.0, 2.0, 1.0, 1.0)),
        (ins("ld", r(0, mask="xyzw"), imm(5, 2, 1, 1), T4), (5.0, 2.0, 1.0, 1.0)),
        (moved("ld", -2, 1, r(0, mask="xyzw"), imm(5, 2, 0, 1), T4), (3.0, 3.0, 0.0, 1.0)),
        (moved("ld", 7, -8, r(0, mask="xyzw"), imm(5, 8, 0, 0), T4), (12.0, 0.0, 0.0, 0.0)),
        (ins("ld", r(0, mask="xyzw"), imm(5, 2, 1, 0), reg("resource", 4, swizzle="wzyx")), (0.0, 1.0, 2.0, 5.0)),
        (ins("gather4", r(0, mask="xyzw"), first(4 / 16, 4 / 8, 1.0), T4, [0x0010600A, 0]), (3.0, 4.0, 4.0, 3.0)),
        (ins("gather4", r(0, mask="xyzw"), first(4 / 16, 4 / 8, 1.0), T4, [0x0010601A, 0]), (4.0, 4.0, 3.0, 3.0)),
        (moved("gather4", -2, 1, r(0, mask="xyzw"), first(4 / 16, 4 / 8, 1.0), T4, [0x0010600A, 0]), (1.0, 2.0, 2.0, 1.0)),
        (ins("sample_c_lz", r(0, mask="x"), at, T5, S1, imm(0.2)), (1.0,)),
        (ins("sample_c_lz", r(0, mask="x"), at, T5, S1, imm(0.3)), (0.0,)),
        (ins("resinfo", r(0, mask="xyzw"), imm(1), T4), (8.0, 4.0, 2.0, 3.0)),
        (ins("resinfo", r(0, mask="xyzw"), imm(1), T4, flags=1 << 11), (1 / 8, 1 / 4, 2.0, 3.0)),
        (ins("resinfo", r(0, mask="xyzw"), imm(0), T4, flags=2 << 11), (16, 8, 2, 3)),
        (ins("bufinfo", r(0, mask="xyzw"), reg("resource", 0)), (4, 16, 0, 0)),
        (ins("bufinfo", r(0, mask="xyzw"), reg("resource", 1)), (4, 0, 0, 0)),
        (ins("bufinfo", r(0, mask="xyzw"), reg("uav", 0)), (1024, 0, 0, 0)),
    ]
    body = [i for n, (instruction, _) in enumerate(checks) for i in (instruction, store(n * 4, r(0), 4))]
    depth = [[OP["dcl_resource"] | 3 << 11 | 4 << 24, *reg("resource", 5, mask="xyzw"), 0x5555],
             [OP["dcl_sampler"] | 1 << 11 | 3 << 24, 0x00106000, 1]]
    got = run("textures", body, [1.0, 2.0], extra=TEXTURE + depth)
    for n, (_, wanted) in enumerate(checks):
        for i, w in enumerate(wanted):
            expect(got[n * 4 + i], w, f"check {n}, component {i}")


def graphics(stage, inputs, outputs, declarations, body):
    """A vertex or pixel shader; an input or output is (name, system value, component type, register, mask)."""
    def signature(elements):
        names, rows = b"", b""
        for n, (name, system, kind, register, mask) in enumerate(elements):
            rows += struct.pack("<6I", 8 + 24 * len(elements) + len(names), n, system, kind, register, mask | mask << 8)
            names += name.encode() + b"\0"
        return struct.pack("<II", len(elements), 8) + rows + names.ljust(-(-len(names) // 4) * 4, b"\0")
    words = [w for i in declarations + [[OP["dcl_temps"] | 2 << 24, 2]] + body + [ins("ret")] for w in i]
    return dxbc.container([("ISGN", signature(inputs)), ("OSGN", signature(outputs)),
                           ("SHEX", struct.pack(f"<{len(words) + 2}I", dxbc.STAGES.index(stage) << 16 | 0x50, len(words) + 2, *words))])


def draw(name, vertex, pixel):
    """The three targets' floats: 16 x 16 x 4 each."""
    for stage, data in ("vs", vertex), ("ps", pixel):
        (OUT / f"{name}_{stage}.dxbc").write_bytes(data)
    ran = subprocess.run([OUT / "run_converted", OUT / f"{name}_vs.dxbc", OUT / f"{name}_ps.dxbc", OUT / f"{name}.result", "draw"],
                         capture_output=True, text=True, timeout=120, env=SYNC)
    if ran.returncode or "VUID" in ran.stdout + ran.stderr or "SYNC-HAZARD" in ran.stdout + ran.stderr or "Validation" in ran.stdout + ran.stderr:
        raise AssertionError((ran.stdout + ran.stderr).strip())
    return struct.unpack("<3072f", (OUT / f"{name}.result").read_bytes())


def declare(name, operand, *tail, mode=0):
    return ins(name, operand, list(tail), flags=mode << 11)


def test_screen_levels():
    """What depends on the pixels beside this one: derivatives, the level a sample picks, bias, noperspective inputs."""
    v, o = (lambda n, **k: reg("input", n, **k)), (lambda n, **k: reg("output", n, **k))  # noqa: E731
    vertex = graphics("vs", [("POSITION", 0, 3, 0, 15)], [("SV_Position", 1, 3, 0, 15), ("ONE", 0, 3, 1, 15), ("TWO", 0, 3, 2, 15)],
        [declare("dcl_input", v(0, mask="xyzw")), declare("dcl_output_siv", o(0, mask="xyzw"), 1),
         declare("dcl_output", o(1, mask="xyzw")), declare("dcl_output", o(2, mask="xyzw"))],
        [ins("mul", r(0, mask="x"), v(0, swizzle="x"), imm(0.5)), ins("mad", r(0, mask="x"), r(0, swizzle="x"), imm(0.5), imm(1.5)),
         ins("mul", o(0, mask="xyzw"), v(0), r(0, swizzle="x")),  # w: 2 on the left, 4 on the right
         ins("mov", o(1, mask="xyzw"), v(0)), ins("mov", o(2, mask="xyzw"), v(0))])
    pixel = graphics("ps", [("SV_Position", 1, 3, 0, 15), ("ONE", 0, 3, 1, 15), ("TWO", 0, 3, 2, 15)],
        [("SV_Target", 0, 3, n, 15) for n in range(3)],
        [*TEXTURE, declare("dcl_input_ps_siv", v(0, mask="xyzw"), 1, mode=4), declare("dcl_input_ps", v(1, mask="xyzw"), mode=2),
         declare("dcl_input_ps", v(2, mask="xyzw"), mode=4), *(declare("dcl_output", o(n, mask="xyzw")) for n in range(3))],
        [ins("mul", r(0, mask="xyzw"), v(0, swizzle="xyxy"), imm(2 / 16, 2 / 8, 0.0, 0.0)), ins("mov", r(0, mask="z"), imm(1.0)),
         ins("sample", r(1, mask="x"), r(0), reg("resource", 4, swizzle="wwww"), S0), ins("mov", o(0, mask="x"), r(1)),
         ins("sample_b", r(1, mask="y"), r(0), reg("resource", 4, swizzle="wwww"), S0, imm(1.0)), ins("mov", o(0, mask="y"), r(1)),
         ins("sample_b", r(1, mask="z"), r(0), reg("resource", 4, swizzle="wwww"), S0, imm(-1.0)), ins("mov", o(0, mask="z"), r(1)),
         ins("lod", r(1, mask="w"), r(0), reg("resource", 4, swizzle="xxxx"), S0), ins("mov", o(0, mask="w"), r(1)),
         ins("mul", r(0, mask="xy"), v(0), imm(3.0, 5.0, 0.0, 0.0)),
         ins("deriv_rtx", o(1, mask="x"), r(0, swizzle="x")), ins("deriv_rty", o(1, mask="y"), r(0, swizzle="y")),
         ins("deriv_rtx_coarse", o(1, mask="z"), r(0, swizzle="y")), ins("deriv_rty_coarse", o(1, mask="w"), r(0, swizzle="x")),
         ins("mov", o(2, mask="x"), v(1)), ins("mov", o(2, mask="y"), v(2, swizzle="xxxx")),
         # x * y changes across x by y: the fine derivative has this row's, the coarse one the 2x2 block's first
         ins("mul", r(0, mask="x"), v(0, swizzle="x"), v(0, swizzle="y")), ins("deriv_rtx_fine", o(2, mask="z"), r(0, swizzle="x")),
         ins("deriv_rty_fine", o(2, mask="w"), r(0, swizzle="x"))])
    values = draw("levels", vertex, pixel)
    for y in range(16):
        for x in range(16):
            at = (y * 16 + x) * 4
            across = (x + 0.5) / 16
            even = -2 + 4 * across                                         # along the screen
            true = (-2 / 2 * (1 - across) + 2 / 4 * across) / ((1 - across) / 2 + across / 4)
            wanted = [1, 2, 0, 1, 3, 5, 0, 0, true, even, y + 0.5, x + 0.5]
            for n, w in enumerate(wanted):
                got = values[at + n % 4 + n // 4 * 1024]
                if abs(got - w) > 1e-3:
                    raise AssertionError(f"pixel {x},{y} value {n}: got {got}, expected {w}")


def test_draw():
    """A vertex and a pixel shader together: what each gets from the draw, and what goes from one to the other."""
    flt, sint, uint = 3, 2, 1
    v, o = (lambda n, **k: reg("input", n, **k)), (lambda n, **k: reg("output", n, **k))
    vertex = graphics("vs",
        [("POSITION", 0, flt, 0, 15), ("PAIR", 0, sint, 1, 3), ("BYTES", 0, uint, 2, 15), ("SV_VertexID", 6, uint, 3, 1)],
        [("SV_Position", 1, flt, 0, 15), ("COLOR", 0, flt, 1, 15), ("NUMBERS", 0, uint, 2, 7)],
        [declare("dcl_input", v(0, mask="xyzw")), declare("dcl_input", v(1, mask="xy")), declare("dcl_input", v(2, mask="xyzw")),
         declare("dcl_input_sgv", v(3, mask="x"), 6), declare("dcl_output_siv", o(0, mask="xyzw"), 1),
         declare("dcl_output", o(1, mask="xyzw")), declare("dcl_output", o(2, mask="xyz"))],
        [ins("mov", o(0, mask="xyzw"), v(0)), ins("itof", r(0, mask="xy"), v(1)), ins("mov", o(1, mask="xy"), r(0)),
         ins("utof", o(1, mask="z"), v(3, swizzle="x")), ins("mov", o(1, mask="w"), imm(4.0)),
         ins("mov", o(2, mask="x"), v(1, swizzle="x")), ins("mov", o(2, mask="y"), v(2, swizzle="x")),
         ins("iadd", o(2, mask="z"), v(3, swizzle="x"), imm(50))])
    pixel = graphics("ps",
        [("SV_Position", 1, flt, 0, 15), ("COLOR", 0, flt, 1, 15), ("NUMBERS", 0, uint, 2, 7), ("SV_IsFrontFace", 9, uint, 3, 1)],
        [("SV_Target", 0, flt, n, 15) for n in range(3)],
        [declare("dcl_input_ps_siv", v(0, mask="xyzw"), 1, mode=4), declare("dcl_input_ps", v(1, mask="xyzw"), mode=2),
         declare("dcl_input_ps", v(2, mask="xyz"), mode=1), declare("dcl_input_ps_sgv", v(3, mask="x"), 9, mode=1),
         *(declare("dcl_output", o(n, mask="xyzw")) for n in range(3))],
        [ins("mov", o(0, mask="xyzw"), v(0)), ins("mov", o(1, mask="xyzw"), v(1)), ins("itof", o(2, mask="xyz"), v(2)),
         ins("and", o(2, mask="w"), v(3, swizzle="x"), imm(1.0))])
    values = draw("draw", vertex, pixel)
    for y in range(16):
        for x in range(16):
            at = (y * 16 + x) * 4
            left, down = (x + 0.5) / 16, (y + 0.5) / 16
            ident = left + 2 * down                      # a strip's corners are vertices 0 to 3
            second = left + down > 1                     # the second triangle starts at vertex 1
            wanted = [x + 0.5, y + 0.5, 0.5, 2.0, -300 - ident, 7.0, ident, 4.0]
            for n, w in enumerate(wanted):
                got = values[at + n % 4 + n // 4 * 1024]
                if abs(got - w) > 1e-3:
                    raise AssertionError(f"pixel {x},{y} value {n}: got {got}, expected {w}")
            if abs(left + down - 1) < 1e-6:
                continue
            got = values[2048 + at:2048 + at + 4]
            if got != ((-301.0, 200.0, 51.0, 1.0) if second else (-300.0, 200.0, 50.0, 1.0)):
                raise AssertionError(f"pixel {x},{y} integers: got {got}")


def test_refusals():
    """What isn't handled, or is cut short, is refused: nothing half converted comes out."""
    good = shader([ins("mov", r(0, mask="x"), imm(1)), store(0, r(0))])
    cases = {"empty": b"", "short": good[:40], "cut": good[:-8], "header": b"DXBD" + good[4:],
             "opcode": shader([[OP["interface_call"] | 1 << 24]]), "flow": shader([ins("endif")]),
             "open": shader([ins("loop")]), "temp": shader([ins("mov", r(99, mask="x"), imm(1))]),
             "length": shader([[OP["mov"] | 40 << 24, 0]]), "slot": shader([ins("ld", r(0, mask="x"), imm(0), reg("resource", 63))])}
    for name, data in cases.items():
        (OUT / f"bad_{name}.dxbc").write_bytes(data)
    (OUT / "bad.txt").write_text("".join(f"bad_{n}\n" for n in cases))
    out = subprocess.run([OUT / "convert_shaders", OUT, OUT, OUT / "bad.txt"], capture_output=True, text=True)
    if out.stdout.count("FAIL") != len(cases) or out.returncode != 1:
        raise AssertionError(out.stdout + out.stderr)


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    gfx = ROOT / "enhanced" / "gfx_vk"
    common = ["clang++", "-std=c++17", "-O1", "-g", "-Wall", "-Werror", "-fno-exceptions", f"-I{ROOT / 'include'}", f"-I{gfx}",
              gfx / "dxbc_convert.cpp", gfx / "spirv_pack.cpp", gfx / "vk_api.cpp", HERE / "platform_host.cpp"]
    device = [gfx / n for n in ("vk_device.cpp", "vk_latency.cpp", "vk_latch.cpp", "vk_resources.cpp", "vk_pipeline.cpp", "gfx_format.cpp", "gfx_device.cpp")]
    subprocess.run([*common, HERE / "convert_shaders.cpp", "-ldl", "-o", OUT / "convert_shaders"], check=True)
    subprocess.run([*common, *device, HERE / "run_converted.cpp", "-ldl", "-o", OUT / "run_converted"], check=True)


def converter_sums(names):
    """{which shaders: (converter version, how many, sum of their names, sum of what comes out)}"""
    sums = {}
    for what, folder, listed in (("tests", OUT, names), ("game", ROOT / ".work" / "shaders", None)):
        listed = sorted(listed if listed is not None else (p.stem for p in folder.glob("*.dxbc")))
        if not listed:
            continue
        text = "".join(f"{n}\n" for n in listed)
        (OUT / "version.txt").write_text(text)
        out = subprocess.run([OUT / "convert_shaders", folder, "-", OUT / "version.txt"], capture_output=True, text=True)
        found = re.search(r"version (\d+) sum ([0-9a-f]{16})", out.stdout)
        if out.returncode or not found:
            raise AssertionError(out.stdout + out.stderr)
        sums[what] = (found[1], str(len(listed)), hashlib.sha256(text.encode()).hexdigest()[:16], found[2])
    return sums


def check_converter_version(names, record):
    path = HERE / "converter_version.tsv"
    known = {}
    if path.exists():
        known = {row[0]: tuple(row[1:]) for row in (line.split("\t") for line in path.read_text().splitlines()[1:])}
    now = converter_sums(names)
    changed = [what for what, row in now.items() if what in known and known[what][1:3] == row[1:3] and known[what][3] != row[3]]
    raised = all(int(now[what][0]) > int(known[what][0]) for what in changed)
    if changed and not raised:
        raise AssertionError(f"other SPIR-V for the {' and '.join(changed)} shaders: raise DXBC_CONVERTER_VERSION (dxbc_convert.h), "
                             "or players keep the old, then run this with --record")
    if record:
        rows = {**known, **now}
        path.write_text("shaders\tversion\tcount\tnames\toutput\n" + "".join("\t".join((w, *r)) + "\n" for w, r in rows.items()))
    elif {what: row for what, row in known.items() if what in now} != now:
        raise AssertionError("converter_version.tsv is of another version or of other shaders: run this with --record")


def main():
    only = sys.argv[sys.argv.index("-k") + 1] if "-k" in sys.argv else ""
    build()
    made = {p: p.stat().st_mtime_ns for p in OUT.glob("*.dxbc")}
    failed = 0
    for name, test in list(globals().items()):
        if not name.startswith("test_") or only not in name:
            continue
        try:
            test()
            print(f"ok   {name}")
        except (AssertionError, subprocess.SubprocessError) as e:
            failed += 1
            print(f"FAIL {name}: {e}")
    if not only and not failed:
        # what the tests above wrote just now, without the ones that are to be refused
        names = [p.stem for p in OUT.glob("*.dxbc") if p.stat().st_mtime_ns != made.get(p) and not p.stem.startswith("bad_")]
        try:
            check_converter_version(names, "--record" in sys.argv)
            print("ok   the converter's version")
        except AssertionError as e:
            failed += 1
            print(f"FAIL the converter's version: {e}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
