"""Hand-written cases for render targets (gfx_d3d/r_rendertarget_pc.cpp), clearing them (R_ClearScreenInternal), and the
rest of the device layer's small functions: queries, overlapping writes, the code images' pool, and releasing
materials' device objects.

The world of model COM objects is test_r_resources.py's. Render targets, their arrays of views and the other structures
are put in the exe's own writable data (the code-image pool's), so every pointer a function stores or clears is
compared, and each created view is recorded with where it went.

- sub_141DD2200 / DD24F0 / DD26A0: every format the functions treat specially and ones they do not, 1-12 slices,
  cubes and not, each colour, each of the eight sizes, both flags.
- sub_141DD27B0: a back buffer already there or not, the depth-view pointers set or not, with and without depth.
- sub_141DD2020 / DD20E0, R_ShutDownSingleRenderTargetPart: every pointer present or not where the original checks it;
  a size that was never made.
- R_ClearScreenInternal: every combination of what to clear (and bits it ignores), with and without a viewport, a
  scissor and a depth view, targets with several sizes, slices and colours, and due their first clear. The quad it draws
  is recorded with the scissor, viewport and clear colour the state holds at that moment.
- R_CodeImage_Update: images in every state of the pool's life, at the edges of the five and three frames; the frame
  count is moved by a release, as the original reads it again after one.
- Releases: shared and unshared objects, null pointers at every level.
sub_141DC9850 is not tried without memory: the original does not return.
"""
import random
import struct

import syms
from harness import _MACHINES, SCRATCH
from test_r_device_layer import state_bytes
from test_r_resources import (AMD, ANSWER, CONTEXT, CTX, DEV, DEVICE, FORMATS, HRESULT_NAME, OTHER_CONTEXT, PIXELS,  # noqa: F401
                              RELEASE, RES, VIEW, VIEWS, driver, fakes, observe, world)
from unicorn.x86_const import (UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_RSP)

QUERY, SWAPCHAIN, OTHER = "ID3D11Query", "IDXGISwapChain", "IUnknown"
ADD_REF = 8
TARGET_SIZE, PARTS_SIZE = 0xAE0, 0x150


def arena():
    return syms.va("unk_150013CC0")


def target(i=0):
    return arena() + i * TARGET_SIZE


def arrays(i, resolution, which):  # the depth views (0) and slice textures (1) of a target at a size
    return arena() + 0x4000 + ((i * 8 + resolution) * 2 + which) * 0x80


# Pointers the inputs name before the addresses are known
class At:
    def __init__(self, fn, *args):
        self.fn, self.args = fn, args

    def __and__(self, mask):  # how the harness reads an integer argument
        return self.fn(*self.args) & mask


def fields(base, w, values):
    for offset, (fmt, value) in values.items():
        w.write(base + offset, struct.pack("<" + fmt, value))


def make_target(w, i, r_bytes, resolution, slices, cube=0, flags=0, formats=(), depth=0x2D, colors=1, sized=0,
                initial=0, views=None):
    """Garbage, then the fields the functions read; with `views`, every pointer of one size from that function."""
    base = target(i)
    w.write(base, r_bytes)
    for n, f in enumerate(formats):
        w.u32(base + 0xA8C + n * 4, f)
    fields(base, w, {0xA80: ("H", colors), 0xA86: ("H", slices), 0xA88: ("B", cube), 0xA8A: ("B", sized),
                     0xA8B: ("B", initial), 0xAAC: ("I", depth), 0xAD8: ("I", flags)})
    for size in range(8):
        parts = base + size * PARTS_SIZE
        w.u64(parts + 0x48, arrays(i, size, 0))
        w.u32(parts + 0x50, slices)
        for n in range(10):
            w.u64(parts + 0x100 + n * 8, arrays(i, size, 1) if n == 0 else 0)
        if views:
            for offset in [*range(8, 0x48, 8), *range(0x60, 0x100, 8)]:
                w.u64(parts + offset, views())
            for which in (0, 1):
                for n in range(16):
                    w.u64(arrays(i, size, which) + n * 8, views() if which == 0 else VIEWS[n % 6])


def garbage(r):
    return bytes(r.randrange(1, 256) for _ in range(TARGET_SIZE))


def add_ref_stats(mu):
    observe(mu, "sub_141DD35D0", mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF)


