"""P0083 to P0088: the glass renderer's room for vertices, and state, constants and overlap in the compute passes.

Each runs the original's own cases (tests/differential) on the exe's function and the enhanced one: apart from what the fix is about, they
do the same.
"""
import struct

import syms
import test_glass_renderer as G
import test_rb_effects as E
import test_rb_lighting as L
import test_rb_lut as T
from harness import STACK, STACK_SIZE
from test_r_cmdbuf import note

SAMPLERS = 0x23D0  # in the state: the compute shader's, two bytes a slot
CHECKSUMS = ("rest", "state")


def case(module, symbol):
    return next(c for c in module.CASES if c["symbol"] == symbol)


def run(env, c, inp, original, setup=None, fakes=None):
    def both(w):
        inp["setup"](w)
        if setup:
            setup(w)
    return env.call(c["symbol"], inp["args"], c["ret"], both, {**c["fakes"], **inp.get("fakes", {}), **(fakes or {})}, None, original=original,
                    limit=c.get("limit", 5_000_000))


def calls(result):
    return [x for x in result[3] if x[0] not in CHECKSUMS]


def test_deferred_textures_note_the_samplers(env):
    c = case(L, "?RB_SetTexturesForDeferred@@YAXPEADPEBDG@Z")
    stale = moving = 0
    for inp in c["inputs"]:
        want, got = run(env, c, inp, True), run(env, c, inp, False)
        assert calls(want) == calls(got) and want[2] == got[2]
        set_ = {call[4]: call for call in got[3] if call[0] == "com" and call[2] == 0x230}
        assert 2 in set_ and 4 in set_
        a, b = bytearray(want[1][0]), bytearray(got[1][0])
        for slot, value in ((2, 0x12), (4, 0x2B2), *([(1, 0x2A9)] if 1 in set_ else [])):
            assert struct.unpack_from("<H", b, SAMPLERS + slot * 2)[0] == value
            stale += struct.unpack_from("<H", a, SAMPLERS + slot * 2)[0] != value
            a[SAMPLERS + slot * 2:SAMPLERS + slot * 2 + 2] = b[SAMPLERS + slot * 2:SAMPLERS + slot * 2 + 2]
        moving += 1 in set_
        assert a == b, "only the samplers' numbers differ"
    assert stale > 50 and 0 < moving < len(c["inputs"])


def test_deferred_lighting_uploads_this_frames_clear_color(env):
    c = case(L, "?RB_DeferredLighting@@YAXPEAD0PEBD@Z")
    color = struct.pack("<4f", 0.25, 0.5, 0.75, 1.0)
    for inp in c["inputs"][::3]:
        want, got = run(env, c, inp, True), run(env, c, inp, False)
        uploads = lambda r: [x[3] for x in r[3] if x[0] == "sub_141D5B530"]
        assert uploads(got) and all(x[0x10:0x20] == color for x in uploads(got))
        assert not any(x[0x10:0x20] == color for x in uploads(want)), "the original uploads what was there before"
        assert [a[:0x10] + a[0x20:] for a in uploads(got)] == [a[:0x10] + a[0x20:] for a in uploads(want)]
        # what is drawn with is a function of the exe or the enhanced build's way to it
        code = lambda x: "code" if isinstance(x, int) and x in (env.original("R_DrawGBuffer"), way) else x
        way = next((x[5] for x in got[3] if x[0] == "list"), None)
        others = lambda r: [tuple(map(code, x)) for x in r[3] if x[0] not in ("sub_141D5B530", "R_GetClearColor")]
        assert others(got) == others(want) and got[1:3] == want[1:3]
        assert len([x for x in got[3] if x[0] == "R_GetClearColor"]) == 1


