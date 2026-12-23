"""Hand-written cases for what a scene is drawn with or from that several files make: occlusion queries (gfx_d3d/rb_query.cpp),
images the code makes (r_code_image.cpp), runs of prepared draws (r_state.cpp), streamed cube arrays (r_image.cpp), material
constants (database/db_load.cpp) and the textures of films (cinematic/cinematic_mp4.cpp).

Direct3D is model COM objects (com.py); other engine functions are recorders.

- RB_DrawOcclusionQuerySprite: no position; no query (points in front, behind, off each edge, infinite and not numbers); a query
  asked before or not, with answers that come at once or later, that are errors, and counts around 256 and past 31 bits; the
  frame count negative.
- R_CodeImage_Create: the pool cleared before or not; an image to take back, several, or one that differs in one way; the pool
  full; every format; names empty to over 64 characters; the counters unknown, higher or lower.
- sub_141D45D40: every technique type, techniques missing, inside an overlapping pass or not; runs of draws without a technique
  that end by each part of the key or the list; none to four image swaps, some the same image, some not bound.
- sub_141D6F310: pixels there or not, an old texture or none, up to four cubes, one to twelve levels, first level by the dvar
  below, in and past them, sizes down to one, formats plain, compressed and depth.
- sub_1414A86A0: the header loaded or not; sizes that are and aren't multiples of 16, zero and negative.
- sub_141E05600 / sub_141E05800 / sub_141D6EEF0: every kind and one that isn't; textures there or not; levels below, in and past the
  first; every flag of a mesh with its buffers there or not.
- sub_141DB2310 / sub_141DB3C80 / sub_141DCA6D0: each object there or not, at random, and all of them; R_ReleaseGfxBuffer is noted.
- sub_141363B90 / sub_141364C90: staging or not; rows none to several, sizes that aren't the row pitch.
"""
import random
import struct

import syms
from harness import _MACHINES
from test_r_cmdbuf import big, low, note, reg
from test_r_device_layer import lock_fakes
from test_r_startup import mem, noted, place, returns
from test_rb_2d import CTX, DEV, R8, R9, RCX, RDX, RES, VIEW, SIGS as SIGS_2D, state_bytes, tess_counts
from com import ComModel

QUERY = "ID3D11Query"
SIGS = {**SIGS_2D, (CTX, 0xD8): "p", (DEV, 0x48): "ppp", (DEV, 0x18): "ppp", (CTX, 0x40): "iip"}
DUMPS = {(DEV, 0x48): {1: 20}, (DEV, 0x38): {1: 24}, (DEV, 0x18): {0: 24, 1: 16}}
CONTEXT = 0x8A0000
S_FALSE = 1


def world(w, results=None):
    def view(i):
        return lambda call: call.out_object(i, VIEW) and 0
    m = ComModel(SIGS, {(DEV, 0x38): view(2), (DEV, 0x48): view(2), (DEV, 0x18): lambda call: call.out_object(2, RES) and 0,
                        (VIEW, 0x38): lambda call: call.out_object(0, RES) and 0, **(results or {})}, DUMPS)
    m.install(w.m)
    assert m.new(CTX) == CONTEXT
    w.u64(syms.va("dx_context"), CONTEXT)
    w.u64(syms.va("dx_device"), m.new(DEV))
    return m


def floats(*values):
    return struct.pack(f"<{len(values)}f", *values)


