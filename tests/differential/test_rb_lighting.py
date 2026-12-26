"""Hand-written cases for deferred lighting (gfx_d3d/rb_lighting.cpp). The light culling's are in test_rb_passes.py.

Direct3D is model COM objects; other callees note their arguments and a checksum of the state (test_rb_draw3d.py), here of the whole state.
Those that can change the size the scene is drawn in do, so that what is read again after a call and what isn't differ.

- RB_SetTexturesForDeferred: the target drawn into is the effects' shadows or not, each way of having those; the dvar and the view's motion
  vectors, each on and off; odd and even frames; targets of one size and of several.
- sub_141D5BF40: by tiles or not; every one of three frames, and the frame count about to wrap; sizes that 7 more wraps round 16 bits, or
  0; a shader already set, both the same, or none.
- RB_DeferredLighting: every source of sun shadows and way of effects' shadows; into an image or not; every kind of ambient occlusion and
  one past them; nothing to clear; what the workers recorded there or not, one by one; none to very many spot shadows, some without a slice, and
  the count changing meanwhile; by tiles, or not, or the debug view of the probes; each of the three sets of shaders; each maker's driver
  there or not.
"""
import random
import struct
import zlib

import syms
from com import ComModel
from test_r_cmdbuf import big, low, note, reg
from test_r_startup import mem, noted, place, stack
from test_rb_2d import CONTEXT, CTX, OTHER, R8, R9, RCX, RDX, state_bytes
from test_rb_draw3d import DATA, FAKES, OWNERS, TARGETS, VIEW, dvars, list_counts, view_time
from test_rb_draw3d import on_state as on_state_parts

SIGS = {(CTX, 0x220): "iipp", (CTX, 0x228): "ppi", (CTX, 0x230): "iip", (CTX, 0x218): "iip", (CTX, 0x150): "pi", (CTX, 0x198): "pp",
        ("IUnknown", 0x18): "", ("IUnknown", 0x20): ""}
DUMPS = {(CTX, 0x220): {2: 8}, (CTX, 0x230): {2: 8}, (CTX, 0x218): {2: 8}, (CTX, 0x198): {1: 16}}
LIGHTS, LIGHT_DATA, POSTFX, CACHE, LISTS, SPOTS, BUFFERS, SHADERS = (0x700000 + i * 0x4000 for i in range(8))
TABLE = 0x740000
ONE_SHADER = ["unk_1486F0448", "unk_1486F0458", "unk_1486F0460", "unk_1486F0C50", "unk_1486F0468", "unk_1486F0478", "unk_1486F0488", "unk_1486F0490",
              "unk_1486F04A8", "unk_1486F04B0"]
ENTRY = 0x200


def rest(mu, state):
    note(mu, "rest", zlib.crc32(mem(mu, state + 0x5600, 0x8110 - 0x5600)))


def on_state(name, *which, returns=None, resizes=False):
    inner = on_state_parts(name, *which, returns=returns)

    def fake(mu):
        state = reg(mu, RCX)
        got = inner(mu)
        rest(mu, state)
        if resizes:
            mu.mem_write(state + 0x1D40, struct.pack("<I", (struct.unpack("<I", mem(mu, state + 0x1D40, 4))[0] + 3) % 8))
        return got
    return fake


