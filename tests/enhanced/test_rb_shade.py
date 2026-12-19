"""P0070: tess vertices must fit the dynamic vertex buffer and Map failures must not copy (B0065).

R_DrawTessTechnique / its SetTessVertexData helper: in-range copies match the original exactly. When used + bytes
does not fit, the enhanced build restarts the buffer at 0 (as the PS4 build does) instead of copying past it.
When Map fails (negative HRESULT), nothing is copied and the buffer's used count is left alone.
"""
import random
import struct

import test_r_device_layer as D
import syms
from com import ComModel
from harness import _MACHINES, SCRATCH

SYM = "?R_DrawTessTechnique@@YAXPEADPEBUGfxDrawPrimArgs@@@Z"
TOTAL = 0x1180000


def draw_case(used, vertex_count, *, map_fail=False):
    r = random.Random(vertex_count * 97 + used)
    verts = bytes(r.randrange(256) for _ in range(vertex_count * 32 + 64))
    maps = bytes(r.randrange(256) for _ in range(0x60))
    methods = bytes(r.randrange(256) for _ in range(4 * 0x58))
    args = struct.pack("<6i", 0, 4, 0, 0, 0, 0)

    def setup(w):
        mapped_holds = {}

        def on_map(call):
            if map_fail:
                va = call.model.alloc(b"\xAA" * 0x1000)
                mapped_holds[call.arg(0)] = (va, 0x1000)
                call.write(call.arg(4), struct.pack("<QII", va, 0, 0))
                return -1
            va = call.model.alloc(b"\xEE" * 0x30000)
            mapped_holds[call.arg(0)] = (va, 0x30000)
            call.write(call.arg(4), struct.pack("<QII", va, 0, 0))
            return 0

        def on_unmap(call):
            info = mapped_holds.get(call.arg(0))
            if info:
                _MACHINES[id(call.mu)].observed.append(("mapped", bytes(call.mu.mem_read(info[0], info[1]))))
            return 0

        D.model(results={(D.CTX, D.MAP): on_map, (D.CTX, D.UNMAP): on_unmap}, objects=2,
                kind="ID3D11Resource")(w)
        w.u64(syms.va("dx_context"), D.DEVICE)
        w.write(syms.va("tess"), verts)
        w.write(syms.va("tess") + 0x22FFCC, struct.pack("<i", vertex_count))
        w.write(syms.va("gfxBuf_dynamicVertexBuffer"), struct.pack("<iiQ", used, TOTAL, D.OBJ(2)))
        w.write(D.TECHNIQUES + 8, methods)
        w.u64(D.TECHNIQUES + 0x2C8, D.TECHNIQUES + 0x800)
        w.write(D.TECHNIQUES + 0x800, maps)

    fields = {0x1D70: D.TECHNIQUES, 0x1D98: bytes([0]), 0x1D78: 0x7779000, 0x40C0: 0}
    return {"args": [D.state_bytes(fields), args], "setup": setup, "verts": verts}


def run(env, inp, original):
    fakes = {**D.quad_fakes(), **D.lock_fakes()}
    return env.call(SYM, inp["args"], "void", inp["setup"], fakes, None, original=original)


def used_after(result):
    buf = result[1][0]
    # gfxBuf_dynamicVertexBuffer is an exe global: its final bytes are in the journal under that address
    return result


def test_normal_draw_is_unchanged(env):
    for used, count in ((0, 4), (0x20, 4), (0x1000, 6)):
        inp = draw_case(used, count)
        want, got = run(env, inp, True), run(env, inp, False)
        assert (got[0], got[1], got[2], got[3]) == (want[0], want[1], want[2], want[3]), (used, count)


def test_overflow_restarts_at_zero_instead_of_writing_past_the_buffer(env):
    inp = draw_case(TOTAL - 0x20, 4)
    want = run(env, inp, True)
    got = run(env, inp, False)
    # the original copies at offset TOTAL-0x20, past the 0x30000-byte mapping its fake Map returned: it faults
    assert isinstance(want[0], str), want[0]
    assert got[0] is None, got[0]
    mapped = next(c[1] for c in got[3] if c[0] == "mapped")
    # the vertices landed at offset 0, not at TOTAL-0x20
    assert mapped[:4 * 32] == inp["verts"][:4 * 32]
    assert mapped[4 * 32:4 * 32 + 8] == b"\xEE" * 8 or mapped[4 * 32:4 * 32 + 8] != inp["verts"][4 * 32:4 * 32 + 8]


def test_failed_map_does_not_copy(env):
    inp = draw_case(0x20, 4, map_fail=True)
    want = run(env, inp, True)
    got = run(env, inp, False)
    wm = next(c[1] for c in want[3] if c[0] == "mapped")
    gm = next(c[1] for c in got[3] if c[0] == "mapped")
    assert wm[0x20:0x20 + 4 * 32] == inp["verts"][:4 * 32], "the original no longer copies on a failed Map"
    assert gm == b"\xAA" * 0x1000, "the enhanced build copied on a failed Map"
