"""Hand-written cases for making and releasing the renderer's buffers and textures (gfx_d3d/r_buffers.cpp,
gfx_d3d/r_image.cpp).

The device, the immediate context, the AMD driver's extension device, and every texture and view are model COM objects
(com.py). What the device is asked to make is recorded byte for byte: the description, and each entry of the initial data
the description calls for. New objects are numbered in creation order, so where each ends up (an image's field, a global,
the return value) and which are released are compared. The statistics functions are replaced by recorders that note
which object and description they were given.

A creation that fails still hands back an object here: with none, the original goes on with an uninitialised pointer
(the error it raises first does not return in the game).

- R_CreateGfxBuffer: every flag alone and in random combinations, with bits it ignores; both views asked for or not.
- R_ReleaseGfxBuffer / sub_141D7EBE0: each pointer present or not, references left or not.
- R_CreateRWTexture: null arguments, an image and a view already there, mip counts whose low byte differs from the
  whole, a view whose resource is null; the original's Image_Setup runs for real.
- Image creation: every format the functions treat specially and ones they do not, every flag, all vendors.
- Image_Create2DTextureArray: no old texture, and ones with fewer, as many and more mip levels than the new one.
- sub_141DA5310 / sub_141DA5490: the ring empty, full, part-full and wrapping at its end; frame counts that wrap; every
  limit including none and zero; entries with a null view (only the second function looks). The original copies an
  entry's three padding bytes from its stack, which is zero in the emulator.
- sub_141DA6290: every map type and ones past the last, sizes that reach 1 before the last level, no levels, no slices.
"""
import random
import struct

import com
import syms
from com import ComModel
from harness import _MACHINES, SCRATCH
from test_r_device_layer import HRESULT_NAME, create_buffer_fakes, lock_fakes
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RCX, UC_X86_REG_RDX

DEV, CTX, AMD, RES, VIEW = "ID3D11Device", "ID3D11DeviceContext", "IDXGIFactory", "ID3D11Resource", "ID3D11View"
OBJ = lambda n: com.OBJECTS + n * com.OBJ_SIZE  # noqa: E731
DEVICE, CONTEXT, AMD_DEVICE = OBJ(0), OBJ(1), OBJ(2)
OTHER_CONTEXT = OBJ(3)
VIEWS = [OBJ(n) for n in range(4, 10)]
ANSWER = SCRATCH + 0x7000               # what the fakes return: references left, then the two dvars
PIXELS = SCRATCH + 0x8000
RELEASE = 0x10
FAILED = 0x887A0005 - (1 << 32)

SIGS = {(DEV, 0x18): "ppp", (DEV, 0x28): "ppp", (DEV, 0x30): "ppp", (DEV, 0x38): "ppp", (DEV, 0x40): "ppp",
        (DEV, 0x48): "ppp", (DEV, 0x50): "ppp",
        (AMD, 0x28): "pppi", (AMD, 0x38): "pppi", (AMD, 0x40): "pppi",
        (VIEW, 0x38): "p", (RES, 0x50): "p", (VIEW, RELEASE): "", (RES, RELEASE): "",
        (CTX, 0x70): "piiip", (CTX, 0x78): "pi", (CTX, 0x170): "piiiipip"}


def observe(mu, *what):
    _MACHINES[id(mu)].observed.append(what)


