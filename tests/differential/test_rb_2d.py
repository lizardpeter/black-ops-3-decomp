"""Hand-written cases for a frame's 2D and its end (gfx_d3d/rb_backend.cpp), what both draw with (rb_shade.cpp's tess, the glyph
texture), textures that change while the game runs (r_image.cpp), and what is made for each scene size (r_startup.cpp).

Direct3D is model COM objects (com.py); other callees are recorders that note their arguments and the state's fields they
depend on.

- RB_EndTessSurface: 0 to 0x18000 indices, counts that aren't a multiple of three and negative ones, the buffer empty, with
  room and without, exactly full; Map giving nothing; the buffer bound already or not; the state's device not the immediate one.
- sub_141D9C510: nothing changed; one part to 64, among them empty and reversed ones in each direction.
- sub_141E0A690: each way it returns early; rectangles at the edges, past them and smaller than the margin; no parts to draw;
  nothing left in tess; an image for code texture 0x29 or its substitute.
- sub_141D46E40: each flag, with scenes and without, commands or none, constants that hold the value already, nearly, or are
  not numbers; an index buffer bound or not.
- sub_141D469A0: capturing or not, the target with one size and several, filters 0 to 3 and negative, textures to pack, each
  way the gamma table comes to be set or not (no dvar, one per session mode, modified or not).
- RB_SetUIStencilState: every flag, stencil bits at random, states that match what is remembered, and don't.
- sub_1414E03E0: on the main thread and others, a loading screen nested or not, each of the three left bound or not, no device.
- sub_141D6F000: not streaming; step -1, 0 and others; no old texture; 0 to 6 levels on each side; a new level or none.
- sub_141DA7180: no image on either side; sizes down to under four texels; several slices; negative counts; first levels.
- R_InitLightingTextures / R_InitLitFog / FxComputeRender_Init_Size: sizes from 0 up and past 31 bits, each index; views there already or not, no resource;
  the fog's memory not there; its dvars.
"""
import random
import struct

import syms
from com import ComModel
from harness import TLS_BLOCK, _MACHINES
from test_r_cmdbuf import big, low, note, reg
from test_r_device_layer import lock_fakes
from test_r_startup import GFX_BUFFER, allocator, make_buffer, mem, noted, returns, stack
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_XMM2, UC_X86_REG_XMM3

RCX, RDX, R8, R9 = UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9
CTX, DEV, VIEW, RES = "ID3D11DeviceContext", "ID3D11Device", "ID3D11View", "ID3D11Resource"
SIGS = {(CTX, 0x70): "piiip", (CTX, 0x78): "pi", (CTX, 0x98): "pii", (CTX, 0x168): "ip", (CTX, 0x170): "piiiipip", (CTX, 0x178): "pp",
        (CTX, 0x48): "ppi", (CTX, 0x58): "ppi", (CTX, 0x88): "p",
        (CTX, 0x118): "ppi", (CTX, 0x120): "pi", (VIEW, 0x38): "p", (VIEW, 0x40): "p", (VIEW, 0x10): "", (RES, 0x50): "p", (RES, 0x10): "",
        (DEV, 0x40): "ppp", (DEV, 0x38): "ppp"}
DUMPS = {(CTX, 0x168): {1: 16}, (CTX, 0x170): {7: 24}, (DEV, 0x40): {1: 20}, (DEV, 0x38): {1: 24}}
CONTEXT, OTHER = 0x8A0000, 0x8A0040  # the model's first two objects: the immediate context and another
STATE = "gfxCmdBufSourceState"
TESS_INDICES, TESS_INDEX_COUNT, TESS_VERTEX_COUNT, TESS_PRIM = 0x1FFFC0, 0x22FFC8, 0x22FFCC, 0x22FFDC
MEMCPY = "VCRUNTIME140.dll!memcpy"
DVARS = 0x1000  # in big(): dvars


def world(w, results=None):
    m = ComModel(SIGS, results, DUMPS)
    m.install(w.m)
    assert (m.new(CTX), m.new(CTX)) == (CONTEXT, OTHER)
    w.u64(syms.va("dx_context"), CONTEXT)
    return m


def state_bytes(r, device, **fields):
    s = bytearray(r.randbytes(0x8110))
    struct.pack_into("<Q", s, 0x40B8, device)
    for at, value in fields.items():
        s[int(at[1:], 16):int(at[1:], 16) + len(value)] = value
    return s


