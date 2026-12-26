"""Hand-written cases for drawing a scene (gfx_d3d/rb_draw3d.cpp) and the volumetric lights in it.

Direct3D is model COM objects (com.py); every other callee is a recorder that notes its arguments and a checksum of the state it is
given, so everything written to the state before a call is compared there and not only at the end.

- RB_StandardDrawCommands: for the screen and into an image; other views with the same number, or not, into images or not; no 2D for images
  and up to three, the image not usable; the counts of each upload under and over their most, and negative; volumetric lights and the last
  buffer there or not; each target with a second copy; what to clear with, or not to; both orders of the draw lists; lists with nothing in
  them and negative counts; the index buffer bound or not; the image copied to another of its size and format or not, with something to call
  after or not; the debug view of the targets; the rectangle put back or kept.
- RB_RenderVolumetricLights: every kind of light, each mode, with OIT and without, something left in tess or not.
- RB_PrepareVolumetricLightingData, RB_RenderDownsampledDepthForVolumetricsAfterOIT, RB_ApplyVolumetricLights: each way they return early;
  targets of one size and of several; samplers set already or not; a shader that is set already; the shadow map's image gone or not.
"""
import random
import struct
import zlib

import syms
from com import ComModel
from test_r_cmdbuf import big, low, note, reg
from test_r_device_layer import lock_fakes
from test_r_startup import mem, noted, stack
from test_rb_2d import CONTEXT, CTX, OTHER, R8, R9, RCX, RDX, TESS_INDEX_COUNT, state_bytes, tess_counts
from unicorn.x86_const import UC_X86_REG_XMM0, UC_X86_REG_XMM2, UC_X86_REG_XMM3

SIGS = {(CTX, 0x220): "iipp", (CTX, 0x228): "ppi", (CTX, 0x230): "iip", (CTX, 0x168): "ip", (CTX, 0x98): "pii", (CTX, 0x218): "iip"}
DUMPS = {(CTX, 0x220): {2: 8}, (CTX, 0x230): {2: 8}, (CTX, 0x218): {2: 8}, (CTX, 0x168): {1: 16}}
VIEW_SIZE = 0xD5F60
# in big(): the frontend's data, the view, others, and what they point at
DATA, VIEW, VIEWS, THINGS, TARGETS = 0, 0x100000, 0x200000, 0x500000, 0x600000
LIGHTS, FRAME_LIGHTS, LISTS, IMAGES, SHADERS, OWNERS = (THINGS + i * 0x4000 for i in range(6))
SETUP = [(0x400, 0x2400), (0x2FF0, 0x3E80), (0x4000, 0x4140), (0x8100, 0x8110)]  # the state's fields the callees read


def checksum(mu, state):
    return tuple(zlib.crc32(mem(mu, state + a, b - a)) for a, b in SETUP)


def on_state(name, *which, returns=None):
    """A recorder whose first argument is the state."""
    inner = noted(name, "q", *which)

    def fake(mu):
        inner(mu)
        note(mu, "state", checksum(mu, reg(mu, RCX)))
        return returns(mu) if returns else None
    return fake


def xmm(mu, r):
    return reg(mu, r) & 0xFFFFFFFF


def clear(mu):
    note(mu, "clear", reg(mu, RCX), low(mu, RDX) & 0xFF, mem(mu, reg(mu, R8), 16), xmm(mu, UC_X86_REG_XMM3), stack(mu, 4) & 0xFF, stack(mu, 5))
    note(mu, "state", checksum(mu, reg(mu, RCX)))


def tex_triangle(mu):
    note(mu, "sub_141D50930", reg(mu, RCX), reg(mu, RDX), low(mu, R8) & 0xFFFF, xmm(mu, UC_X86_REG_XMM3), *[stack(mu, i) & 0xFFFFFFFF for i in (4, 5, 6)],
         checksum(mu, reg(mu, RCX)))


def end_tess(mu):
    note(mu, "RB_EndTessSurface", tess_counts(mu), checksum(mu, reg(mu, RCX)))


def light_constants(mu):  # its second argument is whatever the register holds
    note(mu, "RB_VolumetricLightSetConstants", reg(mu, RCX), reg(mu, R8), low(mu, R9) & 0xFFFF, stack(mu, 4) & 0xFFFF, checksum(mu, reg(mu, RCX)))