# ---- making -------------------------------------------------------------------------------------------------
TARGET_FORMATS = [0x28, 0x37, 0x2D, 0x14, 0x1D, 0x18, 0x1C, 0xA, 0x2C, 0x36]


def make_part_inputs(seed, kind):
    r = random.Random(seed)
    out = []
    for _ in range(300):
        slices = r.choice([1, 1, 1, 2, 3, 6, 7, 8, 12, 0])
        spec = dict(resolution=0, slices=slices, cube=r.choice([0, 0, 1, 0x80]), flags=r.randrange(0x80),
                    formats=[r.choice(TARGET_FORMATS) for _ in range(8)], depth=r.choice(TARGET_FORMATS))
        junk, how = garbage(r), driver(r)
        resolution = r.randrange(8)
        args = {"part": [At(target), r.choice([0, 0, 0, 1, 2, 3, 9]), resolution],
                "color": [At(target), r.randrange(8) if r.random() < 0.5 else 0, resolution],
                "depth": [At(target), resolution]}[kind]

        def setup(w, junk=junk, how=how, spec=spec):
            world(w, **how)
            make_target(w, 0, junk, **spec)

        out.append({"args": args, "setup": setup})
    return out


def back_buffer_inputs():
    r = random.Random(0x141DD27B0)
    out = []
    for _ in range(60):
        junk, how, has, linked, no_depth = garbage(r), driver(r), r.random() < 0.5, r.random() < 0.5, r.random() < 0.3
        size = (r.choice([1920, 0x10007]), r.choice([1080, 0x10003]))

        def setup(w, junk=junk, how=how, has=has, linked=linked, no_depth=no_depth, size=size):
            def get_buffer(call):
                call.out_object(2, RES)
                return 0

            mdl = world(w, **how, old_mips=3, sigs={(SWAPCHAIN, 0x48): "ipp"},
                        results={(SWAPCHAIN, 0x48): get_buffer}, dumps={(SWAPCHAIN, 0x48): {1: 16}})
            w.u64(syms.va("dx_swapChain"), mdl.new(SWAPCHAIN))
            w.u64(syms.va("dx_backBuffer"), mdl.new(RES) if has else 0)
            w.u32(syms.va("vidConfig_displayWidth"), size[0])
            w.u32(syms.va("vidConfig_displayHeight"), size[1])
            w.write(syms.va("unk_143B1F343"), bytes([no_depth]))
            make_target(w, 0, junk, 0, 1)
            if not linked:
                w.u64(target() + 0x48, 0)

        out.append({"args": [At(target)], "setup": setup})
    return out


def share_inputs(seed, kind):
    r = random.Random(seed)
    out = []
    for _ in range(80):
        junk, slices, order = (garbage(r), garbage(r)), (r.choice([0, 1, 2, 6]), r.choice([1, 3])), r.randrange(1 << 30)

        def setup(w, junk=junk, slices=slices, order=order):
            world(w, sigs={(VIEW, ADD_REF): ""})
            pick = random.Random(order)
            for i in (0, 1):
                make_target(w, i, junk[i], 0, slices[i], depth=0x28 + i, views=lambda: pick.choice(VIEWS))

        resolution = r.randrange(8)
        args = [At(target, 0), r.randrange(8), At(target, 1), r.randrange(8), resolution] if kind == "color" else \
            [At(target, 0), At(target, 1), resolution]
        out.append({"args": args, "setup": setup})
    return out


def shut_down_inputs():
    r = random.Random(0x141DD2C80)
    out = []
    for _ in range(120):
        junk, order, made, resolution = garbage(r), r.randrange(1 << 30), r.random() < 0.85, r.randrange(8)
        spec = dict(resolution=0, slices=r.choice([0, 1, 5, 6, 12]), cube=r.choice([0, 0, 1]))

        def setup(w, junk=junk, order=order, made=made, spec=spec, resolution=resolution):
            world(w)
            pick = random.Random(order)
            make_target(w, 0, junk, **spec, views=lambda: pick.choice([*VIEWS, 0, 0]))
            if not made:
                w.write(target() + resolution * PARTS_SIZE, bytes(2))
            for n in (3, 9):  # more than depth's array of slices
                if pick.random() < 0.3:
                    w.u64(target() + resolution * PARTS_SIZE + 0x100 + n * 8, arrays(1, n % 8, 1))
                    for k in range(16):
                        w.u64(arrays(1, n % 8, 1) + k * 8, VIEWS[k % 6])

        out.append({"args": [At(target), resolution], "setup": setup})
    return out