# ---- occlusion queries ----------------------------------------------------------------------------------------
def query_inputs():
    r = random.Random(0x141D6AC00)
    out = []
    for i in range(400):
        valid, frame = r.random() < 0.95, r.choice([0, 1, 2, 7, 0x7FFFFFFF, 0xFFFFFFFF, 0xFFFFFFFE, 0x80000000])
        issued, there = [r.randrange(2), r.randrange(2)], [r.random() < 0.5, r.random() < 0.5]
        answers = [S_FALSE] * r.choice([0, 0, 1, 3]) + [r.choice([0, 0, 0, 0x887A0001, 0x80004005])]
        count = r.choice([0, 1, 100, 255, 256, 257, 1000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x1_0000_0005])
        if i % 3:
            position = [r.uniform(-1.3, 1.3), r.uniform(-1.3, 1.3), 1.0]
            matrix = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0.5, r.choice([1.0, 1.0, 1.0, 0.0, -1.0]), 9, 9, 9, 9]
        else:
            position = [r.choice([r.uniform(-3, 3), 0.0, float("inf"), float("nan")]) for _ in range(3)]
            matrix = [r.uniform(-2, 2) for _ in range(16)]
        size = r.choice([(1920, 1080), (1920, 1080), (10, 7), (0, 0), (0x7FFFFFFF, 1)])
        query = struct.pack("<4B", 1, r.choice([0, 0, 1]), r.randrange(2), valid) + floats(*position, r.uniform(-1, 1)) \
            + struct.pack("<fii2B6x", 0.625, 1, 77, *issued) + bytes(16)
        first = r.choice([0, 6])

        def setup(w, frame=frame, there=there, position=position, matrix=matrix, size=size, query=query, first=first):
            m = world(w)
            w.u32(syms.va("unk_1486F0DA0"), frame)
            w.u64(syms.va("unk_1486EFB48"), 0x7ABC)
            w.write(syms.va("vidConfig_displayWidth"), struct.pack("<ii", *size))
            w.write(big() + 0xC0, floats(*matrix))
            w.write(big() + 0x1000 - 0x18, bytes(16))  # what is before the array: a negative frame count reads there
            w.write(big() + 0x1000, query)
            for i in range(2):
                w.u64(big() + 0x1000 + 0x28 + i * 8, m.new(QUERY) if there[i] else 0)
            w.write(syms.va("tess") + 0x22FFC8, struct.pack("<ii", first, 0))

        def get_data(mu, answers=answers, count=count):
            machine = _MACHINES[id(mu)]
            n = sum(1 for o in machine.observed if o[0] == "sub_141D45380")
            note(mu, "sub_141D45380", reg(mu, RCX), low(mu, R8))
            hr = answers[min(n, len(answers) - 1)]
            if hr == 0:
                mu.mem_write(reg(mu, RDX), struct.pack("<Q", count))
            return hr

        def sprite(mu):
            note(mu, "sub_141D6A6F0", reg(mu, RCX), mem(mu, reg(mu, RDX), 12), low(mu, R8) & 0xFF,
                 low(mu, UC_X86_REG_XMM3), *struct.unpack("<IIII", b"".join(
                     mem(mu, reg(mu, UC_X86_REG_RSP) + 0x28 + k * 8, 4) for k in range(3)) + b"\0" * 4))

        out.append({"args": [bytes(state_bytes(r, CONTEXT, x22B0=Big(0))), At(0x1000)], "setup": setup, "fakes": {
            "?sub_141D45380@@YAHPEAX0I@Z": get_data, "sub_141D6A6F0": sprite}})
    return out


from unicorn.x86_const import UC_X86_REG_RSP, UC_X86_REG_XMM3  # noqa: E402


def Big(offset):
    return struct.pack("<Q", big() + offset)


def At(offset):
    return big() + offset


QUERY_FAKES = {**lock_fakes(), "KERNEL32.dll!Sleep": noted("Sleep", "i"),
               "sub_141D6BA10": noted("sub_141D6BA10", "q", "q", "b"), "sub_141D45470": noted("sub_141D45470", "q"),
               "?RB_EndTessSurface@@YAXPEAD@Z": lambda mu: note(mu, "RB_EndTessSurface", reg(mu, RCX), tess_counts(mu)),
               "?sub_141D452C0@@YAXPEAX@Z": noted("sub_141D452C0", "q")}


# ---- images the code makes ------------------------------------------------------------------------------------
FORMATS = [0x1C, 0x18, 0xA, 0x3D, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x50, 0x51, 0x53, 0x54, 0x5E, 0x5F, 0x60, 0x61,
           0x62, 0x63, 0x64, 0, 0xFFFFFFFF]


def create_image(mu):
    machine = _MACHINES[id(mu)]
    noted("Image_Create2DTextureArray", "q", "i", "i", "i", "i", "i", "i", "q")(mu)
    image = reg(mu, RCX)
    note(mu, "image", mem(mu, image + 0xA0, 0xB8), mem(mu, image + 0x150, 0x28))
    mu.mem_write(image + 0xA8, struct.pack("<Q", machine.code_image_view))


def register_counter(mu):
    noted("sub_142380730", "s")(mu)
    return _MACHINES[id(mu)].counters.pop(0)