def test_vision_lut_sets_the_whole_matrix(env):
    c = case(T, "?RB_CreateVisionLutCS@@YAXPEADPEBD@Z")
    broken = 0
    for i, inp in enumerate(c["inputs"][::4]):
        want, got = run(env, c, inp, True), run(env, c, inp, False)
        assert want[0] is None and got == want
        # the same with memory below the stack that reads as no number
        poison = lambda w: w.m.mu.mem_write(STACK + STACK_SIZE - 0x4000, struct.pack("<I", 0x7FC00000) * (0x3E80 // 4))
        assert run(env, c, inp, False, poison) == want
        broken += run(env, c, inp, True, poison)[1] != want[1]
        env.machine.mu.mem_write(STACK, bytes(STACK_SIZE))
    assert broken > 30, "the original's matrix depends on what was in that memory"


def overlap_noted(w):
    w.write(syms.va("dx_vendor"), struct.pack("<i", 1))
    w.write(syms.va("dx_nvapiInitialized"), b"\1")


OVERLAP = {"NvAPI_D3D11_BeginUAVOverlap": lambda mu: note(mu, "begin"), "NvAPI_D3D11_EndUAVOverlap": lambda mu: note(mu, "end")}


def assert_same_but_samplers(want, got, slots):
    a, b = bytearray(want[1][0]), bytearray(got[1][0])
    for slot, value in slots:
        assert struct.unpack_from("<H", b, SAMPLERS + slot * 2)[0] == value, slot
        a[SAMPLERS + slot * 2:SAMPLERS + slot * 2 + 2] = b[SAMPLERS + slot * 2:SAMPLERS + slot * 2 + 2]
    assert a == b and want[2] == got[2]


def test_lmap_generation_ends_the_overlap(env):
    c = case(E, "?FxComputeRender_DispatchLmapGen@@YAXPEADPEBD@Z")
    def run_one(inp, original):
        return run(env, c, inp, original, overlap_noted, {**OVERLAP, "sub_141DC7F90": lambda mu: note(mu, "begin")})
    counts = set()
    for inp in c["inputs"]:
        want, got = run_one(inp, True), run_one(inp, False)
        assert want[0] is None and got[0] is None
        assert ("end",) not in want[3], "the original never ends it"
        assert calls(got) == calls(want) + [("end",)] and calls(got).count(("begin",)) == 1
        lit = any(x[0] == "com" and x[2] == 0x230 for x in got[3])
        assert_same_but_samplers(want, got, ((2, 0x12), (4, 0x2B2)) if lit else ())
        counts.add(lit)
    assert counts == {True, False}


def test_sprites_wait_for_each_other(env):
    c = case(E, "?FxComputeRender_Dispatch@@YAXPEADPEBD@Z")
    for i, inp in enumerate(c["inputs"][::2]):
        for overlap in (0, 1):
            state = bytearray(inp["args"][0])
            struct.pack_into("<i", state, 0x80E8, overlap)
            changed = {**inp, "args": [bytes(state), *inp["args"][1:]]}
            want, got = (run(env, c, changed, original, overlap_noted, OVERLAP) for original in (True, False))
            assert want[0] is None and got[0] is None
            assert calls(got) == ([("end",)] + calls(want) + [("begin",)] if overlap else calls(want))
            assert_same_but_samplers(want, got, ((2, 0x12), (4, 0x2B2)))


# ---- the glass ----------------------------------------------------------------------------------------------------
GLASS = G.CASES[0]


def glass(env, original, **c):
    saved = G.cases
    G.cases = lambda: [c]
    try:
        inp = G.inputs()[0]
    finally:
        G.cases = saved
    return run(env, GLASS, inp, original)


def vertex_buffers(result):
    """The sizes of the two frames' vertex buffers."""
    return [struct.unpack_from("<I", x[1])[0] for x in result[3] if x[0] == "R_CreateBufferEx" and struct.unpack_from("<3I", x[1])[1:] == (2, 1)]


def test_glass_with_room_is_unchanged(env):
    none = 0
    for given, inp in zip(G.cases(), GLASS["inputs"]):
        if given.get("vertices", 0) >= 0x80000000:  # no map asks for that many. What there is room for, where the original takes any number for few
            sizes = vertex_buffers(run(env, GLASS, inp, False))
            assert sizes[0] == sizes[1] and 0 < sizes[0] < 0x8000
            continue
        want, got = run(env, GLASS, inp, True), run(env, GLASS, inp, False)
        assert want[0] != "fault" and got[1:3] == want[1:3]
        if vertex_buffers(want) == [0, 0]:  # the device makes no buffer of nothing: the original ends the game there
            none += 1
            assert vertex_buffers(got) == [32, 32]
            continue
        assert got[3] == want[3] and got[0] == want[0]
    assert none >= 1


def test_glass_without_room_ends(env):
    # the alignment takes the arena past its end, so nothing fits
    for vertices in (1, 2, 3, 4, 5, 40, 41, 42, 43, 400, 401):
        c = dict(gpu_size=0x510, gpu_used=0x508, vertices=vertices, shards=0, indices=0)
        got, want = glass(env, False, **c), glass(env, True, **c)
        assert isinstance(got[0], int) and vertex_buffers(got) == [32, 32], (vertices, got[0])
        assert (b"glass_missing_verts" in [x[1] for x in got[3] if x[0] == "counter"])
        if vertices % 4:
            sizes = None if isinstance(want[0], str) else vertex_buffers(want)
            assert sizes is None or sizes[0] > 0x10000, "the original never stops, or takes room there isn't"
        else:
            assert vertex_buffers(want) == [0, 0]
    got, want = (glass(env, original, gpu_size=0x510, gpu_used=0x100, vertices=33, shards=0, indices=0) for original in (False, True))
    assert vertex_buffers(got) == vertex_buffers(want) == [27 * 32, 27 * 32], "some room"
