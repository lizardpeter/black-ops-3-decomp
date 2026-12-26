"""Hand-written cases for the anti-aliasing passes (gfx_d3d/rb_antialias.cpp), the particles compute shaders draw
(effectscore/fx_compute_render.cpp) and order-independent transparency (gfx_d3d/r_oit.cpp).

Direct3D is model COM objects; other callees note their arguments and a checksum of the state (test_rb_draw3d.py). Every render target,
size of it and part of it has a view of its own.

- RB_FxFXAA: pictures up to 4096 a side and over, each side by itself; its debug shaders; the sampler and each shader set already.
- sub_141D636C0: targets with one size or several.
- sub_141D63D80: every technique, and numbers that are none; every frame of the four, and after the count goes round; the constants as
  wanted already, or in one part only, or not numbers; the frontend's data and the one being drawn on different frames.
- FxComputeRender_DispatchLmapGen, FxComputeRender_Dispatch: no particles, one, as many as a word of bits holds and more, all there is room
  for; the workers finishing while they are waited for; the game's own context or another; the option dvars' every value; the buffers bound
  already or not; the shadow map's image of either kind.
- R_OIT_Apply: both pairs of shaders with and without shadows; each maker's driver there or not; the constant as wanted already or not.
"""
import math
import random
import struct
import zlib

import syms
from com import ComModel
from test_r_cmdbuf import big, low, note, reg
from test_r_startup import mem, noted
from test_rb_2d import CONTEXT, CTX, OTHER, R8, R9, RCX, RDX, state_bytes
from test_rb_draw3d import FAKES, OWNERS, SHADERS, TARGETS, dvars, on_state, view_time, without

SIGS = {(CTX, 0x220): "iipp", (CTX, 0x228): "ppi", (CTX, 0x230): "iip", (CTX, 0x218): "iip", (CTX, 0x150): "qi", (CTX, 0x78): "qi",
        ("IUnknown", 0x20): ""}
DUMPS = {(CTX, 0x220): {2: 8, 3: 4}, (CTX, 0x230): {2: 8}, (CTX, 0x218): {2: 8}}
VIEW_AT, FRONTEND, LIGHTS, SETTINGS, MAPPED = 0x100000, 0x200000, 0x500000, 0x520000, 0x700000
# u16 fields of the view: a target each
VIEW_TARGETS = {0xB0DAC: 1, 0xB0DB0: 2, 0xB0DB2: 3, 0xB0DBA: 4, 0xB0DDA: 5, 0xB0DFC: 6, 0xB0E30: 7, 0xB0E32: 8, 0xB0E34: 9, 0xB0E36: 10, 0xB0E38: 11,
                0xB0E3A: 12, 0xB0E3C: 13, 0xB0E3E: 14, 0xB0E40: 15, 0xB0E48: 16, 0xB0E4A: 17, 0xB0E4C: 18, 0xB0E52: 16, 0xB0E54: 17, 0xB0E58: 19, 0xB0E5A: 20,
                0x1F18: 21}
QUEUES = ["g_fxaaWorkQueueHBuffer", "g_fxaaWorkQueueVBuffer", "g_fxaaIndirectBuffer", "g_smaaMorphologicalWorkQueueHBuffer",
          "g_smaaMorphologicalWorkQueueVBuffer", "g_smaaFilmicWorkQueueBuffer", "g_smaaIndirectBuffer"]
SHADERS_AT = ["1486EFEF8", "1486EFF00", "1486EFF08", "1486EFF10", "1486EFF18", "1486EFF20", "1486EFD38", "1486EFD40", "1486EFD48", "1486EFD50",
              "1486EFD58", "1486EFD60", "1486F0B40", "1486F0B48", "1486F0B50", "1486F0B60", "1486F0B68", "1486F0B70", "1486F0428", "1486F0430",
              "1486F0438", "1486F0440"]
SAMPLERS = (0x542, 0x12, 0x13, 1, 0xA1, 0xA2, 0x2B2)
FLUSH = {"?R_FlushConstantBuffers@@YAXPEAD@Z": on_state("R_FlushConstantBuffers")}


def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def bits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]


def shader_at(name, variant=0):
    return big() + SHADERS + SHADERS_AT.index(name) * 0x200 + 0x10 + variant * 0x38