def code_image_inputs():
    r = random.Random(0x141D7F6A0)
    out = []
    for i in range(260):
        width, height, format, flags = r.choice([1, 256, 1920]), r.choice([1, 64, 1080]), r.choice(FORMATS), r.choice([0, 1, 2, 3, 0x12])
        if i % 40 == 0:
            width += 0x10000
        ready, full = r.random() < 0.8, r.random() < 0.1
        entries = {}
        for at in {0, 1, 2, 0x1FE, 0x1FF, r.randrange(0x200), r.randrange(0x200)}:
            described = [width, height, format, flags]
            if r.random() < 0.6:
                described[r.randrange(4)] ^= 1
            entries[at] = (*described, r.randrange(2), r.choice([0, 0, 5, 1 << 40]))
        name = r.choice([b"", b"a", b"code image", b"x" * 62, b"y" * 63, b"z" * 64, b"w" * 65, b"v" * 200])
        counters = [r.choice([0, 1, 5, 6, -1, -1]), r.choice([0, 1, 5, 6, -1])]
        guards = [r.choice([0, 0x80000005]), r.choice([0, 0x80000005])]
        totals = [r.choice([0, 3, 0x80000000]), r.choice([0, 1 << 20, 0xFFFFFFFF])]
        most = [r.choice([0, 2, 3, 4, 1 << 40]) for _ in range(6)]

        def setup(w, ready=ready, full=full, entries=entries, name=name, counters=counters, guards=guards, most=most):
            m = world(w)
            w.m.code_image_view = m.new(VIEW)
            w.m.counters = list(counters)
            pool = syms.va("unk_150013CC0")
            w.write(syms.va("unk_14FD0447B"), bytes([ready]))
            w.write(pool, (b"\xEE" * 0x148 + b"\x01" + b"\0" * 7 + b"\0" * 0x28) * 0x200 if full else b"\xEE" * 0x148 + bytes(0x30) + bytes(0x1FF * 0x178))
            for at, (width, height, format, flags, used, gone) in entries.items():
                p = pool + at * 0x178
                w.write(p + 0xC4, struct.pack("<HH", width & 0xFFFF, height & 0xFFFF))
                w.u32(p + 0xF0, format)
                w.write(p + 0x108, b"\xAA" * 0x40)
                w.write(p + 0x148, bytes([1 if full else used]))
                w.write(p + 0x150, struct.pack("<QQQQI", 1, gone, 2, 0x999, flags))
            w.u64(syms.va("unk_14A332A70"), 0x123456789)
            w.write(big(), name + b"\0")
            w.u32(syms.va("unk_1599AE1D8"), 6)
            for k, value in enumerate(most):
                w.u64(syms.va("unk_1599B2668") + k * 0x18, value)
            for k, (guard, slot) in enumerate([("unk_15A3ADDCC", "unk_15A3ADDC8"), ("unk_15A3ADDD0", "unk_15A3ADDD4")]):
                w.u32(syms.va(guard), guards[k])
                w.u32(syms.va(slot), 0 if guards[k] else k)
        out.append({"args": [width, height, format, flags, At(0)], "setup": setup, "fakes": {
            "sub_141D7FEE0": returns(totals[0], "sub_141D7FEE0"), "sub_141D7FDE0": returns(totals[1], "sub_141D7FDE0")}})
    return out


CODE_IMAGE_FAKES = {**lock_fakes(), "?Image_Create2DTextureArray@@YAXPEAUGfxImage@@IIIIIHPEBUD3D11_SUBRESOURCE_DATA@@@Z": create_image,
                    "sub_142380730": register_counter,
                    "_Init_thread_header": lambda mu: (note(mu, "init header", reg(mu, RCX)), mu.mem_write(reg(mu, RCX), b"\xFF" * 4))[0],
                    "_Init_thread_footer": lambda mu: (note(mu, "init footer", reg(mu, RCX)), mu.mem_write(reg(mu, RCX), struct.pack("<I", 0x80000005)))[0]}


# ---- runs of draws --------------------------------------------------------------------------------------------
LIST, MATERIALS, SETS, IMAGES, VIEWS, BACKEND = 0x1000, 0x8000, 0x10000, 0x18000, 0x100000, 0x200000


