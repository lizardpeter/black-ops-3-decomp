"""Hand-written cases for the colour grading table (RB_CreateVisionLutCS, gfx_d3d/rb_postfx.cpp).

Direct3D is model COM objects; the matrix functions are the game's own, run for real, so the film's numbers are compared to the last bit.

- The film settings: brightnesses in order, out of order, all the same, far apart, not a number; colours on both sides of sRGB's straight
  part and at its end; saturation and temperature; exposure.
- The tables: chosen by the dvar (each way, none, past the end, the most negative there is), by the film, by the view when the world has boxes
  (each count alone), by script or not; more or fewer tables than asked for, or none.
- The world without its own material; a second material and the dvar for it, each there or not; the sampler and shader set already or not.
"""
import random
import struct

import syms
from com import ComModel
from test_r_cmdbuf import big, low, note, reg
from test_rb_2d import CONTEXT, CTX, OTHER, R8, RCX, RDX, state_bytes
from test_rb_draw3d import FAKES, dvars, on_state

SIGS = {(CTX, 0x220): "iipp", (CTX, 0x228): "ppi", (CTX, 0x230): "iip", (CTX, 0x148): "iii"}
DUMPS = {(CTX, 0x220): {2: 8}, (CTX, 0x230): {2: 8}}
VIEW, SETTINGS, WORLD, MATERIALS, SHADERS = 0x100000, 0x500000, 0x510000, 0x520000, 0x530000
NAN = float("nan")


def levels(r):
    """L0 to L4, and how far along the middle of each curve is (M0, M1, M3, M4)."""
    kind = r.randrange(6)
    if kind == 0:  # as a level's settings are
        l = sorted(r.uniform(0, 1) for _ in range(5))
    elif kind == 1:
        l = [r.uniform(-1, 2) for _ in range(5)]
    elif kind == 2:
        l = [r.choice([0.0, 0.5, 1.0])] * 5
    elif kind == 3:
        l = [x + r.choice([-1, 0, 1]) / 8192 for x in (0.25, 0.25 + 1 / 8192, 0.25 + 2 / 8192, 0.25 + 3 / 8192, 0.25 + 4 / 8192)]
    elif kind == 4:
        l = [r.uniform(-1e6, 1e6) for _ in range(5)]
    else:
        l = sorted(r.uniform(0, 1) for _ in range(5))
        l[r.randrange(5)] = NAN
    return l, [r.choice([0.0, 0.5, 1.0, r.uniform(-1, 2)]) for _ in range(4)]


def film(r):
    l, m = levels(r)
    color = lambda: [r.uniform(0, 2) for _ in range(3)]
    tint = [r.choice([r.uniform(0, 1), 0.04045, 0.0, 0.03, 0.05, 1.0, -0.5]) for _ in range(3)]
    if r.random() < 0.05:
        tint[r.randrange(3)] = NAN
    values = [r.choice([6500.0, r.uniform(1000, 15000)]), r.uniform(-1, 1), *tint, r.uniform(-3, 3), *color(),
              *color(), l[0], m[0], *color(), l[1], m[1], *color(), l[2], *color(), l[3], m[2], *color(), l[4], m[3], r.uniform(0, 1)]
    assert len(values) == 0x88 // 4
    index = lambda: r.choice([0, 1, 2, 7, 8, 200, 0xFFFF])
    return struct.pack("<34f4H4f", *values, *[index() for _ in range(4)], *[r.uniform(0, 1) for _ in range(4)])


def inputs():
    r = random.Random(0x141D5E9B0)
    out = []
    for i in range(300):
        pick = r.randrange(1 << 30)
        lut = r.choice([0, 0, 0, 0, 1, 2, 8, 9, 100, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFFFFFE, 0xFFFFFFF8, 0xFFFFFF9C])
        install, dvar_fakes = dvars(r, vc_LUT=lut, r_bloomUseLutALT=r.randrange(2))
        fields = {}
        if r.random() < 0.3:
            fields["x23D0"] = struct.pack("<H", 0xA2)
        if r.random() < 0.3:
            fields["x1DD0"] = struct.pack("<Q", big() + SHADERS + r.randrange(2) * 0x100 + 0x10)

        def setup(w, install=install, pick=pick):
            p, base = random.Random(pick), big()
            m = ComModel(SIGS, None, DUMPS)
            m.install(w.m)
            assert (m.new(CTX), m.new(CTX)) == (CONTEXT, OTHER)
            install(w)
            w.u64(base + VIEW + 0x400, base + SETTINGS)
            w.write(base + VIEW + 0xB2630, struct.pack("<h", p.choice([-1, -1, -2, 0, 3, 9, 0x7FFF])))
            w.write(base + SETTINGS + 0x24, film(p))
            w.write(base + SETTINGS + 0x18B4, struct.pack("<4H4f", *[p.choice([0, 1, 3, 7, 8, 0x8000, 0xFFFF]) for _ in range(4)],
                                                          *[p.uniform(0, 1) for _ in range(4)]))
            w.write(base + SETTINGS + 0x18CC, p.randbytes(4 * 0x110 + 16))
            w.u64(syms.va("unk_1486EFDA0"), base + WORLD)
            for k in range(3):  # materials, a list of what images each has, and the image
                at = base + MATERIALS + k * 0x1000
                w.u64(at + 0x280, at + 0x400)
                w.u64(at + 0x400, at + 0x800)
                w.write(at + 0x8C4, struct.pack("<HH", 0x7777, p.choice([0, 31, 32, 64, 256, 256, 256, 320, 0xFFFF])))
            w.u64(syms.va("unk_1486F0260"), base + MATERIALS)
            w.u64(base + WORLD + 0x530, base + MATERIALS + 0x1000 if p.random() < 0.8 else 0)
            w.u64(base + WORLD + 0x538, base + MATERIALS + 0x2000 if p.random() < 0.6 else 0)
            counts = [0, 0, 0]
            if p.random() < 0.5:
                counts[p.randrange(3)] = p.choice([1, -1])
            for k, count in enumerate(counts):
                w.write(base + WORLD + 0x1B80 + k * 0x10, struct.pack("<iiii", count, 5, 6, 7))
            for k, name in enumerate(("unk_1486F0AE8", "unk_1486F0AF0")):
                w.u64(syms.va(name), base + SHADERS + k * 0x100)
                w.write(base + SHADERS + k * 0x100 + 0x10, struct.pack("<QQQIII", 0x5AD0 + k, 0, 0, *[p.choice([1, 4, 8, 16, 31, 32, 33, 0xFFFFFFFF]) for _ in range(3)]))
            w.u64(syms.va("dx_samplerStates") + 0xA2 * 8, 0x51A2)
            w.u64(syms.va("unk_14FE33198"), 0x3D107)
        out.append({"args": [bytes(state_bytes(r, r.choice([CONTEXT, OTHER]), **fields)), big() + VIEW], "setup": setup, "fakes": dvar_fakes})
    return out


def set_int(mu):
    note(mu, "Dvar_SetInt", reg(mu, RCX), low(mu, RDX), low(mu, R8))


CASES = [
    {"symbol": "?RB_CreateVisionLutCS@@YAXPEADPEBD@Z", "ret": "void", "inputs": inputs(), "fakes": {
        "?sub_141D4A500@@YAXG@Z": FAKES["?sub_141D4A500@@YAXG@Z"], "R_SetupComputeShaderArgs": FAKES["R_SetupComputeShaderArgs"],
        "?R_FlushConstantBuffers@@YAXPEAD@Z": on_state("R_FlushConstantBuffers"), "Dvar_SetInt": set_int}},
]