def world(w, p, results=None, size=None):
    """Everything there is; `size`: of target 17 at every resolution."""
    m = ComModel(SIGS, results, DUMPS)
    m.install(w.m)
    assert (m.new(CTX), m.new(CTX)) == (CONTEXT, OTHER)
    w.u64(syms.va("dx_context"), CONTEXT)
    at = big() + TARGETS
    w.u64(syms.va("gfx_renderTargetState"), at)
    for i in (*range(22), 0x2A, 0x2B):
        for k in range(8):
            parts = at + i * 0xAE0 + k * 0x150
            w.write(parts, struct.pack("<HH", *(size if size and i == 17 else (p.randrange(1, 4097), p.randrange(1, 4097)))))
            w.write(parts + 0x60, struct.pack("<20Q", *[0xAA000000 + i * 0x10000 + k * 0x100 + q for q in range(20)]))
        w.write(at + i * 0xAE0 + 0xA8A, bytes([p.random() < 0.7]))
    for offset, target in VIEW_TARGETS.items():
        w.write(big() + VIEW_AT + offset, struct.pack("<H", target))
    for i, name in enumerate(QUEUES):
        w.write(syms.va(name), struct.pack("<3Q", *[0xBB0000 + i * 0x100 + q for q in range(3)]))
    for i, name in enumerate(SHADERS_AT):
        w.u64(syms.va("unk_" + name), big() + SHADERS + i * 0x200)
        for v in range(3):
            w.u64(shader_at(name, v), m.new("ID3D11Shader"))
    for s in SAMPLERS:
        w.u64(syms.va("dx_samplerStates") + s * 8, 0x510000 + s)
    return m


def state_for(r, **fields):
    device = r.choice([CONTEXT, OTHER])
    fields = {"x1D40": struct.pack("<5I", *[r.randrange(8) for _ in range(5)]), "x80F0": struct.pack("<Q", big() + FRONTEND), **fields}
    return bytes(state_bytes(r, device, **fields)), device


def maybe(r, chance, **fields):
    return fields if r.random() < chance else {}


