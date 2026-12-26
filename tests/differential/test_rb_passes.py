"""Hand-written cases for single compute passes (gfx_d3d/rb_postfx.cpp, rb_sunshadow.cpp) and what the workers record (r_workercmds.cpp).

Direct3D is model COM objects; other callees note their arguments and a checksum of the state (test_rb_draw3d.py).

- sub_141D62430: into an image or not, each view; adapting or not; one GPU and several, of each maker; a view that is of nothing.
- RB_SetDeferredLightingConstants: everything bound already or not; the shadow map's image of either kind.
- RB_GpuCullLights: no lights, probes or decals and up to more than 32 bits hold once rounded; each maker's driver there or not.
- sub_141D6FB00: counts from 0 up that divide evenly or not; the buffer bound already.
- RB_SunShadowCacheUpdate: no tiles to copy, some, a negative count; none to clear; no quads; the shader set already; the depth range as
  wanted or not; the walk over the tiles changing what it was given.
- R_DrawDepthCmd: every kind of command buffer there is, and all the numbers between them.
- R_DrawLitCmd: every draw list and one past them; one part, several, the last; fewer draws than parts.
  Both: the game's own context or a worker's; a state that is a worker's or not when it is let go of.
"""
import random
import struct

import syms
from test_r_cmdbuf import big, low, note, reg
from test_r_device_layer import lock_fakes
from test_r_startup import mem, noted, place, stack
from test_rb_2d import CONTEXT, CTX, OTHER, R8, R9, RCX, RDX, RES, VIEW, state_bytes
from test_rb_draw3d import FAKES, OWNERS, SHADERS, TARGETS, checksum, on_state, targets, view_time, without
from com import ComModel
from unicorn.x86_const import UC_X86_REG_XMM2, UC_X86_REG_XMM3

SIGS = {(CTX, 0x220): "iipp", (CTX, 0x228): "ppi", (CTX, 0x230): "iip", (CTX, 0x218): "iip", (CTX, 0x148): "iii", (CTX, 0x390): "ip",
        (VIEW, 0x38): "p", (RES, 0x10): "", ("IUnknown", 0x18): "", ("IUnknown", 0x20): ""}
DUMPS = {(CTX, 0x220): {2: 8}, (CTX, 0x230): {2: 8}, (CTX, 0x218): {2: 8}}
VIEW_AT, LIGHTS, CACHE, SETTINGS = 0x100000, 0x500000, 0x510000, 0x520000


def world(w, results=None):
    m = ComModel(SIGS, results, DUMPS)
    m.install(w.m)
    assert (m.new(CTX), m.new(CTX)) == (CONTEXT, OTHER)
    w.u64(syms.va("dx_context"), CONTEXT)
    return m


def shader(w, m, name, at):
    w.u64(syms.va(name), big() + SHADERS + at)
    w.u64(big() + SHADERS + at + 0x10, m.new("ID3D11Shader"))


def state_for(r, surface, **fields):
    return bytes(state_bytes(r, r.choice([CONTEXT, OTHER]), x1D40=struct.pack("<I", surface), **fields))


# ---- exposure ---------------------------------------------------------------------------------------------------
def handle(mu):
    note(mu, "handle", reg(mu, RCX), reg(mu, RDX))
    mu.mem_write(reg(mu, R8), struct.pack("<Q", 0xABC0))


def exposure_inputs():
    r = random.Random(0x141D62430)
    out = []
    for _ in range(80):
        gpus, vendor = r.choice([1, 2, 2, 2, 4]), r.choice([1, 1, 2, 3])
        surface, seed, which = r.randrange(8), r.randrange(1 << 30), r.randrange(4)

        def setup(w, gpus=gpus, vendor=vendor, seed=seed, which=which, to_image=r.randrange(2), gone=r.random() < 0.2, adapt=r.choice([0, 1, 200])):
            p, base = random.Random(seed), big()
            m = world(w, {(VIEW, 0x38): lambda call: None if gone else call.out_object(0, RES) and 0})
            targets(w, p)
            shader(w, m, "unk_1486F0AF8", 0)
            view = base + VIEW_AT
            lights = syms.va("unk_14A503FA0") + p.randrange(4) * 0x11A0
            w.write(syms.va("dx_gpuCount"), struct.pack("<i", gpus))
            w.write(syms.va("dx_vendor"), struct.pack("<i", vendor))
            w.u64(syms.va("dx_device"), 0xD1CE)
            w.u64(view + 0x3B0, lights)
            w.write(view + 0x398, struct.pack("<I", which))
            w.write(view + 0xB24C8, bytes([to_image]))
            w.write(view + 0xB0DFA, struct.pack("<H", p.choice([7, 8, 9])))
            for i in range(4):
                w.u64(base + LIGHTS + i * 0x10, m.new(VIEW))
                w.u64(lights + 0x10F0 + i * 8, base + LIGHTS + i * 0x10)  # the fourth is where the output's pointer goes
            w.u64(lights + 0x1108, base + LIGHTS + 0x30)
            w.u64(base + LIGHTS + 0x38, m.new(VIEW))
            w.u64(view + 0x400, base + SETTINGS)
            w.write(base + SETTINGS + 0x1D40, p.randbytes(0x20) + bytes([adapt]))
        out.append({"args": [state_for(r, surface), big() + VIEW_AT], "setup": setup})
    return out