def run_inputs():
    r = random.Random(0x141D45D40)
    out = []
    for i in range(400):
        n = r.choice([1, 1, 2, 4, 7])
        key = r.randrange(1 << 64)
        draws = []
        for k in range(n):
            if k and r.random() < 0.15:
                key ^= 1 << r.choice([0, 19, 27, 42, 43, 63])
            draws.append((key ^ (r.randrange(1 << 18) << 1), r.choice([0, 0xFFFF, 0xFFFF, 1, 2, 5]), r.randrange(1 << 16)))
        index = r.randrange(n)
        type, own = [r.choice([0, 5, 5, 6, 6, 6, 7, 11, 11, 13, 0xFF, 0xFF]) for _ in range(2)]
        overlap, decal = r.choice([0, 0, 1, 0x100]), r.randrange(3)
        techniques = [0x7000 + k * 16 if r.random() < 0.75 else 0 for k in range(16)]
        links = [r.choice([-1, -1, 3, 4]), 0, 5, -1, 5, -1]
        swaps = [(links[k], r.randrange(6), r.randrange(6)) for k in range(6)]
        bound = [r.choice([0, 0x1234, *[big() + IMAGES + 0xA8 + v * 0x200 for v in range(6)]]) if r.random() < 0.3 else 0 for _ in range(0x40)]
        state = state_bytes(r, CONTEXT, x1D58=Big(BACKEND), x80E8=struct.pack("<i", overlap), x25F0=struct.pack("<64Q", *bound))
        ran = r.randrange(1, 9)

        def setup(w, draws=draws, type=type, own=own, decal=decal, techniques=techniques, swaps=swaps, n=n):
            world(w)
            w.write(big() + LIST, struct.pack("<QQI12xiB3x", big() + VIEWS, big() + LIST + 0x40, n, decal, type))
            for k, (key, group, flags) in enumerate(draws):
                w.u64(big() + LIST + 0x40 + k * 8, big() + LIST + 0x100 + k * 0x60)
                w.write(big() + LIST + 0x100 + k * 0x60, struct.pack("<Q48xHH", key, group, flags))
                w.u64(syms.va("unk_1486C3A80") + (key >> 27 & 0xFFFF) * 8, big() + MATERIALS + k * 0x300)
                w.u64(big() + MATERIALS + k * 0x300 + 0x278, big() + SETS)
            w.write(big() + SETS + 0x10, struct.pack("<16Q", *techniques))
            w.write(big() + VIEWS + 0xB0DA8, bytes([own]))
            for k, (link, image, other) in enumerate(swaps):
                w.write(big() + BACKEND + 0x96390 + k * 0x30, struct.pack("<h22xQQ", link, big() + IMAGES + image * 0x200, big() + IMAGES + other * 0x200))

        def run(mu, ran=ran):
            note(mu, "sub_141D45910", reg(mu, RCX), reg(mu, RDX), low(mu, R8), mem(mu, big() + LIST + 0x24, 1))
            return ran
        out.append({"args": [bytes(state), At(LIST), index], "setup": setup, "fakes": {"?sub_141D45910@@YAHPEADPEBUGfxDrawCallList@@I@Z": run}})
    return out


def set_states(mu):
    note(mu, "sub_141DE9BE0", reg(mu, RCX), low(mu, RDX), low(mu, R8), mem(mu, reg(mu, RCX) + 0x1D60, 0x18))


# ---- cube arrays ----------------------------------------------------------------------------------------------
def make_texture(mu):
    d = mem(mu, reg(mu, RCX), 44)
    count = struct.unpack_from("<I", d, 8)[0] * struct.unpack_from("<I", d, 12)[0]
    init = reg(mu, RDX)
    note(mu, "R_CreateTexture2DEx", d, mem(mu, init, count * 16) if init else None, place(mu, reg(mu, R8)), low(mu, R9))
    mu.mem_write(reg(mu, R8), struct.pack("<Q", _MACHINES[id(mu)].made_texture))


MADE = {"?R_CreateTexture2DEx@@YAXPEBUD3D11_TEXTURE2D_DESC@@PEBUD3D11_SUBRESOURCE_DATA@@PEAPEAXH@Z": make_texture,
        "sub_141DD3220": noted("sub_141DD3220", "q", 44, "i"), "sub_141DD3730": noted("sub_141DD3730", "q", "i")}


