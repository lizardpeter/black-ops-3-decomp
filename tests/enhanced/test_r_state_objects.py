"""P0071: the three state-object caches hold 64 entries and never write past them (B0068); a failed Create*State
stores and returns nothing instead of an uninitialised pointer (B0069).

In-range cases from the differential inputs (every eighth) match the original. At 64 entries, a new state is
created and returned but not remembered: the original writes entry 65 past the array and sets the count to 65;
the enhanced build leaves the count at 64 and writes nothing past the array. A Create*State that returns a
negative HRESULT (or no object) is not stored and returns null in the enhanced build.
"""
import struct

import test_r_device_layer as D
import syms
from com import ComModel
from harness import _MACHINES

CASES = (
    ("?R_HW_CreateBlendState@@YAPEAXPEBUGfxStateMap@@@Z", 0x141DED960, "unk_154895110", "unk_1546836B8",
     D.random_blend_map, lambda: D.state_map(blend=[1, 2, 3, 4, 5, 6, 7, 8], flags=1), 0x70, D.blend_described),
    ("?R_HW_CreateDepthStencilState@@YAPEAXPEBUGfxStateMap@@@Z", 0x141DEDB30, "unk_154893510", "unk_1546836BC",
     D.stored_depth_map, lambda: D.state_map(depth=0xF, front=0x1FE001, back=0x1FE001, flags=1),
     0x70, lambda call: bytes(call.mu.mem_read(call.arg(0), 0x34))),
    ("?R_HW_CreateRasterizerState@@YAPEAXPEBUGfxStateMap@@E@Z", 0x141DEDE30, "unk_154891910", "unk_1546836B4",
     D.stored_raster_map, lambda: D.state_map(flags=0x2B), 0x70, lambda call: bytes(call.mu.mem_read(call.arg(0), 0x28))),
)


def run(env, symbol, args, ret, setup, original, fakes=None):
    return env.call(symbol, args, ret, setup, fakes, None, original=original)


def test_differential_sample(env):
    for seed, table, count_name, key, rnd, described, extra in (
        (0x141DED960, "unk_154895110", "unk_1546836B8", D.blend_key, D.random_blend_map, D.blend_described, ()),
        (0x141DEDB30, "unk_154893510", "unk_1546836BC", D.depth_key, D.stored_depth_map,
         lambda call: bytes(call.mu.mem_read(call.arg(0), 0x34)), ()),
        (0x141DEDE30, "unk_154891910", "unk_1546836B4", lambda p: D._fields(p)["flags"], D.stored_raster_map,
         lambda call: bytes(call.mu.mem_read(call.arg(0), 0x28)), ([0, 1, 1, 2, 0xFF],)),
    ):
        symbol = {0x141DED960: CASES[0][0], 0x141DEDB30: CASES[1][0], 0x141DEDE30: CASES[2][0]}[seed]
        for inp in D.state_inputs(seed, table, count_name, key, rnd, described, extra)[::8]:
            sm = inp["args"][0]
            if "BlendState" in symbol:
                blends = struct.unpack_from("<8I", sm, 0)
                valid = all(((b >> shift) & 0xF) < 12 for b in blends for shift in (2, 9, 13, 20))
            elif "DepthStencil" in symbol:
                valid = ((struct.unpack_from("<I", sm, 0x20)[0] >> 1) & 7) < 6
            else:
                valid = ((struct.unpack_from("<I", sm, 0x2C)[0] >> 1) & 3) < 3
            if not valid:
                continue
            want = run(env, symbol, inp["args"], "int64", inp["setup"], True)
            got = run(env, symbol, inp["args"], "int64", inp["setup"], False)
            assert (got[0], got[1], got[2], got[3]) == (want[0], want[1], want[2], want[3]), seed


def test_full_array_is_not_overwritten(env):
    for symbol, _seed, table, count_name, _rnd, fresh, stride, described in CASES:
        args = [fresh()]
        if "Rasterizer" in symbol:
            args.append(1)
        ret = "int64"

        def setup(w):
            D.state_model(described)(w)
            w.u32(syms.va(count_name), 64)

        want = run(env, symbol, args, ret, setup, True)
        got = run(env, symbol, args, ret, setup, False)
        base = syms.va(table)
        # original writes entry 65 (index 64) at table + 64 * 0x70 and raises the count to 65
        assert any(base + 64 * stride <= k < base + 64 * stride + stride for k in want[2]), symbol
        assert not any(base + 64 * stride <= k < base + 64 * stride + stride for k in got[2]), symbol
        assert got[2].get(syms.va(count_name)) in (None, b"\x40"), symbol   # unchanged at 64
        assert want[2].get(syms.va(count_name)) == b"\x41", symbol  # 65
        # the new object is still created and returned in both
        assert want[0] == got[0]