# ---- lights -----------------------------------------------------------------------------------------------------
def light_inputs(cull):
    r = random.Random(0x141D5DE20 + cull)
    out = []
    for _ in range(100):
        surface, seed, device = r.randrange(8), r.randrange(1 << 30), r.choice([CONTEXT, OTHER])
        lights, owner = big() + LIGHTS, big() + OWNERS + 0x100
        fields = {}
        for at, value in ((0x3E48, lights + 0x830), (0x3E50, lights + 0x860), (0x3E68, lights + 0x890), (0x3E70, lights + 0x8C0), (0x3F20, lights + 0x968),
                          (0x3EA8, owner + 0x60), (0x3060, big() + OWNERS + 0x980 + 0xA8)):
            if r.random() < 0.3:
                fields[f"x{at:X}"] = struct.pack("<Q", value)
        for at, value in ((0x23EC, 0xA9), (0x23EA, 0xA7)):
            if r.random() < 0.3:
                fields[f"x{at:X}"] = struct.pack("<H", value)

        def setup(w, seed=seed, surface=surface, kind=r.choice([0, 2, 3, 4]), vendor=r.randrange(4), nvapi=r.randrange(2), amd=r.randrange(2)):
            p, base = random.Random(seed), big()
            m = world(w)
            targets(w, p)
            for i, name in enumerate(("unk_1486F0AC8", "unk_1486F0AD0", "unk_1486F0AD8")):
                shader(w, m, name, i * 0x200)
            w.write(syms.va("dx_vendor"), struct.pack("<i", vendor))
            w.write(syms.va("dx_nvapiInitialized"), bytes([nvapi]))
            w.u64(syms.va("unk_1486F0E68"), m.new("IUnknown") if amd else 0)
            w.u64(syms.va("dx_device"), 0xD1CE)
            w.u64(syms.va("dx_samplerStates") + 0xA7 * 8, 0x51A7)
            w.u64(syms.va("dx_samplerStates") + 0xA9 * 8, 0x51A9)
            w.write(syms.va("unk_14A4FE020") + surface * 0xB48, p.randbytes(0xB48))
            view, at = base + VIEW_AT, base + LIGHTS
            w.write(view + 0x280, p.randbytes(0x60))
            w.write(view + 0xB0DAC, struct.pack("<H", 1))
            w.write(view + 0xB0DD4, struct.pack("<H", 6))
            w.u64(view + 0x3B0, at)
            w.write(at + 0x800, p.randbytes(0x200))
            w.u64(at, base + CACHE)
            w.u64(at + 0x10E8, base + SETTINGS)
            w.u64(base + SETTINGS + 8, 0xDEB6)
            counts = [0, 1, 31, 32, 33, 512, 0x0FFFFFF0, 0xFFFFFFFF]
            w.write(base + CACHE, struct.pack("<II", p.choice(counts), p.choice(counts)))
            w.write(base + CACHE + 0x374, struct.pack("<II", p.randrange(4096), p.randrange(4096)))
            w.write(base + CACHE + 0x394, struct.pack("<I", p.choice(counts)))
            w.u64(view + 0x350, base + OWNERS)
            w.u64(view + 0x358, base + OWNERS + 0x800)
            w.u64(base + OWNERS + 0x820, base + OWNERS + 0x980)
            w.u64(base + OWNERS + 0x68, base + OWNERS + 0x100)
            w.write(base + OWNERS + 0x100, struct.pack("<I", 9 | 2 << 14))
            w.u64(base + OWNERS + 0x188, base + OWNERS + 0x300)
            entry = syms.va("unk_15489DFD0") + 9 * 0x38
            w.write(entry, struct.pack("<I", 2))
            w.write(entry + 0x20, struct.pack("<i", kind))
        out.append({"args": [bytes(state_bytes(r, device, x1D40=struct.pack("<I", surface), **fields)), big() + VIEW_AT], "setup": setup})
    return out