def cube_inputs():
    r = random.Random(0x141D6F310)
    out = []
    for i in range(140):
        loaded, old, cubes, levels = r.choice([1, 1, 1, 0, 0x80]), r.random() < 0.6, r.choice([0, 1, 1, 2, 4]), r.randrange(1, 13)
        first = r.choice([0, 0, 0, 1, 2, 5, 20])
        image = bytearray(0x108)
        struct.pack_into("<HHH", image, 0xC4, *[r.choice([1, 2, 16, 128, 512])] * 2, cubes)
        image[0xA2], image[0xD0] = r.choice([5, 5, 4]), levels
        struct.pack_into("<Q", image, 0xD8, 0x1234_5678_9000)
        struct.pack_into("<I", image, 0xF0, r.choice([0x37, 0x37, 0x5F, 0x47, 0x1C, 0xA, 0x3D, 0x99]))

        def setup(w, image=image, old=old):
            m = world(w)
            struct.pack_into("<Q", image, 0xA8, m.new(VIEW) if old else 0)
            w.m.made_texture = m.new(RES)
            w.write(big(), struct.pack("<QQ", 0x77, big() + 0x100))
            w.write(big() + 0x100, bytes(image))
            w.u64(syms.va("unk_1486BF5C8"), 0x61)
        out.append({"args": [At(0), loaded], "setup": setup, "fakes": {**MADE, "Dvar_GetInt": returns(first, "Dvar_GetInt", "q")}})
    return out


# ---- material constants, films --------------------------------------------------------------------------------
def constants_inputs():
    out = []
    for loaded in (0, 1, 1):
        for size in (0, 1, 15, 16, 17, 256, 0x7FFFFFF8, -1, -16):
            def setup(w, size=size):
                world(w)
                w.u64(syms.va("unk_147C78A80"), big())
                w.write(big() + 0x28, struct.pack("<Qi", 0xD0D0, size))
                w.u64(syms.va("unk_147C78B40"), big() + 0x100)
                w.write(big() + 0x100, b"\xCC" * 0x30)

            def load(mu, size=size):
                at = struct.unpack("<Q", mem(mu, syms.va("unk_147C79198"), 8))[0]
                note(mu, "sub_1414A8580", at)
                mu.mem_write(at, struct.pack("<Q", 0xDADA))
            out.append({"args": [], "setup": setup, "fakes": {"Load_Stream": returns(loaded, "Load_Stream", "b", "q", "i"), "sub_1414A8580": load}})
    return out


def film_image_inputs():
    out = []
    for usage in (0, 1, 2, 3, 3, 7, -1):
        for width, height, format in ((1920, 1080, 0x3D), (960, 540, 0x31), (0x12345, 0x23456, 0x1C)):
            def setup(w):
                m = world(w)
                w.m.made_texture = m.new(RES)
                w.write(big(), b"\xCC" * 0x140)
            out.append({"args": [At(0), width, height, format, usage], "setup": setup})
    return out


def film_copy_inputs():
    out = []
    for rows in (0, 1, 2, 9):
        for row, pitch in ((0, 0x40), (16, 0x40), (0x40, 0x40), (33, 0x100)):
            def setup(w, pitch=pitch):
                m = world(w, {(CTX, 0x70): lambda call: call.write(call.arg(4), struct.pack("<QII", big() + 0x4000, pitch, 0x55))})
                w.u64(big() + 0x110, m.new(RES))
                w.u64(big() + 0x310, m.new(RES))
                w.write(big() + 0x1000, random.Random(pitch).randbytes(0x1000))
                w.write(big() + 0x4000, b"\xCC" * 0x1000)
            out.append({"args": [At(0), At(0x200), At(0x1000), row, rows], "setup": setup})
    return out