def with_state(name, offsets, *which):
    """A recorder that also notes fields of the state it is given."""
    inner = noted(name, *which)

    def fake(mu):
        inner(mu)
        for at, n in offsets:
            note(mu, hex(at), mem(mu, reg(mu, RCX) + at, n))
    return fake


def tess_counts(mu):
    return mem(mu, syms.va("tess") + TESS_INDEX_COUNT, 8)


# ---- RB_EndTessSurface ----------------------------------------------------------------------------------------
def end_tess_inputs():
    r = random.Random(0x141D6BAA0)
    out = []
    for i in range(150):
        count = r.choice([0, 3, 6, 6, 7, 8, 100, 3000, 0x6000, -1, -3, -7])
        total = r.choice([0x100000, max(count, 0), 0x6000])
        used = r.choice([0, 0, 6, 100, max(total - count, 0), max(total - count, 0) + 1, total])
        null = r.random() < 0.15
        device = r.choice([CONTEXT, CONTEXT, OTHER])
        bound = r.random() < 0.5
        seed = r.randrange(1 << 30)

        def setup(w, count=count, total=total, used=used, null=null, seed=seed):
            pick = random.Random(seed)

            def on_map(call):
                call.write(call.arg(4), struct.pack("<QII", 0 if null else big() + 0x1000, 0, 0))

            m = world(w, {(CTX, 0x70): on_map})
            buffer = m.new(RES)
            w.write(syms.va("unk_14A32C1E0"), struct.pack("<iiQ", used, total, buffer))
            w.write(syms.va("tess") + TESS_INDICES, pick.randbytes(max(count, 0) * 2 + 16))
            w.write(syms.va("tess") + TESS_INDEX_COUNT, struct.pack("<ii", count, pick.randrange(1 << 16)))
            w.write(syms.va("tess") + TESS_PRIM, struct.pack("<i", pick.randrange(3)))

        out.append({"args": [bytes(state_bytes(r, device, x40C0=struct.pack("<Q", 0x8A0080 if bound else r.choice([0, 0x1234]))))], "setup": setup})
    return out


def copy(mu):  # noted, not made: a negative count asks for more than there is
    n = reg(mu, R8)
    note(mu, "memcpy", reg(mu, RCX), reg(mu, RDX), n, mem(mu, reg(mu, RDX), n) if n < 0x100000 else None)
    return reg(mu, RCX)


def draw_tess(mu):
    note(mu, "R_DrawTessTechnique", mem(mu, reg(mu, RDX), 24), tess_counts(mu), mem(mu, syms.va("unk_14A32C1E0"), 4))


# ---- the glyphs -----------------------------------------------------------------------------------------------
def glyph_inputs():
    r = random.Random(0x141D9C510)
    out = []
    for n in [0, 0, 1, 1, 2, 3, 5, 17, 64, 64, -1]:
        for _ in range(3):
            boxes = b""
            for _ in range(max(n, 0)):
                left, top = r.randrange(2040), r.randrange(2040)
                box = [left, top, 0, left + r.randrange(1, 60), top + r.randrange(1, 60), 1]
                flaw = r.randrange(8)
                if flaw < 3:
                    box[3 + flaw] = box[flaw]
                elif flaw < 5:
                    box[flaw - 3], box[flaw] = box[flaw], box[flaw - 3]
                boxes += struct.pack("<6I", *box)

            def setup(w, n=n, boxes=boxes):
                m = world(w, {(CTX, 0x70): lambda call: call.write(call.arg(4), struct.pack("<QII", big() + 0x1000, 0x900, 0)),
                              (VIEW, 0x38): lambda call: call.out_object(0, RES) and 0})
                w.u64(syms.va("unk_150446E80"), m.new(RES))
                w.u64(syms.va("unk_1486EFAE8"), big())
                w.u64(big() + 0xA8, m.new(VIEW))
                w.u32(syms.va("unk_150446E7C"), n & 0xFFFFFFFF)
                w.write(syms.va("unk_150446E90"), boxes)

            out.append({"args": [], "setup": setup})
    return out


# ---- the 2D ---------------------------------------------------------------------------------------------------
VIEWPORT = [(0x22C0, 4), (0x22D8, 16), (0x2308, 1)]
CODE_29 = [(0x1298, 8), (0x15C0, 8), (0x198C, 12)]