# ---- R_ClearScreenInternal ----------------------------------------------------------------------------------
COLOR = struct.pack("<4f", 0.25, 0.5, -0.0, 1.0)
RECT = struct.pack("<4i", 10, 20, 300, 200)


def draw_quad(mu):
    state = mu.reg_read(UC_X86_REG_RCX)
    observe(mu, "R_DrawQuadMesh", mu.reg_read(UC_X86_REG_RDX), mu.reg_read(UC_X86_REG_R8),
            *(bytes(mu.mem_read(state + at, n)) for at, n in ((0x560, 16), (0x20EC, 2), (0x22C0, 4), (0x22D8, 0x34),
                                                              (0x80BC, 4))))


def drop_scissor(mu):
    observe(mu, "sub_141DEE430", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RCX) + 0x22D8, 0x20)))


def clear_inputs():
    r = random.Random(0x141DEF640)
    out = []
    for n in range(500):
        index, surface, slices = r.randrange(3), r.randrange(8), r.choice([1, 1, 1, 0, 2, 6])
        slot = r.randrange(slices) if slices else 0
        spec = dict(resolution=0, slices=slices, colors=r.choice([0, 1, 2, 8]), sized=r.choice([0, 1, 0x40]),
                    initial=r.choice([0, 0, 1, 0x80]))
        junk, order, no_depth = garbage(r), r.randrange(1 << 30), r.random() < 0.2
        state = state_bytes({0x80C0: struct.pack("<H", index), 0x1D40: struct.pack("<I", surface),
                             0x80C8: struct.pack("<I", slot), 0x80BC: struct.pack("<I", r.choice([0, 0, 1, 5])),
                             0x22D8: bytes(r.randrange(256) for _ in range(0x34)), 0x22C0: b"\1\2\3\4",
                             0x20EC: struct.pack("<H", r.choice([7, 0xFFFF])), 0x40B8: CONTEXT})

        def setup(w, index=index, spec=spec, junk=junk, order=order, no_depth=no_depth):
            world(w, sigs={(CTX, 0x190): "pp", (CTX, 0x1A8): "pifb"}, dumps={(CTX, 0x190): {1: 16}})
            pick = random.Random(order)
            make_target(w, index, junk, **spec, views=lambda: 0 if no_depth else pick.choice(VIEWS))
            w.u64(syms.va("gfx_renderTargetState"), arena())
            w.u64(syms.va("unk_1486F0B78"), 0x7801)
            w.u64(syms.va("unk_1486F0B80"), 0x8001)

        out.append({"args": [state, n % 16 | r.choice([0, 0, 0xF0]), COLOR, ("f", r.choice([0.0, 1.0, 0.5])),
                             r.choice([0, 1, 0xFF]), RECT if r.random() < 0.5 else 0], "setup": setup})
    return out


# ---- queries, overlapping writes ----------------------------------------------------------------------------
def answers(data, hr):
    def get_data(call):
        size = call.arg(2)
        if call.arg(1) and size <= 16:
            call.write(call.arg(1), struct.pack("<QQ", data, 0)[:size])
        return hr
    return get_data


def query_world(w, data=0, hr=0):
    mdl = world(w, sigs={(CTX, 0xE0): "p", (CTX, 0xE8): "ppii", (QUERY, 0x38): "", (DEV, 0xC0): "pp"},
                results={(CTX, 0xE8): answers(data, hr), (DEV, 0xC0): lambda c: c.out_object(1, QUERY) and 0},
                dumps={(DEV, 0xC0): {0: 8}})
    return [mdl.new(QUERY) for _ in range(9)]


def query_object(n):
    return VIEWS[-1] + 0x40 * (1 + n)


def fence_inputs(seed, args):
    r = random.Random(seed)
    out = []
    for _ in range(48):
        data, hr, index, order = r.choice([0, 1, 1, 7]), r.choice([0, 0, 1, 0x887A0005 - (1 << 32)]), r.randrange(8), r.randrange(8)

        def setup(w, data=data, hr=hr, index=index, order=order):
            queries = query_world(w, data, hr)
            for i in range(8):
                w.u64(syms.va("unk_1486F0F18") + i * 8, queries[(i + order) % 8])
            w.u32(syms.va("unk_1486F0F58"), index)

        out.append({"args": args(r), "setup": setup})
    return out