def world(w, r, variant, null):
    m = ComModel(SIGS, None, DUMPS)
    m.install(w.m)
    assert (m.new(CTX), m.new(CTX)) == (CONTEXT, OTHER)
    base = big()
    w.u64(syms.va("dx_context"), CONTEXT)
    w.write(syms.va("dx_vendor"), struct.pack("<i", r.randrange(4)))
    w.write(syms.va("dx_nvapiInitialized"), bytes([r.randrange(2)]))
    w.u64(syms.va("unk_1486F0E68"), m.new("IUnknown") if r.randrange(2) else 0)
    w.u64(syms.va("dx_device"), 0xD1CE)
    # render targets
    w.u64(syms.va("gfx_renderTargetState"), base + TARGETS)
    size = lambda: r.choice([r.randrange(1, 4096), r.randrange(1, 4096), 0, 1, 7, 8, 9, 0xFFF8, 0xFFF9, 0xFFFF])
    for i in [*range(10), 0x16, 0x17, 0x1F]:
        for k in range(8):
            at = base + TARGETS + i * 0xAE0 + k * 0x150
            w.write(at, struct.pack("<HH", size(), size()))
            for part in (0, 2, 3, 12):  # textures, and one read-write view
                w.u64(at + 0x60 + part * 8, 0xAA00000 + i * 0x10000 + k * 0x1000 + part)
        w.write(base + TARGETS + i * 0xAE0 + 0xA8A, bytes([r.random() < 0.7]))
    # shaders: ten, and three sets of 64
    def shader(at, number):
        for v in {variant, (variant + 1) % 8}:
            w.u64(at + v * 0x38, 0x5A000000 + number * 8 + v)
    for i, name in enumerate(ONE_SHADER):
        shader(base + SHADERS + i * ENTRY + 0x10, i)
        w.u64(syms.va(name), base + SHADERS + i * ENTRY)
    if null:  # none, where there is one of nothing
        w.u64(syms.va(null), 2**64 - 0x10 - variant * 0x38)
    for i in range(192):
        shader(base + TABLE + i * ENTRY + 0x10, 0x100 + i)
    same = r.random() < 0.3
    w.write(syms.va("unk_1486F04C8"), struct.pack("<192Q", *[base + TABLE + (i & ~1 if same else i) * ENTRY for i in range(192)]))
    if same:
        w.u64(syms.va("unk_1486F04B0"), base + SHADERS + 8 * ENTRY)
        w.u64(syms.va("unk_1486F0490"), base + SHADERS + 5 * ENTRY)
    w.write(syms.va("dx_samplerStates") + 0x12 * 8, struct.pack("<Q", 0x5112))
    w.write(syms.va("dx_samplerStates") + 0x2B2 * 8, struct.pack("<Q", 0x52B2))
    w.write(syms.va("dx_samplerStates") + 0x2A9 * 8, struct.pack("<Q", 0x52A9))
    for k in range(8):
        for a, b in ((0x228, 0x250), (0xAB8, 0xB48)):
            w.write(syms.va("unk_14A4FE020") + k * 0xB48 + a, r.randbytes(b - a))
    # the frontend's data
    for i in range(4):
        w.write(base + BUFFERS + i * 0x40, struct.pack("<5Q", *[0xB0FF000 + i * 0x10 + p for p in range(5)]))
        w.u64(base + DATA + 0xF9620 + i * 8, base + BUFFERS + i * 0x40)
    w.write(base + DATA + 0x8A364, struct.pack("<I", r.choice([0, 1, 2, 3, 4, 5, 0x80000001, 0xFFFFFFFD, 0xFFFFFFFE, 0xFFFFFFFF])))
    # images
    w.u64(syms.va("unk_1486C3960"), base + OWNERS)
    w.u64(base + OWNERS + 8, 0x1A6E000)
    w.u64(syms.va("unk_1486EFAD8"), 0x1A6E100)
    w.u64(syms.va("unk_1486EFAE0"), 0x1A6E200)
    return m


def view(w, r, variant, **fields):
    at, base = big() + VIEW, big()
    for a, b in ((0x280, 0x3C0), (0x1F10, 0x1F28), (0xB0DA0, 0xB0E78), (0xB24C8, 0xB24F0), (0xB2670, 0xB26B0)):
        w.write(at + a, r.randbytes(b - a))
    targets = [0xB0DAC, 0xB0DB0, 0xB0DD4, 0xB0DDE, 0xB0E2E, 0xB0E58, 0xB0E5A, 0x1F18, 0x1F1A]
    for i, offset in enumerate(targets):
        w.write(at + offset, struct.pack("<H", i + 1))
    w.write(at + 0x2D4, bytes([variant]))
    w.u64(at + 0x358, base + OWNERS + 0x800)
    w.u64(base + OWNERS + 0x820, 0x1A6E300)
    w.u64(at + 0x3B0, base + LIGHTS)
    w.u64(base + LIGHTS, base + LIGHT_DATA)
    w.write(base + LIGHT_DATA, r.randbytes(0x40))
    w.u64(at + 0x400, base + POSTFX)
    w.u64(at + 0x1F10, base + CACHE)
    w.u64(base + CACHE, 0xCAC4E)
    for offset, data in fields.items():
        w.write(at + int(offset[1:], 16), data)