def rectangle(mu):
    note(mu, "sub_141D50D80", reg(mu, RDX), low(mu, UC_X86_REG_XMM2), low(mu, UC_X86_REG_XMM3), *[stack(mu, i) & 0xFFFFFFFF for i in range(4, 11)])


def indices(name, values):
    def fake(mu):
        note(mu, name, reg(mu, RCX), low(mu, R8))
        mu.mem_write(reg(mu, RDX), struct.pack(f"<{len(values)}i", *values))
        return len(values)
    return fake


def set_viewport_flag(name, value):
    """RB_Set2D, which may leave the viewport to be sent or not"""
    inner = with_state(name, VIEWPORT)

    def fake(mu):
        inner(mu)
        mu.mem_write(reg(mu, RCX) + 0x2308, bytes([value]))
    return fake


def parts_inputs():
    r = random.Random(0x141E0A690)
    out = []
    for i in range(160):
        parts = bytearray(r.randbytes(0x1700))
        for n in range(126):
            struct.pack_into("<4i", parts, n * 16, r.choice([0, 1, 2, 3, 100, 1900, -5]), r.choice([0, 1, 2, 3, 200, 1070]),
                             r.choice([1, 5, 64, 500, 1920]), r.choice([1, 7, 64, 1080]))
        size = [r.choice([0, -1, 1, 1920, 1920, 1920]), r.choice([0, -2, 1, 1080, 1080, 1080])]
        struct.pack_into("<2i", parts, 0x1628, *size)
        cleared, drawn = [[r.randrange(126) for _ in range(r.choice(ns))] for ns in ([0, 1, 1, 2, 5, 126], [0, 1, 2, 9])]
        target, enabled, left, flag = r.randrange(110), r.random() < 0.85, r.choice([0, 6]), r.choice([0, 1])
        first, wide, high = r.choice([0, 0x7770]), r.choice([1920, 100, 3]), r.choice([1080, 90, 2])
        commands = 0x66000 if r.random() < 0.9 else 0

        def setup(w, target=target, enabled=enabled, left=left, first=first, wide=wide, high=high):
            world(w)
            w.u64(syms.va("gfx_renderTargetState"), big())
            w.write(big() + target * 0xAE0 + 0xA82, struct.pack("<HH", wide, high))
            w.write(syms.va("unk_143141908"), bytes([enabled, 0x55]))
            w.write(syms.va("tess") + TESS_INDEX_COUNT, struct.pack("<i", left))
            w.u64(syms.va("unk_1486EFAD0"), first)
            w.u64(syms.va("unk_1486EFA88"), 0x8880)
            w.u64(syms.va("unk_1486EFB40"), 0x9990)

        out.append({"args": [bytes(state_bytes(r, r.choice([CONTEXT, OTHER]))), commands, bytes(parts), r.randrange(3), target], "setup": setup,
                    "fakes": {"sub_141E0A340": indices("clear", cleared), "sub_141E0A0D0": indices("draw", drawn),
                              "?RB_Set2D@@YAXPEAD@Z": set_viewport_flag("RB_Set2D", flag)}})
    return out


PARTS_FAKES = {
    "?RB_SetRenderTarget@@YAXPEADG@Z": with_state("RB_SetRenderTarget", [], None, "h"),
    "?R_FlushViewportAndScissorUnconditional@@YAXPEAD@Z": with_state("R_Flush", VIEWPORT),
    "?RB_EndTessSurface@@YAXPEAD@Z": noted("RB_EndTessSurface"), "sub_141D50D80": rectangle,
    "sub_141D59AE0": lambda mu: (note(mu, "commands", reg(mu, RDX), low(mu, R8), mem(mu, syms.va("unk_143141908"), 2)),
                                 [note(mu, hex(at), mem(mu, reg(mu, RCX) + at, n)) for at, n in CODE_29 + VIEWPORT + [(0x80B8, 4)]])[0]}


def write_floats(w, at, r, right):
    kind = r.randrange(4)
    values = list(right)
    if kind == 1:
        values[r.randrange(4)] = 0.5
    elif kind == 2:
        values[r.randrange(4)] = float("nan")
    elif kind == 3:
        values = [v if v else -0.0 for v in values]
    w.write(at, struct.pack("<4f", *values))