def test_failed_create_is_not_stored(env):
    for symbol, _seed, table, count_name, _rnd, fresh, stride, described in CASES:
        args = [fresh()]
        if "Rasterizer" in symbol:
            args.append(1)

        def setup(w):
            def failing(call):
                call.write(call.arg(1), struct.pack("<Q", 0))
                return -1
            mdl = ComModel(D.SIGS, {(D.DEVICE_KIND, o): failing for o in (D.CREATE_BLEND, D.CREATE_DEPTH, D.CREATE_RASTER)})
            mdl.install(w.m)
            w.u64(syms.va("dx_device"), mdl.new(D.DEVICE_KIND))
            w.u32(syms.va(count_name), 0)

        got = run(env, symbol, args, "int64", setup, False)
        assert got[0] in (0, None), (symbol, got[0])
        assert syms.va(count_name) not in got[2] or got[2].get(syms.va(count_name)) in (None, b"\x00"), symbol


def test_out_of_range_blend_factors_are_zero(env):
    symbol = "?sub_141DED880@@YAXPEAXPEBIPEAUD3D11_RENDER_TARGET_BLEND_DESC@@@Z"
    # every factor field 15: the original reads the culling table (0), the enhanced build uses D3D11_BLEND_ZERO (1)
    blend = (15 << 2) | (1 << 6) | (15 << 9) | (15 << 13) | (1 << 17) | (15 << 20) | (0xF << 24)
    args = [0, struct.pack("<I", blend), b"\xEE" * 0x20]
    want = env.call(symbol, args, "void", None, None, None, original=True)
    got = env.call(symbol, args, "void", None, None, None, original=False)
    wd, gd = want[1][1], got[1][1]
    for off in (4, 8, 0x10, 0x14):
        assert struct.unpack_from("<I", wd, off)[0] == 0 and struct.unpack_from("<I", gd, off)[0] == 1
    # valid factors 0..11 on every field stay identical
    ok = (11 << 2) | (1 << 6) | (10 << 9) | (9 << 13) | (1 << 17) | (8 << 20)
    for b in (ok, 0x00000000, 0x00000001):
        a = [0, struct.pack("<I", b), b"\xEE" * 0x20]
        w = env.call(symbol, a, "void", None, None, None, original=True)
        g = env.call(symbol, a, "void", None, None, None, original=False)
        assert w[1] == g[1]


def _state_desc(env, symbol, args, described, original):
    setup = D.state_model(described)

    def run():
        return env.call(symbol, args, "int64", setup, None, None, original=original)

    r = run()
    return next(c[1] for c in r[3] if c[0] == "described")


def test_depth_compare_index_6_and_7_never(env):
    symbol = "?R_HW_CreateDepthStencilState@@YAPEAXPEBUGfxStateMap@@@Z"
    # depth bits 1-3 = 6 (index 6 of the 6-entry comparison table): original reads 0, enhanced D3D11_COMPARISON_NEVER (1)
    for index, expected in ((6, 1), (7, 1)):
        sm = D.state_map(depth=index << 1, front=0, back=0)
        desc_w = _state_desc(env, symbol, [sm], lambda call: bytes(call.mu.mem_read(call.arg(0), 0x34)), True)
        desc_g = _state_desc(env, symbol, [sm], lambda call: bytes(call.mu.mem_read(call.arg(0), 0x34)), False)
        assert struct.unpack_from("<I", desc_w, 8)[0] != 1
        assert struct.unpack_from("<I", desc_g, 8)[0] == expected
        # valid comparison indexes 0..5 are unchanged
        # (table values 8,8,5,3,7,2)
    for index in range(6):
        sm = D.state_map(depth=index << 1)
        dw = _state_desc(env, symbol, [sm], lambda call: bytes(call.mu.mem_read(call.arg(0), 0x34)), True)
        dg = _state_desc(env, symbol, [sm], lambda call: bytes(call.mu.mem_read(call.arg(0), 0x34)), False)
        assert dw == dg


def test_raster_cull_mode_index_3_is_none(env):
    symbol = "?R_HW_CreateRasterizerState@@YAPEAXPEBUGfxStateMap@@E@Z"
    # flags bits 1-2 = 3: original reads 0 (not a D3D11_CULL_MODE), enhanced D3D11_CULL_NONE (1)
    sm = D.state_map(flags=3 << 1)
    desc_w = _state_desc(env, symbol, [sm, 0], lambda call: bytes(call.mu.mem_read(call.arg(0), 0x28)), True)
    desc_g = _state_desc(env, symbol, [sm, 0], lambda call: bytes(call.mu.mem_read(call.arg(0), 0x28)), False)
    assert struct.unpack_from("<I", desc_w, 4)[0] == 0
    assert struct.unpack_from("<I", desc_g, 4)[0] == 1
    for index in range(3):
        sm = D.state_map(flags=index << 1)
        dw = _state_desc(env, symbol, [sm, 0], lambda call: bytes(call.mu.mem_read(call.arg(0), 0x28)), True)
        dg = _state_desc(env, symbol, [sm, 0], lambda call: bytes(call.mu.mem_read(call.arg(0), 0x28)), False)
        assert dw == dg