def query_ptr(r):
    return struct.pack("<Q", r.choice([0, *map(query_object, range(4))]))


def overlap_inputs():
    r = random.Random(0x141DC7F90)
    out = []
    for _ in range(80):
        vendor, nvapi, amd, dvar = r.choice([1, 1, 2, 2, 3]), r.random() < 0.6, r.random() < 0.6, r.randrange(2)

        def setup(w, vendor=vendor, nvapi=nvapi, amd=amd, dvar=dvar):
            mdl = world(w, vendor=vendor, sigs={(OTHER, 0x18): "", (OTHER, 0x20): ""})
            w.u64(syms.va("unk_1486F0E68"), mdl.new(OTHER) if amd else 0)
            w.write(syms.va("dx_nvapiInitialized"), bytes([nvapi]))
            w.u64(syms.va("unk_1486BF690"), ANSWER)
            w.write(ANSWER, bytes([dvar]))

        out.append({"args": [state_bytes({0x80E8: b"\7\7\7\7"})], "setup": setup})
    return out


def overlap_fakes():
    def note(name, *regs):
        return lambda mu: observe(mu, name, *(mu.reg_read(x) & 0xFFFFFFFFFFFFFFFF for x in regs))

    def set_views(mu):
        count = mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF
        at, rsp = mu.reg_read(UC_X86_REG_R9), mu.reg_read(UC_X86_REG_RSP)
        observe(mu, "R_SetPixelShaderUAVs", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF, count,
                [bytes(mu.mem_read(at + i * 16, 9)) for i in range(count)] if count else at,
                bytes(mu.mem_read(rsp + 0x28, 8)))

    def get_bool(mu):
        observe(mu, "Dvar_GetBool", mu.reg_read(UC_X86_REG_RCX))
        return mu.mem_read(mu.reg_read(UC_X86_REG_RCX), 1)[0]

    return {"NvAPI_D3D11_BeginUAVOverlap": note("begin", UC_X86_REG_RCX),
            "NvAPI_D3D11_EndUAVOverlap": note("end", UC_X86_REG_RCX), "?Dvar_GetBool@@YA_NPEBUdvar_t@@@Z": get_bool,
            "?R_SetPixelShaderUAVs@@YAXPEADIIPEBDPEBI@Z": set_views}


def rw_release_inputs():
    r = random.Random(0x141DC86D0)
    out = []
    for _ in range(32):
        have = [r.choice([*VIEWS, 0, 0, 0]) for _ in range(4)]

        def setup(w, have=have):
            world(w)
            base = syms.va("unk_15465FC80")
            for i in range(2):
                w.u64(base + i * 0x110 + 0xA8, have[i * 2])
                w.u64(base + i * 0x110 + 0x108, have[i * 2 + 1])
            w.write(syms.va("unk_154896E7A"), b"\1")

        out.append({"args": [], "setup": setup})
    return out


# ---- the code-image pool, textures from pixels, meshes ------------------------------------------------------
def code_image_inputs():
    r = random.Random(0x141D7FCD0)
    out = []
    for _ in range(120):
        now, images, moves = r.choice([0, 3, 100, (1 << 64) - 2]), {}, r.random() < 0.3
        for i in {0, 1, 0x1FF, *(r.randrange(0x200) for _ in range(5))}:
            images[i] = (r.choice([0, 1, 1, 0x80]), (now - r.choice([0, 4, 5, 6, 7, 50])) % (1 << 64),
                         r.choice([0, 0, now, now + 1, now - 1, now + 3]) % (1 << 64), r.choice([0, VIEWS[1]]),
                         r.choice([0, 1, 1, 2, 3, 0x101]))

        def setup(w, now=now, images=images, moves=moves):
            def release(call):
                if moves:
                    w.m.mu.mem_write(syms.va("unk_14A332A70"), struct.pack("<Q", (now + 1) % (1 << 64)))
                return 0
            world(w, results={(VIEW, RELEASE): release})
            w.u64(syms.va("unk_14A332A70"), now)
            w.write(arena(), bytes(0x200 * 0x178))
            for i, (used, last, gone, view, flags) in images.items():
                at = arena() + i * 0x178
                w.u64(at + 0xA8, VIEWS[0])
                w.write(at + 0x108, b"name")
                w.write(at + 0x148, bytes([used]))
                w.write(at + 0x150, struct.pack("<QQ", last, gone))
                w.write(at + 0x168, struct.pack("<QI", view, flags))

        out.append({"args": [], "setup": setup})
    return out