def frontend_inputs():
    r = random.Random(0x141D46E40)
    out = []
    for i in range(120):
        flags = r.choice([0, 1, 2, 2, 2, 0x10, 0x20, 0x33, 0xC])
        seed = r.randrange(1 << 30)

        def setup(w, flags=flags, seed=seed):
            pick = random.Random(seed)
            m = world(w)
            state, front = syms.va(STATE), big()
            w.write(state, bytes(state_bytes(pick, pick.choice([CONTEXT, OTHER]), x40C0=struct.pack("<Q", pick.choice([0, 0x5550])))))
            write_floats(w, state + 0xE90, pick, (1, 0, 1, 1))
            write_floats(w, state + 0x470, pick, (1, 1, 0, 0))
            w.u64(syms.va("backEndData"), front)
            w.u32(front + 0xF9510, flags | pick.randrange(256) << 8)
            w.u32(front + 0xF656C, pick.choice([0, 1, 2]))
            w.u64(front + 0xF9350, pick.randrange(1 << 40))
            w.u64(front + 0xF9358, pick.choice([0, 0x12340, 0x12340]))
            w.write(syms.va("vidConfig_displayWidth"), struct.pack("<i", 1920 + pick.randrange(9)))
            w.write(syms.va("vidConfig_displayHeight"), struct.pack("<i", 1080 + pick.randrange(9)))
            w.write(syms.va("word_1486F0DA4"), struct.pack("<H", pick.randrange(110)))
            w.u64(syms.va("unk_1486EFAD0"), pick.choice([0, 0x7770]))
            w.u64(syms.va("unk_1486EFA88"), 0x8880)
            w.write(syms.va("tess") + TESS_INDEX_COUNT, struct.pack("<i", pick.choice([0, 6])))

        out.append({"args": [], "setup": setup})
    return out


def streams(mu):
    note(mu, "sub_141D45120", reg(mu, RCX), reg(mu, RDX), low(mu, R9), stack(mu, 4), stack(mu, 6) & 0xFFFFFFFF, stack(mu, 7), stack(mu, 9) & 0xFFFFFFFF)


FRONTEND_FAKES = {
    "sub_141D50380": noted("sub_141D50380", "q"), "?sub_141DF1770@@YAXPEAD0PEAX@Z": noted("sub_141DF1770", "q", "q", "q"),
    "?sub_141E0A690@@YAXPEADPEBD1HG@Z": noted("sub_141E0A690", "q", "q", "q", "i", "h"),
    "?RB_SetRenderTarget@@YAXPEADG@Z": with_state("RB_SetRenderTarget", [(0x1D58, 8)], "q", "h"),
    "sub_141E0A030": with_state("sub_141E0A030", VIEWPORT + CODE_29 + [(0x1938, 12), (0x1260, 8), (0x1588, 8)], "q", "q"),
    "sub_141D59AE0": noted("sub_141D59AE0", "q", "q", "i"), "sub_141D4FC30": noted("sub_141D4FC30", "q"),
    "?RB_EndTessSurface@@YAXPEAD@Z": noted("RB_EndTessSurface", "q"), "?sub_141D45120@@YAXPEADPEAX_KH12H12H@Z": streams,
    "?sub_141393620@@YAXPEAXPEAPEAX@Z": noted("sub_141393620", "q", "q")}


# ---- the end of a frame ---------------------------------------------------------------------------------------
REMEMBERED = [(0x1D78, 0x68), (0x4110, 8), (0x80FC, 4)]