# ---- the kept shadow map ----------------------------------------------------------------------------------------
def tile_inputs():
    r = random.Random(0x141D6FB00)
    out = []
    for _ in range(40):
        at, count = big() + CACHE, r.choice([0, 1, 5, 16, 17, 256, 4097, 0xFFFFFFFF])
        fields = {"x3DF8": struct.pack("<Q", at + 8)} if r.random() < 0.3 else {}
        device = state_bytes(r, CONTEXT, **fields)

        def setup(w, at=at, count=count, data=r.randrange(1 << 40)):
            world(w)
            w.u64(at, data)
            w.write(at + 0x30, struct.pack("<I", count))
            w.u64(at + 0x18, 0x5111)
        out.append({"args": [bytes(device), at, r.choice([1, 1, 16, 7])], "setup": setup})
    return out


def walk(mu):
    """Notes what it is given, and changes it as the original may."""
    walker, out = reg(mu, RCX), struct.unpack("<3Q", mem(mu, reg(mu, R8), 24))
    size, open_ = struct.unpack("<i", mem(mu, walker, 4))[0], mem(mu, walker + 12, 1)
    values = [mem(mu, out[0], 4), mem(mu, out[1], 8), mem(mu, out[2], 4)]
    note(mu, "walk", size, open_, reg(mu, RDX), *values, [place(mu, a) for a in out])
    mu.mem_write(out[2], struct.pack("<I", 0x1000))
    if size == 5:
        mu.mem_write(out[0], struct.pack("<i", 77))
        mu.mem_write(out[1], struct.pack("<Q", 0x7E57))


def begin(mu):
    note(mu, "R_BeginUpdateBatchedQuadMesh", reg(mu, RCX), low(mu, RDX))
    return 0x123


def viewport(mu):
    note(mu, "sub_141D4A790", reg(mu, RCX), reg(mu, RDX), reg(mu, UC_X86_REG_XMM2) & 0xFFFFFFFF, reg(mu, UC_X86_REG_XMM3) & 0xFFFFFFFF)


def draw_quads(mu):
    note(mu, "R_DrawBatchedQuadMesh", reg(mu, RCX), reg(mu, RDX), reg(mu, R8), low(mu, R9), stack(mu, 4) & 0xFFFFFFFF, checksum(mu, reg(mu, RCX)))


def cache_inputs():
    r = random.Random(0x141D6FBA0)
    out = []
    for i in range(100):
        surface, part, seed = r.randrange(8), r.randrange(3), r.randrange(1 << 30)
        fields = {"x566C": struct.pack("<i", r.choice([0, 1, 2, 2]))}
        device = r.choice([CONTEXT, OTHER])

        def setup(w, part=part, seed=seed, copied=r.choice([0, 0, 1, 3, 32, -1]), cleared=r.choice([0, 1, 100]), quads=r.choice([0, 1, 9, -1]),
                  tiles=r.choice([5, 16, 32, -3]), same=r.random() < 0.2, kind=r.choice([0, 2, 3, 4])):
            p, base = random.Random(seed), big()
            m = world(w)
            targets(w, p)
            shader(w, m, "unk_1486F0B28", 0)
            shader(w, m, "unk_1486F0B38", 0x200)
            if same:
                w.u64(syms.va("unk_1486F0B28"), base + SHADERS + 0x200)
            w.u64(syms.va("unk_1486F0B88"), 0x3A7)
            view, at = base + VIEW_AT, base + CACHE + 0x30 + part * 0xB40
            w.u64(view + 0x1F10, base + CACHE)
            w.write(view + 0x1F18, struct.pack("<H", p.choice([1, 2, 3])))
            w.write(view + 0x1664, struct.pack("<ii", tiles, p.randrange(6)))
            w.write(at + 0x430, struct.pack("<I", cleared))
            w.write(at + 0xB38, struct.pack("<ii", copied, quads))
            w.write(base + TARGETS + 6 * 0xAE0 + 0xA8A, bytes([p.randrange(2)]))
            owner = base + OWNERS + 0x100
            w.u64(view + 0x350, base + OWNERS)
            w.u64(base + OWNERS + 0x68, owner)
            w.write(owner, struct.pack("<I", 9 | 2 << 14))
            w.u64(owner + 0x88, base + OWNERS + 0x300)
            entry = syms.va("unk_15489DFD0") + 9 * 0x38
            w.write(entry, struct.pack("<I", 2))
            w.write(entry + 0x20, struct.pack("<i", kind))
        out.append({"args": [bytes(state_bytes(r, device, x1D40=struct.pack("<I", surface), **fields)), 0x11, 0x22, big() + VIEW_AT, part], "setup": setup})
    return out