def pixel_inputs():
    r = random.Random(0x141DEBAB0)
    return [{"args": [At(arena), r.choice([PIXELS, PIXELS, PIXELS, 0]), r.choice([1, 256, -1]), r.choice([1, 64]),
                      r.choice([4, 1024]), r.choice(FORMATS)],
             "setup": lambda w: world(w)} for _ in range(40)]


MESH_MEMORY = SCRATCH + 0x40000


def mesh_inputs():
    r = random.Random(0x141DC9850)
    out = []
    for _ in range(48):
        have = [r.random() < 0.4 for _ in range(6)]

        def setup(w, have=have):
            queries = query_world(w)
            for i in range(6):
                w.u64(syms.va("unk_148705520") + i * 8, queries[i] if have[i] else 0)
            w.write(arena(), b"\x33" * 6 * 0x38)
            w.write(MESH_MEMORY, b"\xAA" * 0x20000)

        out.append({"args": [At(arena), r.choice([6, 600]), r.choice([1, 4, 100]), r.choice([32, 40, 41]), 5],
                    "setup": setup})
    return out


def mesh_fakes():
    def init(mu):
        observe(mu, "sub_141DC9760", mu.reg_read(UC_X86_REG_RCX), *(mu.reg_read(x) & 0xFFFFFFFF for x in (
            UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)))

    def reserve(mu):
        n = sum(1 for o in _MACHINES[id(mu)].observed if o[0] == "Z_VirtualReserve")
        previous = MESH_MEMORY + 0x4000 * n
        observe(mu, "Z_VirtualReserve", mu.reg_read(UC_X86_REG_RCX),
                bytes(mu.mem_read(previous - 0x4000, 0x4000)) if n else None)  # what the last one was filled with
        return previous

    return {"sub_141DC9760": init, "Z_VirtualReserve": reserve}


# ---- releasing materials' device objects --------------------------------------------------------------------
def some(r, base, count, chance=0.75):
    return [base + n if r.random() < chance else None for n in range(count)]


def counted_release(r_seed):
    pick = random.Random(r_seed)
    return {(VIEW, RELEASE): lambda call: pick.choice([0, 0, 1, 3])}


def compute_set_inputs():
    r = random.Random(0x141DC5340)
    out = []
    for _ in range(40):
        count, seed = r.choice([0, 1, 2, 5]), r.randrange(1 << 30)

        def setup(w, count=count, seed=seed):
            world(w)
            pick = random.Random(seed)
            w.write(arena(), struct.pack("<QIIQ", 0x99, count, 7, arena() + 0x100))
            for i in range(6):
                entry = arena() + 0x1000 + i * 0x200
                w.u64(arena() + 0x100 + i * 8, entry)
                for v in range(9):
                    w.u64(entry + 0x10 + v * 0x38, pick.choice([*VIEWS, 0, 0]))

        out.append({"args": [At(arena)], "setup": setup})
    return out


def technique_set_inputs():
    r = random.Random(0x141DC53D0)
    out = []
    for _ in range(60):
        seed = r.randrange(1 << 30)

        def setup(w, seed=seed):
            world(w, results=counted_release(seed))
            pick = random.Random(seed)
            shaders = [arena() + 0x20000 + i * 0x20 for i in range(12)]
            decls = [arena() + 0x21000 + i * 0x80 for i in range(3)]
            for s in shaders:
                w.u64(s + 0x10, pick.choice([*VIEWS, 0]))
            for d in decls:
                for i in range(13):
                    w.u64(d + 0x18 + i * 8, pick.choice([*VIEWS, 0]))
            for t in range(14):
                technique = arena() + 0x1000 + t * 0x400
                w.u64(arena() + 0x10 + t * 8, technique if pick.random() < 0.4 else 0)
                for p in range(9):
                    pipeline = technique + 8 + p * 0x58
                    w.u64(pipeline + 8, pick.choice([*decls, 0]))
                    for at in range(0x18, 0x48, 8):
                        w.u64(pipeline + at, pick.choice([*shaders, 0]))

        out.append({"args": [At(arena)], "setup": setup})
    return out