def dvars(r, **fixed):
    """Dvars by the variable that points at them: a pointer into big()'s end, its value from `fixed` or 0/1."""
    values = {}

    def value(mu, kind):
        at = reg(mu, RCX)
        note(mu, kind, at)
        return values[at]

    def get_float(mu):
        mu.reg_write(UC_X86_REG_XMM0, value(mu, "float"))

    def install(w):
        for i, (name, v) in enumerate(fixed.items()):
            w.u64(syms.va(name), 0x620000000000 + i)
            values[0x620000000000 + i] = v
    return install, {"Dvar_GetBool": lambda mu: value(mu, "bool"), "Dvar_GetInt": lambda mu: value(mu, "int"), "Dvar_GetFloat": get_float}


def world(w):
    m = ComModel(SIGS, None, DUMPS)
    m.install(w.m)
    assert (m.new(CTX), m.new(CTX)) == (CONTEXT, OTHER)
    w.u64(syms.va("dx_context"), CONTEXT)
    return m


def targets(w, r):
    """Every target's sizes, whether it has several, and its views, each different."""
    at = big() + TARGETS
    w.u64(syms.va("gfx_renderTargetState"), at)
    for i in TARGET_IDS:
        for k in range(8):
            w.write(at + i * 0xAE0 + k * 0x150, struct.pack("<HH", r.randrange(1, 4096), r.randrange(1, 4096)))
            w.write(at + i * 0xAE0 + k * 0x150 + 0xB0, struct.pack("<8Q", *[0xAA0000 + i * 0x1000 + k * 0x100 + p for p in range(8)]))
        w.write(at + i * 0xAE0 + 0xA8A, bytes([r.random() < 0.7]))


VIEW_TARGETS = {0xB0DAC: 1, 0xB0DB0: 2, 0xB0DB2: 3, 0xB0DBA: 5, 0xB0DD4: 6, 0xB0DDC: 7, 0xB0DFC: 8, 0xB0E66: 9}
TARGET_IDS = [0, *VIEW_TARGETS.values(), 0x16, 0x17, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B]
SHADERS_AT = ["unk_1486F0BD8", "unk_1486F0BE0", "unk_1486F0BE8", "unk_1486F0BF0", "unk_1486F0C00", "unk_1486F0C08", "unk_1486F0C10"]
MATERIALS = ["unk_1486EFDC0", "unk_1486EFE70", "unk_1486F0BA0", "unk_1486F0BA8", "unk_1486F0BB0", "unk_1486F0B98", "unk_1486F0BB8", "unk_1486EFA90", "unk_1486EFA88"]


def view(w, r, at, *, to_image, oit, lights, kinds, count, **more):
    """A view with random bytes where it is read, then the fields that matter."""
    for a, b in ((0x280, 0x3C0), (0x1410, 0x1440), (0xB0DA0, 0xB0E78), (0xB24C8, 0xB24F0), (0xB2620, 0xB2680), (0xB26F0, 0xB2700)):
        w.write(at + a, r.randbytes(b - a))
    for offset, target in VIEW_TARGETS.items():
        w.write(at + offset, struct.pack("<H", target))
    w.write(at + 0xB24C8, bytes([to_image]))
    w.write(at + 0xB2674, bytes([oit]))
    w.write(at + 0x2D4, bytes([r.randrange(8)]))
    base = big()
    w.u64(at + 0xB26F8, base + LIGHTS if lights else 0)
    w.write(base + LIGHTS, r.randbytes(0x30) + struct.pack("<iI", count, kinds))
    w.u64(at + 0x3B0, base + FRAME_LIGHTS)
    w.u64(base + FRAME_LIGHTS, base + FRAME_LIGHTS + 0x2000)
    w.write(base + FRAME_LIGHTS + 0x2374, struct.pack("<II", r.randrange(4096), r.randrange(4096)))
    w.u64(at + 0x350, base + OWNERS)
    w.u64(at + 0x358, base + OWNERS + 0x800)
    for offset, data in more.items():
        w.write(at + int(offset[1:], 16), data)


def shaders(w, r, m, same):
    from com import KINDS
    assert "ID3D11Shader" in KINDS
    for i, name in enumerate(SHADERS_AT):
        at = big() + SHADERS + i * 0x200
        w.u64(syms.va(name), at)
        for v in range(8):
            w.u64(at + 0x10 + v * 0x38, m.new("ID3D11Shader"))
    if same:  # one shader for two passes
        w.u64(syms.va("unk_1486F0C08"), big() + SHADERS + 3 * 0x200)
        w.u64(syms.va("unk_1486F0C10"), big() + SHADERS + 3 * 0x200)
    for name in MATERIALS:
        w.u64(syms.va(name), r.randrange(1 << 40))
    w.u64(syms.va("dx_samplerStates") + 0xA1 * 8, 0x51A1)
    w.u64(syms.va("dx_samplerStates") + 0xA2 * 8, 0x51A2)