def state_for(r, surface, **fields):
    device = r.choice([CONTEXT, OTHER])
    return bytes(state_bytes(r, device, x1D40=struct.pack("<I", surface), x80F0=struct.pack("<Q", big() + DATA), x8104=bytes([r.randrange(2)]),
                             x40C0=struct.pack("<Q", r.choice([0, 0x1234])), x2308=bytes([r.randrange(2)]), **fields))


def target_of(mu):
    return 0xABCD0009


def buffer_of(mu):
    return big() + OWNERS + 0x700


def fakes():
    return {**FAKES, "sub_141D6DD20": on_state("sub_141D6DD20", "q", returns=target_of), "sub_141D6DDB0": on_state("sub_141D6DDB0", "q", returns=buffer_of),
           "?sub_141D457F0@@YAXPEADGEGE@Z": on_state("sub_141D457F0", "h", "b", "h", "b"),
           "?RB_SetRenderTarget@@YAXPEADG@Z": on_state("RB_SetRenderTarget", "h", resizes=True),
           "?sub_141DED7F0@@YAXPEADIII@Z": on_state("sub_141DED7F0", "i", "i", "i", resizes=True),
           "?R_FlushConstantBuffers@@YAXPEAD@Z": on_state("R_FlushConstantBuffers"),
           "NvAPI_D3D11_BeginUAVOverlap": noted("begin overlap", "q"), "NvAPI_D3D11_EndUAVOverlap": noted("end overlap", "q")}


# ---- what it reads ----------------------------------------------------------------------------------------------
def texture_inputs():
    r = random.Random(0x141D5BA00)
    out = []
    for _ in range(80):
        surface, pick = r.randrange(8), r.randrange(1 << 30)
        install, dvar_fakes = dvars(r, unk_1486BF848=r.random() < 0.7)
        same = r.random() < 0.3

        def setup(w, install=install, pick=pick, moving=r.choice([0, 1, 1, 0x80]), mode=r.choice([0, 1, 2, 2, 3])):
            p = random.Random(pick)
            world(w, p, 0, None)
            install(w)
            view(w, p, 0, xB2678=struct.pack("<i", mode))
            w.write(big() + POSTFX + 0x1D30, bytes([moving]))
        out.append({"args": [state_for(r, surface, x80C0=struct.pack("<H", 9 if same else 4)), big() + VIEW, r.choice([3, 5, 0x16])], "setup": setup,
                    "fakes": dvar_fakes})
    return out


# ---- the G-buffer's depth and normals ----------------------------------------------------------------------------
def resolve_inputs():
    r = random.Random(0x141D5BF40)
    out = []
    for _ in range(100):
        surface, pick, variant = r.randrange(8), r.randrange(1 << 30), r.randrange(8)
        fields = {}
        if r.random() < 0.25:
            fields["x1DD0"] = struct.pack("<Q", big() + SHADERS + 8 * ENTRY + 0x10 + variant * 0x38)

        def setup(w, pick=pick, variant=variant, null=r.choice([None, None, None, "unk_1486F04A8", "unk_1486F04B0"]), tiles=r.choice([0, 1, 1, 1, 0x40])):
            p = random.Random(pick)
            world(w, p, variant, null)
            view(w, p, variant, x3A1=bytes([tiles]))
        out.append({"args": [state_for(r, surface, **fields), big() + DATA, big() + VIEW, r.choice([3, 5, 0x16, 0x17])], "setup": setup})
    return out