def finish_inputs():
    r = random.Random(0x141D469A0)
    out = []
    for i in range(200):
        flags = r.choice([0, 1, 2, 2, 3, 6, 0xFFFFFFFE])
        capture, several, resolution = r.random() < 0.5, r.choice([0, 1]), r.randrange(8)
        answer = r.choice([0, 0, 1, 2, 3, -1])
        due, dvar, modified, on = r.choice([0, 0, 1]), r.choice(["none", "plain", "plain", "session"]), r.choice([0, 1]), r.choice([0, 1])
        if dvar == "none":
            due = 0  # the original writes through it
        seed = r.randrange(1 << 30)

        def setup(w, capture=capture, several=several, resolution=resolution, due=due, dvar=dvar, modified=modified, seed=seed):
            pick = random.Random(seed)
            m = world(w, {(VIEW, 0x38): lambda call: call.out_object(0, RES) and 0})
            w.write(syms.va(STATE), bytes(state_bytes(pick, CONTEXT)))
            w.u32(syms.va("unk_14A333F50"), pick.choice([1, 2]) if capture else 0)
            w.write(syms.va("unk_14A333F79"), bytes([due]))
            w.write(syms.va("unk_154896E7B"), bytes([pick.choice([0, 0, 1])]))
            w.write(syms.va("word_1486F0DA4"), struct.pack("<H", pick.randrange(110)))
            w.write(syms.va("tess") + TESS_INDEX_COUNT, struct.pack("<i", pick.choice([0, 6])))
            w.u64(syms.va("unk_1486BF6F8"), 0x4444)
            w.u32(syms.va("gfx_resolutionInUse"), resolution)
            for n, name in enumerate(("unk_1486EFDA8", "unk_1486F01C0", "unk_1486F01C8", "unk_14D818680")):
                w.u64(syms.va(name), 0x9900 + n)
            w.u64(syms.va("unk_14D818670"), m.new(RES))
            targets = big() + 0x10000
            w.u64(syms.va("gfx_renderTargetState"), targets)
            w.write(targets + 0x6D * 0xAE0 + 0xA8A, bytes([several]))
            for n in range(8):
                w.u64(targets + 0x6D * 0xAE0 + n * 0x150 + 8, m.new(VIEW))
            for n, kind in ((0, 15 if dvar == "session" else 0), (1, 0)):  # the second is the session mode's
                w.write(big() + DVARS + n * 0x100 + 0x1C, struct.pack("<iB", kind, modified if n or dvar != "session" else 1 - modified))
            w.u64(syms.va("r_ignorehwgamma"), 0 if dvar == "none" else big() + DVARS)
            w.u32(syms.va("com_sessionModeState"), pick.randrange(16))

        def session(mu):
            note(mu, "session", reg(mu, RCX), low(mu, RDX))
            return big() + DVARS + 0x100

        out.append({"args": [0x11, flags, 0x22], "setup": setup,
                    "fakes": {"Dvar_GetInt": returns(answer & 0xFFFFFFFF, "Dvar_GetInt", "q"), "Dvar_GetBool": returns(on, "Dvar_GetBool", "q"),
                              "Dvar_GetSessionModeSpecificDvarInternal": session}})
    return out


FINISH_FAKES = {
    "?RB_SetRenderTarget@@YAXPEADG@Z": with_state("RB_SetRenderTarget", REMEMBERED, "q", "h"),
    "?RB_Set2D@@YAXPEAD@Z": with_state("RB_Set2D", VIEWPORT, "q"),
    "sub_141D50790": with_state("sub_141D50790", [(0x1800, 12), (0x1190, 8), (0x14B8, 8), (0x18D8, 12), (0x1220, 8), (0x1548, 8)], "q", "q", "h"),
    "?RB_EndTessSurface@@YAXPEAD@Z": noted("RB_EndTessSurface", "q"),
    "?sub_141D457F0@@YAXPEADGEGE@Z": noted("sub_141D457F0", "q", "h", "b", "h", "b"),
    "sub_141E08180": noted("sub_141E08180", None, "i", "i"), "?sub_141D46720@@YAXXZ": noted("sub_141D46720"),
    "?sub_141D46220@@YAXXZ": noted("sub_141D46220"), "KERNEL32.dll!SetEvent": noted("SetEvent", "q")}


# ---- the menus' masks -----------------------------------------------------------------------------------------
def stencil_inputs():
    r = random.Random(0x141D52690)
    out = []
    for i in range(120):
        write, ref, kind = r.choice([0, 1, 1, 0x80]), r.choice([0, 1, 7, 255]), r.randrange(256)
        same_blend, same_depth, same_ref = (r.random() < 0.5 for _ in range(3))
        seed = r.randrange(1 << 30)
        state = state_bytes(r, r.choice([CONTEXT, OTHER]), x1D60=struct.pack("<Q", big() + 0x1000), x1D68=bytes([kind]), x1D80=struct.pack("<Q", 0xB1 if same_blend else 0xB2),
                            x1D88=struct.pack("<Q", 0xD1 if same_depth else 0xD2), x80FC=struct.pack("<I", ref if same_ref else r.choice([ref + 256, 0xFFFFFFFF])))

        def setup(w, kind=kind, seed=seed):
            pick = random.Random(seed)
            world(w)
            material, techniques, technique, stateMap = (big() + 0x1000 * n for n in (1, 2, 3, 4))
            w.u64(material + 0x278, techniques)
            w.write(techniques, bytes(0x900))
            w.u64(techniques + 0x10 + kind * 8, technique)
            w.u64(technique + 0x2C8, stateMap)
            w.write(stateMap, pick.randbytes(0x70))

        out.append({"args": [bytes(state), write, ref], "setup": setup})
    return out