def state_for(r, surface):
    device = r.choice([CONTEXT, CONTEXT, OTHER])
    fields = {"x1D40": struct.pack("<I", surface), "x8104": bytes([r.random() < 0.6]), "x2308": bytes([r.random() < 0.6]),
              "x40C0": struct.pack("<Q", r.choice([0, 0x1234]))}
    if r.random() < 0.3:
        fields["x23D0"] = struct.pack("<H", 0xA1)
    if r.random() < 0.3:
        fields["x23D8"] = struct.pack("<H", 0xA2)
    return bytes(state_bytes(r, device, **fields))


FAKES = {
    **lock_fakes(), "?RB_SetRenderTarget@@YAXPEADG@Z": on_state("RB_SetRenderTarget", "h"), "RB_Set2D": on_state("RB_Set2D"), "R_Set3D": on_state("R_Set3D"),
    "?R_ClearScreenInternal@@YAXPEADEPEBMMEPEBH@Z": clear, "?RB_SetForwardLightingConstants@@YAXPEADPEBD@Z": on_state("RB_SetForwardLightingConstants", "q"),
    "RB_VolumetricLightSetConstants": light_constants, "sub_141D50930": tex_triangle, "?RB_EndTessSurface@@YAXPEAD@Z": end_tess,
    "?sub_141DF1770@@YAXPEAD0PEAX@Z": on_state("sub_141DF1770", "q", "q"), "?sub_141D4A500@@YAXG@Z": noted("sub_141D4A500", "h"),
    "R_SetupComputeShaderArgs": on_state("R_SetupComputeShaderArgs"), "?sub_141DED7F0@@YAXPEADIII@Z": on_state("sub_141DED7F0", "i", "i", "i"),
    "?R_DispatchComputeShader@@YAXPEADIII@Z": on_state("R_DispatchComputeShader", "i", "i", "i"),
    "?sub_141DEE0A0@@YAXPEADGE@Z": on_state("sub_141DEE0A0", "h", "b"),
    "?R_SetBuffer@@YAXPEADW4MaterialShaderType@@IPEBX@Z": on_state("R_SetBuffer", "i", "i", "q"),
    "?R_SetShaderTexture@@YAXPEADW4MaterialShaderType@@IPEBX@Z": on_state("R_SetShaderTexture", "i", "i", "q"),
    "?R_SetConstantBuffer@@YAXPEADIPEBX@Z": on_state("R_SetConstantBuffer", "i", "q"),
    "?R_FlushViewportAndScissorUnconditional@@YAXPEAD@Z": on_state("R_FlushViewportAndScissorUnconditional"),
    "?RB_RenderDownsampledDepthForVolumetricsAfterOIT@@YAXPEAD0PEBD@Z": on_state("RB_RenderDownsampledDepthForVolumetricsAfterOIT", "q", "q"),
    "?RB_RenderVolumetricLights@@YAXPEADPEBD1E@Z": on_state("RB_RenderVolumetricLights", "q", "q", "b"),
    "?RB_ApplyVolumetricLights@@YAXPEAD0PEBD@Z": on_state("RB_ApplyVolumetricLights", "q", "q"),
}


def without(*names):
    return {k: v for k, v in FAKES.items() if not any(n + "@@" in k for n in names)}