def world(w, vendor=1, has_amd=False, fails=False, no_resource=False, old_mips=0, refs=0, sigs=None,
          results=None, dumps=None):
    def subresources(call, desc_size, mips, slices):
        desc = bytes(call.mu.mem_read(call.arg(0), desc_size))
        at = struct.unpack("<%dI" % (desc_size // 4), desc)
        count = at[mips] * (at[slices] if slices is not None else 1)
        init = call.arg(1)
        data = bytes(call.mu.mem_read(init, 16 * count)) if init and count <= 0x4000 else None
        return desc, init if SCRATCH <= init < SCRATCH + 0x100000 else bool(init), data

    def make(read):
        def create(call):
            observe(call.mu, "described", *read(call))
            call.out_object(2, RES)
            return FAILED if fails else 0
        return create

    def make_view(size):
        def create(call):
            out = call.arg(2)  # where the view goes, when that is not on a stack
            observe(call.mu, "view", bytes(call.mu.mem_read(call.arg(1), size)) if call.arg(1) else None,
                    out if out >= 0x140000000 else 0)
            call.out_object(2, VIEW)
            return 0
        return create

    def get_resource(call):
        if no_resource:
            call.write(call.arg(0), bytes(8))
        else:
            call.out_object(0, RES)

    def get_desc(call):
        call.write(call.arg(0), struct.pack("<11I", 64, 32, old_mips, *range(8)))

    mapped = {}

    def on_map(call):
        mapped[call.arg(0)] = va = call.model.alloc(b"\xEE" * 0x1000)
        call.write(call.arg(4), struct.pack("<QII", va, 1, 2))

    def on_unmap(call):
        observe(call.mu, "mapped", bytes(call.mu.mem_read(mapped[call.arg(0)], 0x1000)))

    def buffer(c):
        init = c.arg(1)
        return bytes(c.mu.mem_read(c.arg(0), 24)), bytes(c.mu.mem_read(init, 16)) if init else None

    def texture2d(c):
        return subresources(c, 44, 2, 3)

    def texture3d(c):
        return subresources(c, 36, 3, None)

    mdl = ComModel({**SIGS, **(sigs or {})}, {
        (DEV, 0x18): make(buffer), (AMD, 0x28): make(buffer), (DEV, 0x28): make(texture2d),
        (AMD, 0x38): make(texture2d), (DEV, 0x30): make(texture3d), (AMD, 0x40): make(texture3d),
        (DEV, 0x38): make_view(24), (DEV, 0x40): make_view(20),
        (DEV, 0x48): make_view(20), (DEV, 0x50): make_view(24), (VIEW, 0x38): get_resource, (RES, 0x50): get_desc,
        (CTX, 0x70): on_map, (CTX, 0x78): on_unmap, **(results or {})}, dumps)
    mdl.install(w.m)
    for kind in (DEV, CTX, AMD, CTX, *[VIEW] * 6):
        mdl.new(kind)
    w.u64(syms.va("dx_device"), DEVICE)
    w.u64(syms.va("dx_context"), CONTEXT)
    w.u64(syms.va("unk_1486F0E78"), AMD_DEVICE if has_amd else 0)
    w.u32(syms.va("dx_vendor"), vendor)
    w.write(HRESULT_NAME, b"DXGI_ERROR_DEVICE_REMOVED\0")
    w.u32(ANSWER, refs)
    w.write(PIXELS, bytes(i * 7 & 0xFF for i in range(0x1000)))
    return mdl


def driver(r):
    return {"vendor": r.choice([1, 2, 2, 3]), "has_amd": r.random() < 0.7, "fails": r.random() < 0.15}


def setup_of(**kw):
    return lambda w: world(w, **kw)


def fakes():
    def obj(mu, reg):
        return mu.reg_read(reg)

    def buffer_stats(mu):
        observe(mu, "sub_141DD34C0", obj(mu, UC_X86_REG_RCX), bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 24)),
                mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF)

    def texture_stats(mu):
        observe(mu, "sub_141DD3220", obj(mu, UC_X86_REG_RCX), bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 44)),
                mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF)

    def volume_stats(mu):
        observe(mu, "sub_141DD3340", obj(mu, UC_X86_REG_RCX), bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 36)))

    def drop(mu):
        observe(mu, "sub_141DD3730", obj(mu, UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF)
        return struct.unpack("<I", bytes(mu.mem_read(ANSWER, 4)))[0]

    return {**create_buffer_fakes(), **lock_fakes(), "sub_141DD34C0": buffer_stats, "sub_141DD3220": texture_stats,
            "sub_141DD3340": volume_stats, "sub_141DD3730": drop}


# ---- r_buffers.cpp ------------------------------------------------------------------------------------------
def gfx_buffer(buffer=0x11, rw=0x22, view=0x33, data=0x44, size=0x55):
    return struct.pack("<QQQQII", buffer, rw, view, data, size, 0x66)


def create_gfx_buffer_inputs():
    r = random.Random(0x141D7E870)
    flags = [0] + [1 << i for i in range(10)] + [sum(1 << i for i in range(10) if r.random() < 0.35) for _ in range(300)]
    flags += [0x20 | b for b in (1, 2, 4, 8, 0x10, 0x40, 0x80, 0x100)] + [0xFFFFFFFF, 0x80000020]
    return [{"args": [gfx_buffer(), f, r.choice([PIXELS, 0]), r.choice([4, 8, 16, 0x30, 0, -4]),
                      r.choice([1, 7, 0x100, 0x10000, 0, -1]), r.choice([0, 1]), r.choice([0, 1])],
             "setup": setup_of(**driver(r))} for f in flags]


def release_buffer_inputs(seed):
    r = random.Random(seed)
    return [{"args": [gfx_buffer(*(v if r.random() < 0.8 else 0 for v in VIEWS[:3]))],
             "setup": setup_of(refs=r.choice([0, 0, 1, 5, 0xFFFFFFFF]))} for _ in range(60)]


def update_buffer_inputs():
    r = random.Random(0x141D7EC90)
    return [{"args": [gfx_buffer(VIEWS[r.randrange(6)]), PIXELS + r.randrange(64), r.choice([0, 1, 16, 0xFFF, 0x1000])],
             "setup": setup_of()} for _ in range(40)]


def map_buffer_inputs():
    r = random.Random(0x141D7EDA0)
    return [{"args": [gfx_buffer(VIEWS[r.randrange(6)]), r.choice([CONTEXT, OTHER_CONTEXT])], "setup": setup_of()}
            for _ in range(40)]


FORMATS = [2, 0xA, 0x10, 0x13, 0x14, 0x15, 0x17, 0x18, 0x1A, 0x1B, 0x1C, 0x1D, 0x27, 0x28, 0x29, 0x2A, 0x2C, 0x2D, 0x2E,
           0x35, 0x37, 0x38, 0x39, 0x3D, 0x47, 0x48, 0x4A, 0x4B, 0x4D, 0x50, 0x53, 0x5F, 0x60, 0x62, 0x63, 0, 0x7F]
IMAGE_FLAGS = [0x2, 0x4, 0x8, 0x200, 0x20000, 0x100000, 0x200000, 0x400000, 0x1000000, 0x2000000]


def image(r, texture=0, fallback=0, **fields):
    s = bytearray(r.randrange(256) for _ in range(0x108))
    struct.pack_into("<QQ", s, 0xA8, texture, fallback)
    where = {"map_type": ("B", 0xA2), "width": ("H", 0xC4), "height": ("H", 0xC6), "depth": ("H", 0xC8),
             "levels": ("B", 0xD0), "fallback_level": ("B", 0xD1), "pixels": ("Q", 0xD8), "fallback_pixels": ("Q", 0xE0),
             "format": ("I", 0xF0)}
    for name, value in fields.items():
        struct.pack_into("<" + where[name][0], s, where[name][1], value)
    return bytes(s)


def some_flags(r, chance=0.25):
    return sum(f for f in IMAGE_FLAGS if r.random() < chance)


def rw_texture_inputs():
    r = random.Random(0x141D7F020)
    out = [{"args": [0, struct.pack("<Q", 0), 1, 1, 1, 1, 0, 2, 0], "setup": setup_of()},
           {"args": [image(r), 0, 1, 1, 1, 1, 0, 2, 0], "setup": setup_of()}]
    for _ in range(300):
        img = image(r, VIEWS[0] if r.random() < 0.5 else 0, VIEWS[1])
        kind = r.choice([0, 0, 8, 0x200, 4, 0x204, 0x208])
        out.append({"args": [img, struct.pack("<Q", VIEWS[2] if r.random() < 0.5 else 0), r.choice([1, 64, 1920]),
                             r.choice([1, 32, 1080]), r.choice([1, 6, 64]),
                             r.choice([0, 1, 2, 5, 0x100, 0x101, 0x102, -1]),
                             kind | r.choice([0, 2, 0x20000, 0x400000]), r.choice(FORMATS), r.choice([0, PIXELS])],
                    "setup": setup_of(no_resource=r.random() < 0.15, **driver(r))})
    return out


def raw_buffer_inputs():
    r = random.Random(0x141D7F210)
    def setup(kw):
        def apply(w):
            world(w, **kw)
            w.write(syms.va("unk_14A32C240"), bytes(range(0x28)))
        return apply
    return [{"args": [r.randrange(1 << 64), struct.pack("<Q", r.choice([PIXELS, 0])),
                      struct.pack("<i", r.choice([0, 4, 0x1000, 5, 7, -1, -4, -5, 0x7FFFFFFF]))],
             "setup": setup(driver(r))} for _ in range(80)]


# ---- r_image.cpp --------------------------------------------------------------------------------------------
def texture_ex_inputs():
    r = random.Random(0x141DA8B40)
    out = []
    for _ in range(250):
        desc = struct.pack("<11I", 64, 32, 2, 3, 0x1C, 1, 0, r.choice([0, 1, 2, 3, 4]),
                           r.choice([0, 8, 0x20, 0x40, 0x80, 0x88, 0xE8, 0x1F, 0x100]), 0, 0)
        out.append({"args": [desc, r.choice([0, PIXELS]), struct.pack("<Q", 0x1111), r.choice([0, 1, 2, -1])],
                    "setup": setup_of(**driver(r))})
    return out


def release_image_inputs():
    r = random.Random(0x141DA5070)
    return [{"args": [image(r, *(v if r.random() < 0.6 else 0 for v in VIEWS[:2]))], "setup": setup_of()}
            for _ in range(40)]


def fallback_inputs():
    r = random.Random(0x141DA50E0)
    return [{"args": [image(r, VIEWS[0], VIEWS[1], width=r.choice([0, 1, 3, 1024, 0xFFFF]),
                            height=r.choice([0, 1, 5, 512, 0xFFFF]), fallback_level=r.choice([0, 1, 4, 10, 16, 32, 33]),
                            fallback_pixels=r.choice([0, PIXELS, PIXELS, 1 << 40]), format=r.choice(FORMATS))],
             "setup": setup_of(**driver(r))} for _ in range(200)]


def make_view_inputs():
    r = random.Random(0x141DA5840)
    return [{"args": [r.choice([1, 640, -1]), r.choice([1, 480]), r.choice([1, 1, 0, 6]), r.choice([0, 1, 4]),
                      some_flags(r), f, r.choice([0, PIXELS])], "setup": setup_of(**driver(r))}
            for f in FORMATS + [-1, 0x54, 0x68, 0x6D] for _ in range(12)]


def create_image_inputs(seed, shape):
    r = random.Random(seed)
    out = []
    for _ in range(300):
        texture = VIEWS[0] if r.random() < 0.6 else 0
        args = {"w": r.choice([1, 640, 0x10001]), "h": r.choice([1, 480, 0x10002]), "d": r.choice([0, 1, 1, 6, 0x10003]),
                "m": r.choice([0, 1, 4, 5]), "f": some_flags(r), "x": r.choice(FORMATS), "p": r.choice([0, PIXELS])}
        out.append({"args": [image(r, texture, VIEWS[1]), *(args[c] for c in shape)],
                    "setup": setup_of(old_mips=r.choice([0, 1, 3, 4, 7]), **driver(r))})
    return out


def load_image_inputs():
    r = random.Random(0x141DA6290)
    out = []
    for _ in range(400):
        out.append({"args": [image(r, VIEWS[0] if r.random() < 0.3 else 0, VIEWS[1],
                                   map_type=r.choice([0, 1, 2, 2, 3, 3, 4, 5, 5, 6, 0xFF]),
                                   width=r.choice([0, 1, 5, 64, 100]), height=r.choice([0, 1, 7, 64, 33]),
                                   depth=r.choice([0, 1, 2, 5, 16]), levels=r.choice([0, 1, 2, 5, 9]),
                                   pixels=r.choice([0, PIXELS, (1 << 63) + 5]), format=r.choice(FORMATS))],
                    "setup": setup_of(old_mips=r.choice([1, 3]), **driver(r))})
    return out


RING_COUNT = 0x1FF6


def ring_inputs(seed, argument, may_be_null):
    r = random.Random(seed)
    out = []
    for _ in range(250):
        start = r.choice([0, 1, 100, RING_COUNT - 1, RING_COUNT - 2, RING_COUNT - 4])
        used = r.choice([0, 1, 2, 3, 5, RING_COUNT if argument else 6])
        now = r.choice([0, 5, 1000, 0xFFFFFFFF, 0xFFFFFFFD])
        ages = sorted((r.choice([0, 1, 2, 3, 4, 10]) for _ in range(min(used, 6))), reverse=True)
        entries = [struct.pack("<IIQ", now - a & 0xFFFFFFFF, r.choice([0, 1, 0x100, 0xFF]),
                               0 if may_be_null and r.random() < 0.2 else r.choice(VIEWS)) for a in ages]
        dvars = (r.choice([0, 1, 2, 3, -1]), r.choice([-1, -1, 0, 1, 2, -2, 100]))

        def setup(w, start=start, used=used, now=now, entries=entries, dvars=dvars):
            world(w)
            ring = syms.va("unk_1431422D0")
            for i, entry in enumerate(entries):
                w.write(ring + (start + i) % RING_COUNT * 16, entry)
            w.u64(syms.va("unk_1431422C0"), ring + start * 16 if used else 0)
            w.u64(syms.va("unk_1431422C8"), ring + (start + used) % RING_COUNT * 16)
            w.u32(syms.va("unk_1486BEE9C"), now)
            for i, name in enumerate(("unk_1486BF130", "unk_1486BF0F8")):
                w.u64(syms.va(name), ANSWER + 0x10 * (i + 1))
                w.write(ANSWER + 0x10 * (i + 1), struct.pack("<i", dvars[i]))

        out.append({"args": [r.choice(VIEWS), r.choice([0, 1, 0xFF])] if argument else [], "setup": setup})
    return out


def dvar_int(mu):
    dvar = mu.reg_read(UC_X86_REG_RCX)
    observe(mu, "Dvar_GetInt", dvar)
    return struct.unpack("<I", bytes(mu.mem_read(dvar, 4)))[0]


IMG, INIT = "PEAUGfxImage@@", "PEBUD3D11_SUBRESOURCE_DATA@@"
CASES = [{"fakes": fakes(), "ret": "void", **c} for c in (
    {"symbol": "?R_CreateGfxBuffer@@YAXPEAUGfxBuffer@@IPEBXHH_N2@Z", "inputs": create_gfx_buffer_inputs()},
    {"symbol": "?R_ReleaseGfxBuffer@@YAXPEAUGfxBuffer@@@Z", "inputs": release_buffer_inputs(0x141D7EB40)},
    {"symbol": "?sub_141D7EBE0@@YAXPEAUGfxBuffer@@@Z", "inputs": release_buffer_inputs(0x141D7EBE0)},
    {"symbol": "?sub_141D7EC90@@YAXPEAUGfxBuffer@@PEBXI@Z", "inputs": update_buffer_inputs()},
    {"symbol": "?sub_141D7EDA0@@YAPEAXPEAUGfxBuffer@@PEAX@Z", "ret": "int64", "inputs": map_buffer_inputs()},
    {"symbol": f"?R_CreateRWTexture@@YAX{IMG}PEAUGfxRWTexture@@IIIHIHPEBD@Z", "inputs": rw_texture_inputs()},
    {"symbol": "?sub_141D7F210@@YAXPEAXPEBQEBXPEBH@Z", "inputs": raw_buffer_inputs()},
    {"symbol": "?R_CreateTexture2DEx@@YAXPEBUD3D11_TEXTURE2D_DESC@@PEBUD3D11_SUBRESOURCE_DATA@@PEAPEAXH@Z",
     "inputs": texture_ex_inputs()},
    {"symbol": f"?Image_Release@@YAX{IMG}@Z", "inputs": release_image_inputs()},
    {"symbol": f"?sub_141DA50E0@@YA_N{IMG}@Z", "ret": "char", "inputs": fallback_inputs()},
    {"symbol": "?sub_141DA5310@@YAXPEAXE@Z", "inputs": ring_inputs(0x141DA5310, True, False)},
    {"symbol": "?sub_141DA5490@@YAXXZ", "inputs": ring_inputs(0x141DA5490, False, True),
     "fakes": {**fakes(), "Dvar_GetInt": dvar_int}},
    {"symbol": f"?sub_141DA5840@@YAPEAXHHIIIH{INIT}@Z", "ret": "int64", "inputs": make_view_inputs()},
    {"symbol": f"?Image_Create2DTextureArray@@YAX{IMG}IIIIIH{INIT}@Z",
     "inputs": create_image_inputs(0x141DA59F0, "whdmfxp")},
    {"symbol": f"?Image_Create3DTexture@@YAX{IMG}IIIIIH{INIT}@Z", "inputs": create_image_inputs(0x141DA5C70, "whdmfxp")},
    {"symbol": f"?Image_CreateCubeTexture@@YAX{IMG}IIIH{INIT}@Z", "inputs": create_image_inputs(0x141DA5E70, "wmfxp")},
    {"symbol": f"?Image_CreateCubeTextureArray@@YAX{IMG}IIIIH{INIT}@Z",
     "inputs": create_image_inputs(0x141DA5F90, "wmdfxp")},
    {"symbol": f"?sub_141DA6290@@YAX{IMG}@Z", "inputs": load_image_inputs()},
)]