STENCIL_FAKES = {"?R_HW_CreateBlendState@@YAPEAXPEBUGfxStateMap@@@Z": returns(0xB1, "blend", 0x70),
                 "?R_HW_CreateDepthStencilState@@YAPEAXPEBUGfxStateMap@@@Z": returns(0xD1, "depth", 0x70)}


# ---- textures that change -------------------------------------------------------------------------------------
def desc_with_levels(levels):
    """GetDesc gives each texture the levels of the view it came from"""
    def get_resource(call):
        va = call.out_object(0, RES)
        levels[va] = levels.get(call.obj, 1)

    def get_desc(call):
        call.write(call.arg(0), struct.pack("<11I", 64, 64, levels[call.obj], 1, 71, 1, 0, 0, 8, 0, 0))
    return {(VIEW, 0x38): get_resource, (RES, 0x50): get_desc}


def stream_inputs():
    r = random.Random(0x141D6F000)
    out = []
    for i in range(200):
        step = r.choice([-1, 0, 1, 1, 2, 5])
        old, new = r.choice([None, 1, 2, 3, 5]), r.randrange(0, 7)
        new_level, streaming, small = r.random() < 0.6, r.random() < 0.93, r.random() < 0.5
        image = bytearray(r.randbytes(0x108))
        image[0xD2] = r.choice([1, 2]) if streaming else 0
        struct.pack_into("<QQ", image, 0xA8, 0x8A0080 if old is not None else 0, 0x7777 if small else 0)

        def setup(w, old=old, new=new):
            m = world(w, desc_with_levels({0x8A0080: old, 0x8A00C0: new}))
            m.new(VIEW), m.new(VIEW), m.new(RES)

        out.append({"args": [bytes(image), step & 0xFFFFFFFF, 0x8A00C0, 0x8A0100 if new_level else 0], "setup": setup})
    return out


def pack_inputs():
    r = random.Random(0x141DA7180)
    out = []
    for i in range(160):
        image, other = bytearray(r.randbytes(0x108)), bytearray(r.randbytes(0x108))
        for at, target in ((0x8A0080, image), (0x8A00C0, other)):
            struct.pack_into("<Q", target, 0xA8, at)
            target[0xD0] = r.choice([1, 4, 9, 200])
        have = r.choice([3, 3, 3, 3, 3, 1, 2, 0])
        device = r.choice([CONTEXT, OTHER])
        first = r.choice([0, 0, 1, 3])
        w_, h_ = r.choice([4, 16, 64, 100, 3, 256, 0, -8]), r.choice([4, 32, 64, 70, 5, 0])

        def setup(w, device=device):
            m = world(w, {(VIEW, 0x38): lambda call: call.out_object(0, RES) and 0})
            m.new(VIEW), m.new(VIEW)
            w.u64(syms.va(STATE) + 0x40B8, device)

        out.append({"args": [0x99, bytes(image) if have & 1 else 0, r.randrange(4096), r.randrange(4096), r.randrange(5), bytes(other) if have & 2 else 0,
                             first, 1, 2, 3, w_ & 0xFFFFFFFF, h_ & 0xFFFFFFFF, r.choice([0, 1, 1, 3, 6, 0xFFFFFFFF]), r.choice([0, 1, 4, 9, 0xFFFFFFFF])],
                    "setup": setup})
    return out


# ---- what is made for a scene's size --------------------------------------------------------------------------
RW_TEXTURE = "?R_CreateRWTexture@@YAXPEAUGfxImage@@PEAUGfxRWTexture@@IIIHIHPEBD@Z"


def make_texture():
    inner = noted("R_CreateRWTexture", "q", "q", "i", "i", "i", "i", "i", "i", "s")

    def fake(mu):
        inner(mu)
        mu.mem_write(reg(mu, RDX), struct.pack("<Q", _MACHINES[id(mu)]._com.new(VIEW, mu)))
    return fake


SIZES = [(1920, 1080), (0, 0), (1, 1), (7, 8), (63, 65), (3840, 2160), (0x7FFFFFFF, 3), (0xFFFFFFFF, 0xFFFFFFF0)]