# ---- the workers ------------------------------------------------------------------------------------------------
WORKERS, COMMAND, DRAW_LISTS = 0x500000, 0x510000, 0x520000


def make_state(mu):
    state = reg(mu, RCX)
    note(mu, "sub_141DF13F0", reg(mu, RDX), reg(mu, R8), mem(mu, reg(mu, R8), 8))
    mu.mem_write(state, bytes(0x8110))
    mu.mem_write(state + 0x80F8, mem(mu, big() + COMMAND + 0x100, 1))
    return state


def drawing(name, at, *which):
    """A recorder for a function that is given the state as argument `at` and others by letter."""
    def fake(mu):
        state = reg(mu, (RCX, RDX, R8, R9)[at])
        values = [reg(mu, x) & {"q": ~0, "i": 0xFFFFFFFF}[w] for x, w in which]
        note(mu, name, *values, checksum(mu, state))
    return fake


def draws(name):
    def fake(mu):
        whole = big() <= reg(mu, RDX) < big() + 0xC60000  # or a share of it, beside the state on the stack
        note(mu, name, reg(mu, RCX), reg(mu, RDX) if whole else "a part", mem(mu, reg(mu, RDX), 0x28), low(mu, R9), checksum(mu, reg(mu, R8)))
    return fake


def draw_call(mu):
    note(mu, "R_DrawCall", reg(mu, RCX), mem(mu, reg(mu, RDX), 4), reg(mu, R9), stack(mu, 4), stack(mu, 5), checksum(mu, reg(mu, R8)))


WORKER_FAKES = {
    "?sub_141DF13F0@@YAPEADPEAD0PEBQEAX@Z": make_state, "sub_141DEE880": drawing("sub_141DEE880", 0), "?sub_141DEE310@@YAXPEAD@Z": drawing("sub_141DEE310", 0),
    "R_DrawSpotShadowMap": drawing("R_DrawSpotShadowMap", 2, (RCX, "q"), (RDX, "i")),
    "R_DrawSpotShadowMap_Cached": drawing("R_DrawSpotShadowMap_Cached", 2, (RCX, "q"), (RDX, "i")),
    "R_DrawSunShadowMap": drawing("R_DrawSunShadowMap", 2, (RCX, "q"), (RDX, "i")), "R_DrawFxShadowMap": drawing("R_DrawFxShadowMap", 2, (RCX, "q"), (RDX, "i")),
    "R_DrawViewmodelShadowMaps": drawing("R_DrawViewmodelShadowMaps", 1, (RCX, "q")), "sub_141DF18A0": drawing("sub_141DF18A0", 0, (RDX, "i"), (R8, "i"), (R9, "i")),
    "R_DrawCall": draw_call, **{n: draws(n) for n in ("R_DrawGBuffer", "R_DrawOIT", "R_DrawLit", "R_DrawSonar", "R_DrawTrans", "R_DrawEmissiveFX", "R_DrawViewModelTrans")},
}


def worker_world(w, buffer, immediate, is_worker):
    m = world(w, {(CTX, 0x390): lambda call: call.write(call.arg(1), struct.pack("<Q", 0xC0DE))})
    at = big() + WORKERS + 0x150 + buffer * 0x18
    w.write(at, struct.pack("<QQ", OTHER, big() + COMMAND + 0x200) + bytes([immediate]))
    w.write(big() + COMMAND + 0x100, bytes([is_worker]))
    w.write(big() + VIEW_AT + 0x290, struct.pack("<4i", 3, 4, 500, 600))
    w.u64(big() + VIEW_AT + 0x1428, big() + DRAW_LISTS)
    return m


def depth_inputs():
    r = random.Random(0x141D4A2E0)
    out = []
    for buffer in [*range(0x16, 0x54), 0, 5]:
        def setup(w, buffer=buffer, immediate=r.randrange(2), is_worker=r.random() < 0.7):
            worker_world(w, buffer, immediate, is_worker)
            w.write(big() + COMMAND, struct.pack("<QQQB", 1, big() + WORKERS, big() + VIEW_AT, buffer))
        out.append({"args": [big() + COMMAND], "setup": setup})
    return out