# ---- the whole --------------------------------------------------------------------------------------------------
def recorded(mu):  # its first argument is not set
    note(mu, "sub_141D4AA40", reg(mu, RDX), reg(mu, R8))
    rest(mu, reg(mu, R8))


def cache_update(mu):  # the second and third are not set
    note(mu, "RB_SunShadowCacheUpdate", reg(mu, RCX), reg(mu, R9), stack(mu, 4) & 0xFFFFFFFF)
    rest(mu, reg(mu, RCX))


def drawing(name, at, fewer=False):
    """A shadow map's function: (view, index, state), or (view, state). May change how many there are."""
    def fake(mu):
        state, seen = reg(mu, (RDX, R8)[at - 1]), reg(mu, RCX)
        note(mu, name, seen, low(mu, RDX) if at == 2 else None, zlib.crc32(mem(mu, state, 0x8110)))
        if fewer and mem(mu, big() + SPOTS + 0x3000, 1)[0]:
            count = struct.unpack("<I", mem(mu, seen + 0x1F24, 4))[0]
            mu.mem_write(seen + 0x1F24, struct.pack("<I", count - 1))
    return fake


def only(name):
    """A callee whose second argument isn't set: the state and the view."""
    def fake(mu):
        note(mu, name, reg(mu, RCX), reg(mu, R8))
        rest(mu, reg(mu, RCX))
    return fake


def color(mu):
    mu.mem_write(reg(mu, RCX), struct.pack("<4f", 0.25, 0.5, 0.75, 1.0))
    note(mu, "R_GetClearColor", mem(mu, big() + LIGHT_DATA, 0x40))
    return 1


def lists(mu):
    list_counts(mu)
    note(mu, "draw", place(mu, stack(mu, 5)))
    rest(mu, reg(mu, RCX))
    return 1


def upload_lights(mu):
    note(mu, "sub_141D5B530", reg(mu, RCX), low(mu, RDX) & 0xFF, mem(mu, big() + LIGHT_DATA, 0x40))


def lighting_inputs():
    r = random.Random(0x141D5CA10)
    out = []
    for i in range(240):
        surface, pick, variant = r.randrange(8), r.randrange(1 << 30), r.randrange(8)
        probes, tiles = r.random() < 0.2, r.random() < 0.6
        install, dvar_fakes = dvars(r, unk_1486BF5A0=r.choice([0, 1, 2, 3, 4, 5, 6, 0x7FFFFFFF, 0x80000001, 0xFFFFFFFF]), r_debugShowProbeBlends=probes,
                                    unk_1486BF850=r.randrange(2), unk_1486BF848=r.randrange(2))
        fields = {"x22B8": struct.pack("<i", r.choice([0, 1, 2, 2, 3]))}
        if r.random() < 0.2:
            fields["x1DD0"] = struct.pack("<Q", big() + SHADERS + (4 if tiles else 0) * ENTRY + 0x10 + variant * 0x38)

        def setup(w, i=i, install=install, pick=pick, variant=variant, tiles=tiles, moving=r.randrange(2), clears=r.random() < 0.7,
                  null=r.choice([None] * 5 + ONE_SHADER[:8])):
            p, base = random.Random(pick), big()
            world(w, p, variant, null)
            install(w)
            count = 232 if i == 7 else p.choice([0, 0, 1, 2, 5, 24])
            view(w, p, variant, x304=struct.pack("<i", p.choice([0, 1, 2, 3, 3, 3])), x39C=struct.pack("<i", p.randrange(4)), x3A0=bytes([p.random() < 0.2]),
                 x3A1=bytes([p.choice([1, 0xFF]) if tiles else 0]), xB24C8=bytes([p.random() < 0.3]), xB2678=struct.pack("<i", p.choice([0, 1, 2, -1])),
                 x28C=bytes([p.randrange(2)]), x1F24=struct.pack("<I", count))
            w.write(base + POSTFX + 0x1D30, bytes([moving]))
            w.u64(base + VIEW + 0x1428, base + LISTS)
            for k in range(count):
                w.u64(base + VIEW + 0x1F28 + k * 8, base + SPOTS + k * 0x10)
                w.write(base + SPOTS + k * 0x10 + 10, struct.pack("<h", 0 if i == 7 else p.choice([-1, 0, 3, 0x7FFF, -2])))
            w.write(base + SPOTS + 0x3000, bytes([i != 7 and p.random() < 0.2]))
            workers = b"".join(struct.pack("<84i", *[p.choice([0, 0, 1, -1, 0x100]) for _ in range(84)]).ljust(0xBD0, b"\0") for _ in range(4))
            if i == 7:  # so many that their number wraps round to the first ones
                workers = struct.pack("<84i", 1, 0, 1, *[0] * 81).ljust(0xBD0, b"\0") * 4
            w.write(base + DATA + 0xF6578, workers)
            w.u64(syms.va("unk_15465FD88"), 0x15465 if clears else 0)
        out.append({"args": [state_for(r, surface, **fields), big() + DATA, big() + VIEW], "setup": setup, "fakes": dvar_fakes})
    return out