def size_inputs(fields, resource_there=(True, True, False), stats=lambda w: None):
    """`fields`: (address, bytes) of what the function fills, given a view already there or not."""
    r = random.Random(len(fields))
    out = []
    for index in (0, 1, 2):
        for size in SIZES:
            there, resource = r.random() < 0.6, r.choice(resource_there)

            def setup(w, there=there, resource=resource, index=index, seed=r.randrange(1 << 30)):
                pick = random.Random(seed)

                def get_resource(call):
                    if resource:
                        call.out_object(0, RES)

                def get_desc(call):
                    call.write(call.arg(0), struct.pack("<5I", 41, 4, 0, 0x1111, 0x2222))
                m = world(w, {(VIEW, 0x38): get_resource, (VIEW, 0x40): get_desc, (DEV, 0x40): lambda call: call.out_object(2, VIEW) and 0,
                              (DEV, 0x38): lambda call: call.out_object(2, VIEW) and 0})
                w.u64(syms.va("dx_device"), m.new(DEV))
                for name, stride, views in fields:
                    for at in views:
                        w.u64(syms.va(name) + index * stride + at, m.new(VIEW) if there and pick.random() < 0.7 else 0)
                stats(w)
            out.append({"args": [index, *size], "setup": setup})
    return out


def fog_world(seed):
    def fill(w):
        pick = random.Random(seed)
        w.u64(syms.va("gfx_renderTargetState"), big() + 0x10000)
        w.write(big() + 0x10000 + 0x28 * 0xAE0 + 0xA82, struct.pack("<HH", pick.choice([1920, 7, 3, 65535]), pick.choice([1080, 5, 65535])))
        w.write(syms.va("vidConfig_sceneWidth"), struct.pack("<I", pick.choice([1920, 1, 0x80000001])))
        w.write(syms.va("vidConfig_sceneHeight"), struct.pack("<I", pick.choice([1080, 3])))
        w.write(syms.va("unk_14FB7FF0F"), bytes([pick.choice([0, 0, 0, 1])]))
        w.u32(syms.va("unk_14FD0447C"), 0x5555)
        w.write(syms.va("unk_14A322650"), b"\xCC" * 0x150)
        w.write(big(), pick.randbytes(0x8000))
        w.u64(syms.va("unk_1486BF690"), 0x61)
        w.u64(syms.va("unk_1486BF7A8"), 0x62)
    return fill


def fog_inputs():
    out = []
    for seed in range(12):
        for inp in size_inputs([], stats=fog_world(seed))[seed % 3::3]:
            memory = allocator([None, None, 0, 3][seed % 4])
            before = inp["setup"]

            def setup(w, before=before, memory=memory):
                memory.reset(w.m.mu)
                before(w)
            on = {0x61: seed % 5 != 1, 0x62: seed % 7 != 2}
            out.append({"args": inp["args"], "setup": setup, "fakes": {
                "_PMem_Alloc": memory, "Dvar_GetBool": lambda mu, on=on: (note(mu, "Dvar_GetBool", reg(mu, RCX)), int(on[reg(mu, RCX)]))[1]}})
    return out


LEVELS = [0xAD0 + level * 0x18 + i * 8 for level in range(5) for i in range(3)]
CREATE_FAKES = {RW_TEXTURE: make_texture(), "?R_CreateGfxBuffer@@YAXPEAUGfxBuffer@@IPEBXHH_N2@Z": GFX_BUFFER,
                "?R_ReleaseGfxBuffer@@YAXPEAUGfxBuffer@@@Z": noted("R_ReleaseGfxBuffer", "q"),
                "?R_CreateBufferEx@@YAXPEBX0PEAPEAXH@Z": make_buffer, "sub_141DD34C0": noted("sub_141DD34C0", "q", 24, "i")}

# ---- before a zone's assets go --------------------------------------------------------------------------------
UNBIND = "?sub_1414E03E0@@YAXXZ"
MAIN = 0x1234