# ---- anti-aliasing ----------------------------------------------------------------------------------------------
def fxaa_inputs():
    r = random.Random(0x141D64900)
    out = []
    sides = [1, 1920, 0x1000, 0x1001, 0xFFFF]
    for i in range(90):
        size = (sides[i % 5], sides[i // 5 % 5]) if i < 50 else (r.randrange(1, 0x1001), r.randrange(1, 0x1001))
        install, fakes = dvars(r, r_fxaaDebug=r.choice([0, 0, 1]), r_fxaaContrastThreshold=r.randrange(1 << 32), r_fxaaSubpixelRemoval=bits(r.uniform(0, 1)))
        fields = {**maybe(r, .3, x23D0=struct.pack("<H", 0x542)), **maybe(r, .3, x1DD0=struct.pack("<Q", shader_at("1486EFEF8")))}

        def setup(w, install=install, size=size, seed=r.randrange(1 << 30), same=r.random() < .2):
            world(w, random.Random(seed), size=size)
            install(w)
            if same:  # one shader for two passes
                w.u64(syms.va("unk_1486EFF10"), big() + SHADERS + SHADERS_AT.index("1486EFF08") * 0x200)
        out.append({"args": [state_for(r, **fields)[0], big() + VIEW_AT], "setup": setup, "fakes": fakes})
    return out


def edge_inputs():
    r = random.Random(0x141D636C0)
    out = []
    for i in range(60):
        fields = {**maybe(r, .3, x23D0=struct.pack("<H", 0x542)), **maybe(r, .3, x1DD0=struct.pack("<Q", shader_at("1486EFD38")))}

        def setup(w, seed=r.randrange(1 << 30), which=r.randrange(4), same=r.random() < .2):
            world(w, random.Random(seed))
            image = big() + LIGHTS
            w.u64(syms.va("unk_1486EFB20"), image)
            w.u64(image + 0xA8, 0x7E87)
            w.write(syms.va("unk_148C0EF84"), struct.pack("<i", which))
            if same:
                w.u64(syms.va("unk_1486EFD48"), big() + SHADERS + SHADERS_AT.index("1486EFD40") * 0x200)
        out.append({"args": [state_for(r, **fields)[0], big() + VIEW_AT], "setup": setup})
    return out


def group(mu):
    note(mu, "RB_SetRenderTargetCombo", reg(mu, RCX), mem(mu, reg(mu, RDX), 0x2C))


def pixel_views(mu):
    bindings = reg(mu, R9)
    from test_r_startup import stack
    note(mu, "R_SetPixelShaderUAVs", reg(mu, RCX), low(mu, RDX), low(mu, R8), mem(mu, bindings, 9) if bindings else None, stack(mu, 4))


def fade(seconds):
    time = -f32(f32(seconds) * 1000.0)
    return [f32(math.exp(f32(time / d))) for d in (125.0, 600.0)]


def resolve_inputs():
    r = random.Random(0x141D63D80)
    out = []
    for i in range(260):
        technique = i % 8 if i < 64 else r.choice([3, 4, 5, 5])
        frame = i // 8 if i < 64 else r.choice([0, 1, 2, 3, 4, 5, 0xFFFFFFFF, 0xFFFFFFFE, r.randrange(1 << 32)])
        seconds = r.choice([0.0, 1 / 60, 0.1, 5.0, -0.25, r.uniform(0, 0.05)])
        install, fakes = dvars(r, r_smaaQuincunx=r.randrange(2))
        fields = {**maybe(r, .3, x23D0=struct.pack("<H", 0x542)), **maybe(r, .3, x1DD0=struct.pack("<Q", shader_at("1486EFD60"))),
                  **maybe(r, .5, x730=bytes(16))}
        if r.random() < .6:  # the wanted constant, or that but for one part
            constant = [*fade(seconds), 0.0, r.choice([0.0, -0.0])]
            if r.random() < .6:
                constant[r.randrange(4)] = r.choice([float("nan"), 7.0])
            fields["x740"] = struct.pack("<4f", *constant)

        def setup(w, install=install, seed=r.randrange(1 << 30), technique=technique, frame=frame, other=r.randrange(4), seconds=seconds):
            p = random.Random(seed)
            world(w, p)
            install(w)
            w.write(big() + FRONTEND + 0x8A364, struct.pack("<If", frame, seconds))
            w.u64(syms.va("backEndData"), big() + LIGHTS)
            w.write(big() + LIGHTS + 0x8A364, struct.pack("<I", other))
            w.write(big() + VIEW_AT + 0xB0E56, bytes([p.randrange(2)]))
            w.write(big() + VIEW_AT + 0xB0E52, struct.pack("<HH", *p.choice([(16, 17), (17, 16)])))
            for i, name in enumerate(("unk_1486EFD10", "unk_1486EFD18", "unk_1486EFD28")):
                w.u64(syms.va(name), 0x3A70 + i)

        def aa(mu, technique=technique):
            note(mu, "sub_141D634D0")
            return technique

        def swap(mu):  # RB_FxLinearPingPong, as far as its callers can tell
            view, to = reg(mu, RCX), low(mu, RDX) & 0xFFFF
            pair = struct.unpack("<HH", mem(mu, view + 0xB0E52, 4))
            note(mu, "RB_FxLinearPingPong", view, to)
            mu.mem_write(view + 0xB0E52, struct.pack("<HH", pair[0], to) if to else struct.pack("<HH", *pair[::-1]))
        out.append({"args": [state_for(r, **fields)[0], big() + VIEW_AT], "setup": setup,
                    "fakes": {**fakes, "sub_141D634D0": aa, "RB_FxLinearPingPong": swap}})
    return out


# ---- particles --------------------------------------------------------------------------------------------------
SPRITES, SPRITE_SIZE, LMAPS, LMAP_SIZE = "unk_14A025C60", 0x4A0A8, "unk_149F95B40", 0x18030
WORKERS = ["fx_drawWorkerCmd", "fx_draw_shadowingWorkerCmd", "fx_compute_render_sortWorkerCmd"]


def lit_world(w, p, surface, kind):
    """A view's lights, and where the images of its shadows and its scene are."""
    base, view = big(), big() + VIEW_AT
    w.write(view + 0x280, p.randbytes(0x60))
    w.u64(view + 0x3B0, base + LIGHTS)
    w.write(base + LIGHTS + 0x800, p.randbytes(0x200))
    w.u64(view + 0x350, base + OWNERS)
    w.u64(view + 0x358, base + OWNERS + 0x800)
    w.u64(base + OWNERS + 0x820, base + OWNERS + 0x980)
    w.u64(base + OWNERS + 0x980 + 0xA8, 0x5CE4E)
    owner = base + OWNERS + 0x100
    w.u64(base + OWNERS + 0x68, owner)
    w.write(owner, struct.pack("<I", 9 | 2 << 14))
    w.write(owner + 0x60, p.randbytes(0x28))
    w.u64(owner + 0x88, base + OWNERS + 0x300)
    w.write(base + OWNERS + 0x300, p.randbytes(0x40))
    entry = syms.va("unk_15489DFD0") + 9 * 0x38
    w.write(entry, struct.pack("<I", 2))
    w.write(entry + 0x20, struct.pack("<i", kind))
    w.write(syms.va("unk_147C8D6E0"), struct.pack("<2Q", 0xC0D0, 0xC0D1))
    w.write(syms.va("unk_14FB97CE0") + surface * 0x338, p.randbytes(0x338))
    for i, name in enumerate(WORKERS):
        w.u64(syms.va(name), 0x3E0000 + i * 0x1000)


def bound_already(r, slots):
    """Some of the compute shader's buffers and textures as they will be."""
    fields = {}
    for slot, at in slots.items():
        if r.random() < .3:
            fields[f"x{0x31F0 + 6 * 0x200 + slot * 8:X}"] = struct.pack("<Q", at)
    if r.random() < .3:
        fields["x3060"] = struct.pack("<Q", big() + OWNERS + 0x980 + 0xA8)
    return fields


def light_slots():
    lights, owner = big() + LIGHTS, big() + OWNERS + 0x100
    return {12: lights + 0x860, 15: lights + 0x890, 16: lights + 0x8C0, 11: lights + 0x830, 23: owner + 0x60}


def mapping(size, count_at=None):
    """Mapping hands out memory by the buffer, and may be when a count changes; unmapping notes what was written."""
    given = {}

    def mapped(mu):
        buffer = reg(mu, RCX)
        note(mu, "sub_141D7EDA0", buffer, reg(mu, RDX))
        resource = struct.unpack("<Q", mem(mu, buffer, 8))[0]
        given[resource] = big() + MAPPED + len(given) * 0x40000
        if count_at:
            mu.mem_write(count_at[0], struct.pack("<I", count_at[1]))
        return given[resource]

    def unmapped(call):
        if call.arg(0) in given:
            note(call.mu, "written", zlib.crc32(mem(call.mu, given[call.arg(0)], size)))
    return mapped, unmapped, given


def waited(count_at, count):
    """The workers are done, and their results there, only once the last of them has been waited for."""
    def fake(mu):
        note(mu, "wait", reg(mu, RCX))
        if reg(mu, RCX) == 0x3E0010 + (len(count_at) - 1) * 0x1000:
            mu.mem_write(count_at[0], struct.pack("<I", count))
    return fake


def lmap_inputs():
    r = random.Random(0x14156C5B0)
    out = []
    for i in range(90):
        count, frame = r.choice([0, 1, 2, 7, 33, 0x800]), r.randrange(6)
        at = syms.va(LMAPS) + frame * LMAP_SIZE
        grows = r.choice([None, (at + 0x18028, r.choice([0, 1, 40]))]) if count != 0x800 else None
        size = max(count, 40) * 0x30 + 0x100
        mapped, unmapped, given = mapping(size, grows)
        state, _ = state_for(r, **bound_already(r, {**light_slots(), 4: at + 0x18000}), **maybe(r, .3, x1DD0=struct.pack("<Q", shader_at("1486F0B70"))))

        def setup(w, seed=r.randrange(1 << 30), frame=frame, at=at, state=state, unmapped=unmapped, given=given, size=size, kind=r.choice([0, 2, 3, 4])):
            p = random.Random(seed)
            given.clear()
            world(w, p, {(CTX, 0x78): unmapped})
            lit_world(w, p, struct.unpack_from("<I", state, 0x1D40)[0], kind)
            w.write(big() + VIEW_AT + 0x3BC, struct.pack("<I", frame))
            w.write(big() + VIEW_AT + 0x28C, bytes([p.randrange(2)]))
            w.write(big() + MAPPED, bytes(size))
            w.write(at, p.randbytes(0x1000))
            w.write(at + 0x17F00, p.randbytes(0x100))
            w.write(at + 0x18000, struct.pack("<3Q", 0xDD10, 0xDD11, 0xDD12))
            w.write(at + 0x18028, struct.pack("<I", 0x77))
        out.append({"args": [state, big() + VIEW_AT], "setup": setup,
                    "fakes": {"sub_141D7EDA0": mapped, "jqFlush": waited([at + 0x18028, 0], count)}})
    return out


def with_unsigned(fakes):
    return {**fakes, "Dvar_GetUnsignedInt": fakes["Dvar_GetInt"]}


def sprite_inputs():
    r = random.Random(0x14156CD10)
    out = []
    for i in range(130):
        count, frame = r.choice([0, 1, 2, 31, 32, 33, 64, 100]) if i else 0x800, r.randrange(6)
        at = syms.va(SPRITES) + frame * SPRITE_SIZE
        size = count * 0x40 + 0x100
        mapped, unmapped, given = mapping(size)
        install, fakes = dvars(r, fx_compute_sprites_debug_draw=i % 6 if i < 120 else 0xFFFFFFFF, fx_compute_sprites_show_lmap=i // 6 % 2,
                               fx_compute_sprites_shadow=r.randrange(2))
        buffers = {1: at + 0x48000, 2: at + 0x48028, 3: at + 0x48078, 10: at + 0x48000}
        state, _ = state_for(r, **bound_already(r, {**light_slots(), **buffers}), x2300=struct.pack("<II", *[r.choice([0, 1, 31, 32, 33, 1920, 0xFFFFFFF0]) for _ in "wh"]),
                             **maybe(r, .3, x23D0=struct.pack("<HH", 0xA2, 0xA1)), **maybe(r, .3, x1DD0=struct.pack("<Q", shader_at("1486F0B50", r.randrange(2)))))

        def setup(w, install=install, seed=r.randrange(1 << 30), frame=frame, at=at, state=state, unmapped=unmapped, given=given, size=size, kind=r.choice([0, 2, 3, 4]),
                  same=r.random() < .2, count=count):
            p = random.Random(seed)
            given.clear()
            world(w, p, {(CTX, 0x78): unmapped})
            lit_world(w, p, struct.unpack_from("<I", state, 0x1D40)[0], kind)
            install(w)
            if same:
                w.u64(syms.va("unk_1486F0B48"), big() + SHADERS + SHADERS_AT.index("1486F0B60") * 0x200)
                w.u64(syms.va("unk_1486F0B40"), big() + SHADERS + SHADERS_AT.index("1486F0B60") * 0x200)
            w.write(big() + VIEW_AT + 0x3B8, struct.pack("<I", frame))
            for k in range(3):
                w.write(big() + MAPPED + k * 0x40000, bytes(size))
            for part, size in ((0, 0x20), (0x10000, 0x40), (0x30000, 0x30)):
                w.write(at + part, p.randbytes(size * 48))
                w.write(at + part + size * 0x7FF, p.randbytes(size))
            w.write(at + 0x48000, struct.pack("<20Q", *range(0xDD00, 0xDD14)))
            w.write(at + 0x480A0, struct.pack(f"<{count}I", *[p.choice([p.randrange(48), 0x7FF]) for _ in range(count)]))
            w.write(at + 0x4A0A0, struct.pack("<I", 3))
        out.append({"args": [state, big() + VIEW_AT], "setup": setup,
                    "fakes": {**with_unsigned(fakes), "sub_141D7EDA0": mapped, "jqFlush": waited([at + 0x4A0A0, 0, 0], count)}})
    return out


def oit_inputs():
    r = random.Random(0x141DC80B0)
    out = []
    for i in range(160):
        behind, amount = r.choice([[1, 0, 0], [0, 0, 0], [1, 1, 0], [1, 0, 1], [0, 1, 1]]), r.choice([0.0, 0.5, float("nan"), -0.0, 2.0])
        install, fakes = dvars(r, fx_compute_sprites_debug_draw=r.choice([0, 1, 2, 3, 0xFFFFFFFF]), fx_compute_sprites_show_lmap=r.randrange(2),
                               fx_compute_sprites_shadow=r.randrange(2), unk_1486BF190=r.choice([0, 0, 1, 2, 0xFFFFFFFF]), r_fx_backlighting_amount=bits(amount))
        fields = {"x2308": bytes([r.choice([0, 1, 200])]), **maybe(r, .3, x23D0=struct.pack("<HH", 0x13, 1)),
                  **maybe(r, .3, x1DD0=struct.pack("<Q", shader_at("1486F0428", r.randrange(2))))}
        if r.random() < .7:
            constant = [amount, 0.0 if behind == [1, 0, 0] else 1.0, 0.0, 0.0]
            if r.random() < .5:
                constant[r.randrange(4)] = r.choice([float("nan"), 7.0])
            fields["x730"] = struct.pack("<4f", *constant)

        def setup(w, install=install, seed=r.randrange(1 << 30), behind=behind, vendor=r.randrange(4), nvapi=r.randrange(2), amd=r.randrange(2)):
            p = random.Random(seed)
            m = world(w, p)
            install(w)
            view, settings = big() + VIEW_AT, big() + SETTINGS
            w.write(view + 0x2C0, p.randbytes(0x20))
            w.write(view + 0x28C, bytes([p.randrange(2)]))
            w.u64(view + 0x400, settings)
            for offset, value in zip((0x207C, 0x6230, 0x2084), behind):
                w.write(settings + offset, bytes([value * p.choice([1, 255])]))
            w.write(syms.va("dx_vendor"), struct.pack("<i", vendor))
            w.write(syms.va("dx_nvapiInitialized"), bytes([nvapi]))
            w.u64(syms.va("unk_1486F0E68"), m.new("IUnknown") if amd else 0)
            w.u64(syms.va("dx_device"), 0xD1CE)
            w.u64(syms.va("unk_15465FC80") + 0x108, 0x15ED)
        out.append({"args": [state_for(r, **fields)[0], big() + VIEW_AT], "setup": setup, "fakes": with_unsigned(fakes)})
    return out


BASE = {**without("R_SetBuffer", "R_SetShaderTexture"), **FLUSH, "R_SetGameTime": view_time("R_SetGameTime", True),
        "R_SetSubpixelOffset": view_time("R_SetSubpixelOffset", False), "sub_141DC7F90": on_state("sub_141DC7F90"), "sub_141DEE880": on_state("sub_141DEE880"),
        "R_SetPixelShaderUAVs": pixel_views}
CASES = [
    {"symbol": "?RB_FxFXAA@@YAXPEADPEBD@Z", "ret": "void", "inputs": fxaa_inputs(), "fakes": BASE},
    {"symbol": "?sub_141D636C0@@YA_NPEADPEBD@Z", "ret": "char", "inputs": edge_inputs(), "fakes": {**BASE, "sub_141DF2D80": noted("sub_141DF2D80", "q", "i", "q")}},
    {"symbol": "?sub_141D63D80@@YAXPEAD0@Z", "ret": "void", "inputs": resolve_inputs(), "fakes": {
        **BASE, "RB_SetRenderTargetCombo": group, "RB_ClearRenderTargetForMultiGpu": on_state("RB_ClearRenderTargetForMultiGpu", "h"),
        "sub_141D50790": on_state("sub_141D50790", "q", "h")}},
    {"symbol": "?FxComputeRender_DispatchLmapGen@@YAXPEADPEBD@Z", "ret": "void", "inputs": lmap_inputs(), "fakes": BASE},
    {"symbol": "?FxComputeRender_Dispatch@@YAXPEADPEBD@Z", "ret": "void", "inputs": sprite_inputs(), "fakes": {
        **BASE, "sub_14156DE70": on_state("sub_14156DE70")}},
    {"symbol": "?R_OIT_Apply@@YAXPEADPEBD@Z", "ret": "void", "inputs": oit_inputs(), "fakes": {
        **BASE, "?FxComputeRender_Dispatch@@YAXPEADPEBD@Z": on_state("FxComputeRender_Dispatch", "q"),
        "sub_141D457F0": on_state("sub_141D457F0", "h", "b", "h", "b"), "sub_141DEEC00": on_state("sub_141DEEC00", "h"),
        "NvAPI_D3D11_EndUAVOverlap": noted("end overlap", "q")}},
]