# ---- what comes and goes ---------------------------------------------------------------------------------------
def wrapped_inputs(released):
    r = random.Random(released)
    out = []
    for i in range(120):
        kind = r.choice([0, 1, 2, 2, 2, 3, 4, 5, 0xFF])
        level, count, there = r.choice([-5, -1, 0, 1, 2]), r.choice([1, 3, 5]), [r.random() < 0.7 for _ in range(6)]
        data = r.choice([0x6000_0000_0000, 0])

        def setup(w, kind=kind, level=level, count=count, there=there, data=data, pick=i):
            m = world(w)
            views = [m.new(VIEW) if t else 0 for t in there]
            fields = random.Random(pick)
            w.write(big(), b"\xCC" * 0x1000)
            if kind in (2, 3):
                w.u64(big() + 0x38, data)
                w.write(big() + 0x40, struct.pack("<QQiiii", big() + 0x200, big() + 0x240, 9, count, level, 77) if kind == 2 else
                        struct.pack("<3Q3i3I2i", *views[:3], *[fields.randrange(1 << 31) for _ in range(3)], *[fields.randrange(1 << 32) for _ in range(3)], 64, 32)
                        + struct.pack("<iii", 5, 0x1C, 0x31))
                w.write(big() + 0x200, struct.pack("<8I", 0, *[fields.randrange(1 << 32) for _ in range(7)]) + bytes(32) + struct.pack("<8i", *range(100, 108)))
                if kind == 2:
                    w.u64(big() + 0x88, big() + 0x600)
            else:
                w.write(big(), struct.pack("<3Q", big() + 0x100, big() + 0x300, big() + 0x500))
                for k in range(3):
                    w.u64(big() + 0x100 + k * 0x200 + 0xA8, views[k])

        def remake(mu):
            image = reg(mu, RCX)
            note(mu, "sub_141DA6290", image, mem(mu, image + 0xA8, 8))
            mu.mem_write(image + 0xA8, struct.pack("<Q", 0x5150 + len(_MACHINES[id(mu)].observed)))
        out.append({"args": [kind, At(0)], "setup": setup, "fakes": {"?sub_141DA6290@@YAXPEAUGfxImage@@@Z": remake}})
    return out


WRAPPED_FAKES = {"sub_141DD3730": noted("sub_141DD3730", "q", "i"), "?sub_141D7EBE0@@YAXPEAUGfxBuffer@@@Z": noted("sub_141D7EBE0", "q"),
                 "?sub_141D6F310@@YAXPEBUGfxStreamedCubes@@E@Z": lambda mu: note(mu, "sub_141D6F310", reg(mu, RCX), low(mu, RDX) & 0xFF, mem(mu, big() + 0x3D8, 8)),
                 "?R_CreateGfxBuffer@@YAXPEAUGfxBuffer@@IPEBXHH_N2@Z": noted("R_CreateGfxBuffer", "q", "i", "q", "i", "i", "b", "b"),
                 "?sub_141DEBAB0@@YAXPEAPEAXPEBXHHHH@Z": noted("sub_141DEBAB0", "q", "q", "i", "i", "i", "i")}


def mesh_inputs():
    r = random.Random(0x141D6EEF0)
    out = []
    for i in range(80):
        flags, there = r.randrange(32) | r.choice([0, 0, 0xFFFFFFE0]), [r.random() < 0.7 for _ in range(4)]
        if i % 2:
            flags |= 3

        def setup(w, flags=flags, there=there, gone=i % 10 == 9):
            m = world(w)
            w.u64(big() + 0x70, 0 if gone else big() + 0x100)
            w.write(big() + 0x100, struct.pack("<I44x4Q", flags, *[m.new(RES) if t else 0 for t in there]))
        out.append({"args": [At(0)], "setup": setup})
    return out


def shutdown_inputs(places, single=()):
    """Objects at random among the places (address, stride, count, offsets), and in all of them; `single` are always there."""
    r = random.Random(len(places))
    out = []
    for share in (0, 0.2, 0.5, 0.8, 1, 1):
        def setup(w, share=share, seed=r.randrange(1 << 30)):
            pick, m = random.Random(seed), world(w)
            objects = [m.new(RES) for _ in range(40)]
            for at, stride, count, offsets in places:
                for i in range(count):
                    for offset in offsets:
                        w.u64(syms.va(at) + i * stride + offset, pick.choice(objects) if pick.random() < share else 0)
            for at, offset in single:
                w.u64(syms.va(at) + offset, pick.choice(objects))
        out.append({"args": [], "setup": setup})
    return out