WHOLE = {
    "RB_DrawCommandBuffer": lists, "RB_DrawDepthPrepassCommandBuffer": on_state("RB_DrawDepthPrepassCommandBuffer", "q", "i"),
    "?sub_141D4A9C0@@YAXPEAD@Z": on_state("sub_141D4A9C0"), "?sub_141D7EC90@@YAXPEAUGfxBuffer@@PEBXI@Z": noted("sub_141D7EC90", "q", "q", "i"),
    "?RB_SunShadowCacheUpdate@@YAXPEAD0PEAXPEBDH@Z": cache_update, "?sub_141D5BF40@@YAXPEADPEBD1G@Z": on_state("sub_141D5BF40", "q", "q", "h"),
    "RB_SpotShadowMaps_Static": on_state("RB_SpotShadowMaps_Static", "q", "q"), "jqFlush": noted("jqFlush", "q"),
    "?sub_141D4AA40@@YAXPEAXPEBUGfxWorkerJob@@PEAD@Z": recorded, "R_DrawViewmodelShadowMaps": drawing("R_DrawViewmodelShadowMaps", 1),
    "R_DrawSunShadowMap": drawing("R_DrawSunShadowMap", 2), "R_DrawSpotShadowMap": drawing("R_DrawSpotShadowMap", 2, True),
    "R_DrawFxShadowMap": drawing("R_DrawFxShadowMap", 2), "sub_141D5C6B0": only("sub_141D5C6B0"), "RB_SSAO": only("RB_SSAO"),
    "sub_141D4A810": on_state("sub_141D4A810", "i"), "R_Set3D": on_state("R_Set3D"), "R_SetGameTime": view_time("R_SetGameTime", True),
    "R_SetSubpixelOffset": view_time("R_SetSubpixelOffset", False), "sub_141DEE880": on_state("sub_141DEE880"), "sub_141D5B530": upload_lights,
    "R_GetClearColor": color, "?RB_SetTexturesForDeferred@@YAXPEADPEBDG@Z": on_state("RB_SetTexturesForDeferred", "q", "h", resizes=True),
    "?RB_SetDeferredLightingConstants@@YAXPEADPEBD@Z": on_state("RB_SetDeferredLightingConstants", "q"),
}

CASES = [
    {"symbol": "?RB_SetTexturesForDeferred@@YAXPEADPEBDG@Z", "ret": "void", "inputs": texture_inputs(), "fakes": fakes()},
    {"symbol": "?sub_141D5BF40@@YAXPEADPEBD1G@Z", "ret": "void", "inputs": resolve_inputs(), "fakes": fakes()},
    {"symbol": "?RB_DeferredLighting@@YAXPEAD0PEBD@Z", "ret": "void", "inputs": lighting_inputs(), "fakes": {**fakes(), **WHOLE}},
]