def material_inputs():
    r = random.Random(0x141DC5640)
    out = []
    for _ in range(60):
        seed = r.randrange(1 << 30)

        def setup(w, seed=seed):
            world(w)
            pick = random.Random(seed)
            buffers = [arena() + 0x1000 + i * 0x30 for i in range(40)]
            for b in buffers:
                w.write(b, struct.pack("<QQQQII", *(pick.choice([*VIEWS, *VIEWS, 0]) for _ in range(3)), 0x44, 5, 6))
            for i in range(6 * 13 + 6):
                w.u64(arena() + i * 8, pick.choice([*buffers, *[0] * 20]))

        out.append({"args": [At(arena)], "setup": setup})
    return out


T = "PEAUGfxRenderTarget@@"
CASES = [{"fakes": {**fakes(), "sub_141DD35D0": add_ref_stats}, "ret": "void", **c} for c in (
    {"symbol": f"?sub_141DD2200@@YAX{T}EI@Z", "inputs": make_part_inputs(0x141DD2200, "part")},
    {"symbol": f"?sub_141DD24F0@@YAX{T}HI@Z", "inputs": make_part_inputs(0x141DD24F0, "color")},
    {"symbol": f"?sub_141DD26A0@@YAX{T}I@Z", "inputs": make_part_inputs(0x141DD26A0, "depth")},
    {"symbol": f"?sub_141DD27B0@@YAX{T}@Z", "inputs": back_buffer_inputs()},
    {"symbol": "?sub_141DD2020@@YAXPEBUGfxRenderTarget@@IPEAU1@II@Z", "inputs": share_inputs(0x141DD2020, "color")},
    {"symbol": "?sub_141DD20E0@@YAXPEBUGfxRenderTarget@@PEAU1@I@Z", "inputs": share_inputs(0x141DD20E0, "depth")},
    {"symbol": f"?R_ShutDownSingleRenderTargetPart@@YAX{T}I@Z", "inputs": shut_down_inputs()},
    {"symbol": "?R_ClearScreenInternal@@YAXPEADEPEBMMEPEBH@Z", "inputs": clear_inputs(),
     "fakes": {"?R_DrawQuadMesh@@YAXPEADPEBDPEBUGfxMeshData@@@Z": draw_quad, "?sub_141DEE430@@YAXPEAD@Z": drop_scissor}},
    {"symbol": "?sub_141D452C0@@YAXPEAX@Z", "inputs": fence_inputs(0x141D452C0, lambda r: [query_object(r.randrange(8))])},
    {"symbol": "?sub_141D45380@@YAHPEAX0I@Z", "ret": "int",
     "inputs": fence_inputs(0x141D45380, lambda r: [query_object(r.randrange(8)), bytes(16), r.choice([0, 4, 8, 16])])},
    {"symbol": "?sub_141393620@@YAXPEAXPEAPEAX@Z",
     "inputs": fence_inputs(0x141393620, lambda r: [r.choice([CONTEXT, OTHER_CONTEXT]), struct.pack("<Q", 0x77)])},
    {"symbol": "?sub_141361CA0@@YAHPEAXPEBQEAX@Z", "ret": "int",
     "inputs": fence_inputs(0x141361CA0, lambda r: [r.choice([CONTEXT, OTHER_CONTEXT]), query_ptr(r)])},
    {"symbol": "?sub_141DC7F90@@YAXPEAD@Z", "inputs": overlap_inputs(), "fakes": overlap_fakes()},
    {"symbol": "?sub_141DC8040@@YAXPEAD@Z", "inputs": overlap_inputs(), "fakes": overlap_fakes()},
    {"symbol": "?sub_141DC86D0@@YAXXZ", "inputs": rw_release_inputs()},
    {"symbol": "?R_CodeImage_Update@@YAXXZ", "inputs": code_image_inputs()},
    {"symbol": "?sub_141DEBAB0@@YAXPEAPEAXPEBXHHHH@Z", "inputs": pixel_inputs()},
    {"symbol": "?sub_141DC9850@@YAXPEAUGfxMeshData@@HHHPEAX@Z", "inputs": mesh_inputs(),
     "fakes": {**fakes(), **mesh_fakes()}},
    {"symbol": "?sub_141DC5340@@YAXPEAUComputeShaderSet@@@Z", "inputs": compute_set_inputs()},
    {"symbol": "?sub_141DC53D0@@YAXPEAD@Z", "inputs": technique_set_inputs()},
    {"symbol": "?sub_141DC5640@@YAXPEAD@Z", "inputs": material_inputs()},
)]