def light_inputs(seed, fourth=None):
    """The volumetric light functions: (state, data, view), and a mode for one of them."""
    r = random.Random(seed)
    out = []
    for i in range(160):
        sure = r.random() < 0.75  # nothing in its way
        d = {"unk_1486BF7A8": 1 if sure else r.randrange(2), "unk_1486BF7B0": r.randrange(2), "unk_1486BF790": r.choice([0, 0, 1, 2, 3, 0xFFFFFFFF]),
             "unk_1486BF7D8": r.randrange(2), "unk_1486BF780": r.randrange(2), **{n: struct.unpack("<I", struct.pack("<f", r.uniform(-9, 9)))[0]
                                                                                  for n in ("unk_1486BF758", "unk_1486BF768", "unk_1486BF7C8")}}
        install, dvar_fakes = dvars(r, **d)
        surface, pick = r.randrange(8), r.randrange(1 << 30)
        shape = dict(to_image=0 if sure else r.randrange(2), oit=r.random() < 0.8 if sure else r.randrange(2), lights=sure or r.random() < 0.6,
                     kinds=r.choice([1, 2, 4, 6, 7, 16, 0, 0xFFFFFFFF, r.randrange(32), r.randrange(32)]), count=r.randrange(1, 9) if sure else r.choice([0, 1, -1]),
                     xB2634=struct.pack("<I", r.choice([0, 0, 0x10000, 0x20000, 0x40000, 0xFFFCFFFF])),
                     xB2664=struct.pack("<f", r.choice([0.0, -0.0, -1.0, 5.0, 1e-30, float("nan")])))
        if fourth:
            shape["lights"] = True  # its caller has looked

        def setup(w, install=install, surface=surface, pick=pick, shape=shape, tess=r.choice([0, 0, 6]), same=r.random() < 0.2, handle=r.randrange(1 << 18),
                  gone=r.random() < 0.3, kind=r.choice([0, 2, 3, 4, -1])):
            p, base = random.Random(pick), big()
            m = world(w)
            install(w)
            targets(w, p)
            shaders(w, p, m, same)
            view(w, p, base + VIEW, **shape)
            w.write(syms.va("tess") + TESS_INDEX_COUNT, struct.pack("<ii", tess, 4))
            w.write(syms.va("unk_14A4FE020") + surface * 0xB48, p.randbytes(0xB48))
            w.write(syms.va("unk_14FEB3190") + surface * 0x110, p.randbytes(0x110))
            # the shadow map: through a handle into the image pool, by its generation
            owner = base + OWNERS + 0x100
            w.u64(base + OWNERS + 0x68, owner)
            w.write(owner, struct.pack("<I", handle))
            w.u64(owner + 0x88, base + OWNERS + 0x300)
            entry = syms.va("unk_15489DFD0") + (handle & 0x3FFF) * 0x38
            w.write(entry, struct.pack("<I", handle >> 14))
            w.write(entry + 0x20, struct.pack("<i", kind))
            w.u64(base + OWNERS + 0x820, base + OWNERS + 0x900)

        args = [state_for(r, surface), big() + DATA, big() + VIEW]
        if fourth:
            args.append(r.choice([0, 1, 1, 0xFF]))
        out.append({"args": args, "setup": setup, "fakes": dvar_fakes})
    return out


# ---- a scene ----------------------------------------------------------------------------------------------------
def list_counts(mu):
    k = stack(mu, 7) & 0xFFFFFFFF
    note(mu, "list", reg(mu, RCX), reg(mu, RDX), reg(mu, R8), low(mu, R9) & 0xFF, stack(mu, 5), k, checksum(mu, reg(mu, RCX)))
    return struct.unpack("<I", mem(mu, big() + LISTS + 0x1000 + k * 4, 4))[0]


def clear_with(mu):
    mu.mem_write(reg(mu, RCX), struct.pack("<4f", 0.25, 0.5, 0.75, 1.0))
    note(mu, "R_GetClearColor")
    return mem(mu, big() + LISTS + 0x1100, 1)[0]


def set_image(mu):
    note(mu, "RB_SetImageRenderTarget", reg(mu, RCX), reg(mu, RDX), checksum(mu, reg(mu, RCX)))
    return 0 if reg(mu, RDX) == 0x7700 else 1


def view_time(name, at):
    def fake(mu):
        note(mu, name, reg(mu, RCX), low(mu, RDX) & 0xFF, xmm(mu, UC_X86_REG_XMM2) if at else None, checksum(mu, reg(mu, RCX)))
    return fake


def viewport(mu):
    note(mu, "sub_141D4A790", reg(mu, RCX), mem(mu, reg(mu, RDX), 16), xmm(mu, UC_X86_REG_XMM2), xmm(mu, UC_X86_REG_XMM3))


def moves_rect(mu):  # what is drawn may change the view's rectangle
    mu.mem_write(reg(mu, RDX) + 0x290, struct.pack("<4i", 7, 8, 9, 10))
    note(mu, "RB_PostFxChain", reg(mu, RCX), checksum(mu, reg(mu, RCX)))


def resolved_buffer(mu):
    return big() + OWNERS + 0x700