def unbind_inputs():
    r = random.Random(0x1414E03E0)
    out = []
    for _ in range(80):
        bound = {at: struct.pack("<Q", r.choice([0, 0x5550])) for at in ("x1DA0", "x1DA8", "x4110")}
        state = bytes(state_bytes(r, CONTEXT, **bound))
        nesting, cached, device = r.choice([0, 0, 1, 3]), r.choice([0, MAIN, MAIN, 0x99]), r.choice([0, 0x7770, 0x7770])

        def setup(w, state=state, nesting=nesting, cached=cached, device=device):
            world(w)
            w.write(syms.va(STATE), state)
            w.write(TLS_BLOCK + 0x2B0, struct.pack("<Q", cached))
            w.u64(syms.va("s_mainThreadId"), MAIN)
            w.u64(syms.va("dx_device"), device)
            w.write(syms.va("dx_remoteScreenUpdateNesting"), struct.pack("<i", nesting))

        out.append({"args": [], "setup": setup})
    return out


def end_screen(mu):
    note(mu, "end")
    at = syms.va("dx_remoteScreenUpdateNesting")
    mu.mem_write(at, struct.pack("<i", struct.unpack("<i", mu.mem_read(at, 4))[0] - 1))


UNBIND_FAKES = {
    **lock_fakes(), "KERNEL32.dll!GetCurrentThreadId": lambda mu: MAIN, "?R_EndRemoteScreenUpdate@@YAXXZ": end_screen,
    "?R_BeginRemoteScreenUpdate@@YAXXZ": noted("begin"), "?sub_141DCAC80@@YAXXZ": noted("sub_141DCAC80"),
    "?sub_141D45120@@YAXPEADPEAX_KH12H12H@Z": lambda mu: note(mu, "streams", reg(mu, RCX), reg(mu, RDX), low(mu, R9), stack(mu, 4)),
}

CASES = [
    {"symbol": UNBIND, "ret": "void", "inputs": unbind_inputs(), "fakes": UNBIND_FAKES},
    {"symbol": "?RB_EndTessSurface@@YAXPEAD@Z", "ret": "void", "inputs": end_tess_inputs(), "fakes": {
        **lock_fakes(), MEMCPY: copy, "?R_FlushViewportAndScissorUnconditional@@YAXPEAD@Z": lambda mu: note(mu, "flush", tess_counts(mu)),
        "?R_DrawTessTechnique@@YAXPEADPEBUGfxDrawPrimArgs@@@Z": draw_tess}},
    {"symbol": "?sub_141D9C510@@YAXXZ", "ret": "void", "inputs": glyph_inputs(),
     "fakes": {**lock_fakes(), MEMCPY: noted("memcpy", "q", "q", "q")}},
    {"symbol": "?sub_141E0A690@@YAXPEADPEBD1HG@Z", "ret": "void", "inputs": parts_inputs(), "fakes": PARTS_FAKES},
    {"symbol": "?sub_141D46E40@@YAXXZ", "ret": "void", "inputs": frontend_inputs(), "fakes": FRONTEND_FAKES},
    {"symbol": "?sub_141D469A0@@YAXPEAXI0@Z", "ret": "void", "inputs": finish_inputs(), "fakes": {**lock_fakes(), **FINISH_FAKES}},
    {"symbol": "?RB_SetUIStencilState@@YA_NPEADEE@Z", "ret": "char", "inputs": stencil_inputs(), "fakes": STENCIL_FAKES},
    {"symbol": "?sub_141D6F000@@YAXPEAUGfxImage@@HPEAX1@Z", "ret": "void", "inputs": stream_inputs(),
     "fakes": {**lock_fakes(), "?sub_141DA5310@@YAXPEAXE@Z": noted("sub_141DA5310", "q", "b")}},
    {"symbol": "?sub_141DA7180@@YAXPEAXPEAUGfxImage@@HHH1HHHHHHHH@Z", "ret": "void", "inputs": pack_inputs(), "fakes": lock_fakes()},
    {"symbol": "?R_InitLightingTextures@@YAXIII@Z", "ret": "void", "inputs": size_inputs([("unk_14A4FE020", 0xB48, LEVELS)], stats=lambda w: w.u64(syms.va("unk_15465F828"), 0x5555)), "fakes": CREATE_FAKES},
    {"symbol": "?R_InitLitFog@@YAXIII@Z", "ret": "void", "inputs": fog_inputs(), "fakes": CREATE_FAKES},
    {"symbol": "?FxComputeRender_Init_Size@@YAXIII@Z", "ret": "void", "inputs": size_inputs([("unk_14FB97CE0", 0x338, [0x330])]), "fakes": CREATE_FAKES},
]