BUFFER, MESH = (0, 8, 16, 24, 32), (8, 0x10, 0x20, 0x28)
LIGHTING = [("unk_14A4FE020", 0xB48, 8, [0xB0, 0x110, 0x1C0, 0x220, 0x2F8, 0x358, 0x408, 0x510, 0x618, 0x678, 0x680, 0x688, 0x738, 0x798,
                                         *[0x848 + k * 0x108 for k in range(3)], *range(0xAB8, 0xB48, 8)]),
            ("unk_15465F930", 0x110, 3, [0xA8, 0x108]), ("unk_15465F828", 8, 1, [0])]
FRONTEND = [("unk_14A503FA0", 0x11A0, 4, [start + k for start in (8, 0x38, 0x8E8, 0x910, 0x938) for k in BUFFER])]
START = [("unk_148704FD8", 8, 1, [0]), ("unk_14A860500", 0x28, 3, BUFFER), ("unk_14A508640", 0x28, 3, BUFFER), ("unk_148704FE0", 0x38, 24, MESH),
         ("unk_148705520", 8, 6, [0]), ("unk_148704980", 0x38, 1, MESH), ("unk_1487049B8", 0x38, 24, MESH), ("unk_148704EF8", 0x38, 3, MESH),
         ("unk_14B21EE80", 0x21F0, 4, [8 + k for k in BUFFER]), ("unk_14A322870", 0xD0, 30, [8 + k for k in BUFFER]), ("unk_14FEB3190", 0x110, 8, [0xA8, 0x108]),
         ("unk_14A956CA0", 8, 1, [0]), ("unk_14AA50400", 8, 1, [0]), ("unk_14FB7FF0F", 1, 1, [0])]
SHUTDOWN_FAKES = {"sub_141DD3730": noted("sub_141DD3730", "q", "i"), "?R_ReleaseGfxBuffer@@YAXPEAUGfxBuffer@@@Z": noted("R_ReleaseGfxBuffer", "q"),
                  "sub_14238C5E0": noted("sub_14238C5E0", "q")}

CASES = [
    {"symbol": "?RB_DrawOcclusionQuerySprite@@YAXPEADPEAUOcclusionQuery@@@Z", "ret": "void", "inputs": query_inputs(), "fakes": QUERY_FAKES},
    {"symbol": "?R_CodeImage_Create@@YAPEAUGfxCodeImage@@IIHIPEBD@Z", "ret": "int64", "inputs": code_image_inputs(), "fakes": CODE_IMAGE_FAKES},
    {"symbol": "?sub_141D45D40@@YAHPEADPEAUGfxDrawCallList@@I@Z", "ret": "int", "inputs": run_inputs(), "fakes": {"sub_141DE9BE0": set_states}},
    {"symbol": "?sub_141D6F310@@YAXPEBUGfxStreamedCubes@@E@Z", "ret": "void", "inputs": cube_inputs()},
    {"symbol": "?sub_141E05600@@YAXEPEAX@Z", "ret": "void", "inputs": wrapped_inputs(0), "fakes": WRAPPED_FAKES},
    {"symbol": "?sub_141E05800@@YAXEPEAX@Z", "ret": "void", "inputs": wrapped_inputs(1), "fakes": WRAPPED_FAKES},
    {"symbol": "?sub_141D6EEF0@@YAXPEAUGfxStreamedMesh@@@Z", "ret": "void", "inputs": mesh_inputs(), "fakes": MADE},
    {"symbol": "?sub_141DB2310@@YAXXZ", "ret": "void", "inputs": shutdown_inputs(LIGHTING), "fakes": SHUTDOWN_FAKES},
    {"symbol": "?sub_141DB3C80@@YAXXZ", "ret": "void", "inputs": shutdown_inputs(FRONTEND, [("unk_1486C3970", 0xA8), ("unk_1486C3968", 0)]), "fakes": SHUTDOWN_FAKES},
    {"symbol": "?sub_141DCA6D0@@YAXXZ", "ret": "void", "inputs": shutdown_inputs(START), "fakes": SHUTDOWN_FAKES},
    {"symbol": "?sub_1414A86A0@@YAXXZ", "ret": "void", "inputs": constants_inputs()},
    {"symbol": "?sub_141363B90@@YAXPEAUMp4Image@@IIHH@Z", "ret": "void", "inputs": film_image_inputs(), "fakes": MADE},
    {"symbol": "?sub_141364C90@@YAXPEBUMp4Image@@PEAU1@PEBD_K3@Z", "ret": "void", "inputs": film_copy_inputs()},
]