SCENE_FAKES = {
    **{k: v for k, v in without("sub_141DED7F0").items()},
    "?sub_141D7EC90@@YAXPEAUGfxBuffer@@PEBXI@Z": noted("sub_141D7EC90", "q", "q", "i"), "?RB_SetImageRenderTarget@@YA_NPEADPEBD@Z": set_image,
    "?RB_ClearRenderTargetForMultiGpu@@YAXPEADG@Z": on_state("RB_ClearRenderTargetForMultiGpu", "h"),
    "?sub_141D457F0@@YAXPEADGEGE@Z": on_state("sub_141D457F0", "h", "b", "h", "b"), "?sub_141D4A790@@YAXPEAXPEBHMM@Z": viewport,
    "?sub_141E0A690@@YAXPEADPEBD1HG@Z": on_state("sub_141E0A690", "q", "q", "i", "h"), "sub_141D59AE0": on_state("sub_141D59AE0", "q", "i"),
    "sub_141D50790": on_state("sub_141D50790", "q", "h"), "RB_DrawCommandBuffer": list_counts, "R_GetClearColor": clear_with,
    "sub_141DEE880": on_state("sub_141DEE880"), "sub_141DEE310": on_state("sub_141DEE310"),
    "sub_141D4D750": on_state("sub_141D4D750", "q", "q"), "RB_GpuCullLights": on_state("RB_GpuCullLights", "q"), "R_SetGameTime": view_time("R_SetGameTime", True),
    "R_SetSubpixelOffset": view_time("R_SetSubpixelOffset", False), "RB_DrawDepthPrepassCommandBuffer": on_state("RB_DrawDepthPrepassCommandBuffer", "q", "i"), "RB_DeferredLighting": on_state("RB_DeferredLighting", "q", "q"),
    "RB_SSSBlur": on_state("RB_SSSBlur", "q", "q"), "FxComputeRender_DispatchLmapGen": on_state("FxComputeRender_DispatchLmapGen", "q"), "sub_141D4DCA0": on_state("sub_141D4DCA0", "q", "q"),
    "sub_141D4D3C0": on_state("sub_141D4D3C0", "q", "q"), "RB_PostFxFromTable": on_state("RB_PostFxFromTable", "q", "i"), "sub_141D4B0A0": on_state("sub_141D4B0A0", "q"),
    "RB_EndSceneRendering": on_state("RB_EndSceneRendering", "q", "q"), "RB_PostFxChain": moves_rect, "sub_141D4DAB0": on_state("sub_141D4DAB0", "q", "h"),
    "sub_141D6DD20": on_state("sub_141D6DD20", "q", returns=lambda mu: 0xABCD0029), "sub_141D6DDB0": on_state("sub_141D6DDB0", "q", returns=resolved_buffer),
    "RB_FullScreenFilter": on_state("RB_FullScreenFilter", "q"), "R_Resolve": on_state("R_Resolve", "i", "i", "q", "b", "b"), "sub_14238C5E0": noted("done", "q"),
}