def lit_inputs():
    r = random.Random(0x141D903F0)
    out = []
    for i in range(24 * 6):
        kind, parts = i % 24, r.choice([0, 1, 1, 2, 3, 8, 255])
        index = r.choice([0, max(parts - 1, 0), r.randrange(max(parts, 1))])

        def setup(w, kind=kind, parts=parts, index=index, buffer=r.randrange(84), immediate=r.randrange(2), is_worker=r.random() < 0.7,
                  draws=r.choice([0, 1, 7, 100, 1001, 0xFFFFFFF0]), other=r.randbytes(20), at=r.randrange(1 << 40)):
            worker_world(w, buffer, immediate, is_worker)
            w.write(big() + COMMAND, struct.pack("<QQQQBBBxi", 1, big() + WORKERS, big() + VIEW_AT, 2, index, parts, buffer, kind))
            w.write(big() + DRAW_LISTS + kind * 0x28, struct.pack("<QQI", 0x77, at * 8, draws) + other)
        out.append({"args": [big() + COMMAND], "setup": setup})
    return out


NVAPI = {"NvAPI_D3D_GetObjectHandleForResource": handle, "NvAPI_D3D_BeginResourceRendering": noted("begin", "q", "q", "i"),
         "NvAPI_D3D_EndResourceRendering": noted("end", "q", "q", "i")}
UPLOAD = {"?sub_141D7EC90@@YAXPEAUGfxBuffer@@PEBXI@Z": noted("sub_141D7EC90", "q", "q", "i")}
FLUSH = {"?R_FlushConstantBuffers@@YAXPEAD@Z": on_state("R_FlushConstantBuffers")}

LIT = {**without("R_SetBuffer", "R_SetShaderTexture"), "R_SetGameTime": view_time("R_SetGameTime", True), "R_SetSubpixelOffset": view_time("R_SetSubpixelOffset", False),
       "sub_141D5B530": noted("sub_141D5B530", "q", "b"), "NvAPI_D3D11_BeginUAVOverlap": noted("begin overlap", "q"),
       "NvAPI_D3D11_EndUAVOverlap": noted("end overlap", "q")}

CASES = [
    {"symbol": "?RB_SetDeferredLightingConstants@@YAXPEADPEBD@Z", "ret": "void", "inputs": light_inputs(0), "fakes": LIT},
    {"symbol": "?RB_GpuCullLights@@YAXPEADPEBD@Z", "ret": "void", "inputs": light_inputs(1), "fakes": {
        **LIT, "?RB_SetDeferredLightingConstants@@YAXPEADPEBD@Z": on_state("RB_SetDeferredLightingConstants", "q")}},
    {"symbol": "?sub_141D62430@@YAXPEADPEBD@Z", "ret": "void", "inputs": exposure_inputs(), "fakes": {**FAKES, **NVAPI}},
    {"symbol": "?sub_141D6FB00@@YAXPEADPEBUGfxShadowTileList@@I@Z", "ret": "void", "inputs": tile_inputs(), "fakes": {**UPLOAD, **FLUSH}},
    {"symbol": "?RB_SunShadowCacheUpdate@@YAXPEAD0PEAXPEBDH@Z", "ret": "void", "inputs": cache_inputs(), "fakes": {
        **without("R_SetBuffer", "R_SetShaderTexture"), "?sub_141D6FB00@@YAXPEADPEBUGfxShadowTileList@@I@Z": on_state("sub_141D6FB00", "q", "i"),
        "sub_141D70190": walk, "R_BeginUpdateBatchedQuadMesh": begin, "?sub_141DC64A0@@YAXPEAUGfxMeshData@@@Z": noted("sub_141DC64A0", "q"),
        "?RB_SetRenderTargetSlice@@YAXPEADGI@Z": on_state("RB_SetRenderTargetSlice", "h", "i"), "?sub_141D4A790@@YAXPEAXPEBHMM@Z": viewport,
        "R_DrawBatchedQuadMesh": draw_quads}},
    {"symbol": "?R_DrawDepthCmd@@YAXPEBUDrawDepthWorkerCmd@@@Z", "ret": "void", "inputs": depth_inputs(), "fakes": {**lock_fakes(), **WORKER_FAKES}},
    {"symbol": "?R_DrawLitCmd@@YAXPEBUDrawLitWorkerCmd@@@Z", "ret": "void", "inputs": lit_inputs(), "fakes": {**lock_fakes(), **WORKER_FAKES}},
]