def scene_inputs():
    r = random.Random(0x141D4E220)
    out = []
    for i in range(260):
        d = {"r_asyncCompute": r.randrange(2), "unk_1486BF5A8": r.randrange(2), "unk_1486BF850": r.randrange(2)}
        install, dvar_fakes = dvars(r, **d)
        surface, pick = r.randrange(8), r.randrange(1 << 30)
        to_image = r.random() < 0.45
        shape = dict(to_image=to_image, oit=r.randrange(2), lights=r.randrange(2), kinds=0, count=r.choice([0, 1, 40, -1]))

        def setup(w, install=install, pick=pick, shape=shape):
            p, base = random.Random(pick), big()
            m = world(w)
            install(w)
            targets(w, p)
            shaders(w, p, m, False)
            at = base + VIEW
            view(w, p, at, **shape)
            w.u64(at + 0x1428, base + LISTS)
            w.write(at + 0x398, struct.pack("<i", p.randrange(3)))
            w.write(at + 0x28C, bytes([p.randrange(2)]))
            w.write(at + 0x3A4, struct.pack("<i", p.choice([0, 0, 1, -1])))
            w.write(at + 0xB0DD4, struct.pack("<H", p.choice([6, 6, 0x16, 0x17])))
            for flag in (0xB2624, 0xB262C, 0xB262D, 0xB262E):
                w.write(at + flag, bytes([p.randrange(2)]))
            w.write(base + LISTS + 0x1C8, struct.pack("<i", p.choice([0, 1, -1])))
            w.write(base + LISTS + 0x1000, struct.pack("<32i", *[p.choice([0, 0, 0, 1, 5, -1, 0x7FFFFFFF]) for _ in range(32)]))
            w.write(base + LISTS + 0x1100, bytes([p.randrange(2)]))
            w.write(syms.va("unk_1486F0DA7"), bytes([p.random() < 0.7]))
            w.write(syms.va("word_1486F0DA4"), struct.pack("<H", 0x2A))
            # the other views
            data = base + DATA
            views = p.randrange(4)
            w.write(data + 0xF656C, struct.pack("<I", views))
            w.u64(data + 0xF6570, base + VIEWS)
            for k in range(views):
                w.write(base + VIEWS + k * VIEW_SIZE + 0x398, struct.pack("<i", p.randrange(3)))
                w.write(base + VIEWS + k * VIEW_SIZE + 0xB24C8, bytes([p.randrange(2)]))
            # what is uploaded
            w.write(data + 0xF9528, p.randbytes(0xA0))
            w.write(data + 0xF9610, p.randbytes(0x10))
            w.write(data + 0x96370, p.randbytes(0x18))
            for count, most in ((0xF9550, 0x100), (0xF9538, 0x100), (0xF9570, 0x100), (0xF9588, 0x800), (0x96374, 0x800)):
                w.write(data + count, struct.pack("<i", p.choice([0, 1, most - 1, most, most + 1, 0x7FFFFFFF, -1, p.randrange(most)])))
            last = p.randrange(4)
            w.u64(data + 0x8A350, base + OWNERS + 0x600 if last else 0)
            w.u64(data + 0x8A358, 0x9990 if last != 1 else 0)
            w.write(base + OWNERS + 0x600, p.randbytes(0x28))
            w.write(data + 0xF9650, p.randbytes(0x100))  # the counters, and what is on either side
            # 2D that goes to images
            images = p.randrange(4)
            w.write(data + 0xF9360, struct.pack("<3Q", 0x6600, 0x6610, 0x6620))
            w.write(data + 0xF93E0, struct.pack("<3Q", *[p.choice([0x7700, 0x7710, 0x7720]) for _ in range(3)]))
            w.write(data + 0xF9460, struct.pack("<I", images))
            # the image the view is for, and the one it is copied to
            first = p.randbytes(0x108)
            second = p.choice([first, first, p.randbytes(0x108)])
            w.write(base + IMAGES, first)
            w.write(base + IMAGES + 0x200, second)
            for image in (0, 0x200):
                w.write(base + IMAGES + image + IMAGE_FORMAT, struct.pack("<I", p.choice([0x1C, 0x1C, 0x18, 0xA])))
                if p.random() < 0.5:
                    w.write(base + IMAGES + image + IMAGE_WIDTH, struct.pack("<HH", p.choice([64, 128]), p.choice([64, 128])))
            w.u64(at + 0xB24D8, base + IMAGES if p.random() < 0.85 else 0)
            w.u64(at + 0xB24E0, base + IMAGES + 0x200 if p.random() < 0.75 else 0)
            w.u64(at + 0xB24E8, syms.va("sub_14238C5E0") if p.random() < 0.6 else 0)

        out.append({"args": [state_for(r, surface), big() + DATA, big() + VIEW], "setup": setup, "fakes": dvar_fakes})
    return out


IMAGE_FORMAT, IMAGE_WIDTH = 0xF0, 0xC4

CASES = [
    {"symbol": "?RB_RenderVolumetricLights@@YAXPEADPEBD1E@Z", "ret": "void", "inputs": light_inputs(0x141D4BB60, True), "fakes": without("RB_RenderVolumetricLights")},
    {"symbol": "?RB_RenderDownsampledDepthForVolumetricsAfterOIT@@YAXPEAD0PEBD@Z", "ret": "void", "inputs": light_inputs(0x141D4C090),
     "fakes": without("RB_RenderDownsampledDepthForVolumetricsAfterOIT")},
    {"symbol": "?RB_PrepareVolumetricLightingData@@YAXPEAD0PEBD@Z", "ret": "void", "inputs": light_inputs(0x141D4C3F0),
     "fakes": without("R_SetBuffer", "R_SetShaderTexture", "R_SetConstantBuffer")},
    {"symbol": "?RB_ApplyVolumetricLights@@YAXPEAD0PEBD@Z", "ret": "void", "inputs": light_inputs(0x141D4CED0), "fakes": without("RB_ApplyVolumetricLights")},
    {"symbol": "?RB_StandardDrawCommands@@YAXPEAD00@Z", "ret": "void", "inputs": scene_inputs(), "fakes": SCENE_FAKES},
]
