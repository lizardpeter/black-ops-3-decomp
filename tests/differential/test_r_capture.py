"""Hand-written cases for pictures going in and out of the renderer (gfx_d3d/r_capture.cpp).

Direct3D's objects and those of Windows' picture decoders are model COM objects (com.py); descriptions, pixels and buffers they
are given are noted by content. Memory comes from writable image memory filled with garbage, so what is written there is compared.

- sub_1426848D0: the texture there or not, the last size the target's or not (each side alone), the event and the frame's memory
  there or not, the size changed in each direction, sizes whose room overflows or is negative, targets with one size and with several.
- sub_142685220: whole frames and parts, enlarged and made smaller, one tile to three each way, every tile number; parts that begin
  outside the frame and between texels; no rows, no columns; both ways of reading. Rows are further apart than their pixels.
- Gfx_LoadTextureFromPng: each step failing.
- sub_141DE80C0: every call that can fail failing, one sample or more, no rows or columns, rows with and without a gap.
- sub_1423771C0: each source of the decoder's memory, a file that is none, a slot given, the first free one, none free, one past the end,
  an empty one; no image, no memory from Direct3D, a file that breaks off.
- sub_14241BB40: null arguments, short files, wrong magic and version; meshes of no vertices to eleven (the exe copies four at a time) with
  signs of every kind, zero and not a number among them, and of more than 16 bits can count; the statistics functions run for real.
"""
import random
import struct

import syms
from com import ComModel
from harness import _MACHINES
from test_r_cmdbuf import Later, big, low, note, reg
from test_r_device_layer import lock_fakes
from test_r_startup import (ADP, CTX, DEV, FAC, OUT, R8, R9, RCX, RDX, RES, UNK, VIEW, mem, noted, place, returns, stack, text)

SWC = "IDXGISwapChain"
SIGS = {(DEV, 0x28): "ppp", (DEV, 0x38): "ppp", (CTX, 0x70): "piiip", (CTX, 0x78): "pi", (CTX, 0x178): "pp", (CTX, 0x1C8): "pipii",
        (VIEW, 0x38): "p", (RES, 0x50): "p", (RES, 0x38): "p", (RES, 0x10): "", (VIEW, 0x10): "", (SWC, 0x48): "ipp",
        (FAC, 0x18): "pqiip", (FAC, 0x10): "", (ADP, 0x68): "ip", (ADP, 0x10): "", (OUT, 0x18): "pp", (OUT, 0x20): "p", (OUT, 0x10): "",
        (UNK, 0x38): "qiip", (UNK, 0x10): ""}
DUMPS = {(DEV, 0x38): {1: 24}, (SWC, 0x48): {1: 16}}
FAILED = 0x887A0005
MALLOC, FREE = "api-ms-win-crt-heap-l1-1-0.dll!malloc", "api-ms-win-crt-heap-l1-1-0.dll!free"


def world(w, results=None):
    def create_texture(call):
        desc = mem(call.mu, call.arg(0), 44)
        width, height, _, _, pixel_format = struct.unpack("<5I", desc[:20])
        init = mem(call.mu, call.arg(1), 16) if call.arg(1) else None
        pixels = mem(call.mu, struct.unpack("<Q", init[:8])[0], width * height * 4) if init else None
        note(call.mu, "texture", desc, init and init[8:], pixels, 0 if call.arg(2) < 0x140000000 else call.arg(2))
        call.out_object(2, RES)
        return 0

    def create_view(call):
        call.out_object(2, VIEW)
        return 0

    def get_resource(call):
        call.out_object(0, RES)

    m = ComModel(SIGS, {(DEV, 0x28): create_texture, (DEV, 0x38): create_view, (VIEW, 0x38): get_resource, **(results or {})}, DUMPS)
    m.install(w.m)
    w.u64(syms.va("dx_device"), m.new(DEV))
    w.u64(syms.va("dx_context"), m.new(CTX))
    w.u64(syms.va("dx_swapChain"), m.new(SWC))
    return m


def mapping(pitch, at=None, hr=0):
    def run(call):
        call.write(call.arg(4), struct.pack("<QII", 0 if at == 0 else big() + 0x10000, pitch, 0x5A5A))
        return hr
    return run


# ---- the video capture ----------------------------------------------------------------------------------------
def begin_inputs():
    r = random.Random(0x1426848D0)
    out = []
    for i in range(160):
        target = (r.choice([0, 1280, 1920, 0xFFFF]), r.choice([0, 720, 1080, 0xFFFF]))
        last = r.choice([target, target, (target[0], 5), (5, target[1]), (640, 360)])
        size = r.choice([last, last, (last[0], last[1] + 1), (last[0] + 1, last[1]), (0x7FFFFFFF, 2), (-40, 7), (-38, 7), (-17, -17), (0x10000, 0xFFFF), (3, 6)])
        sized, resolution, texture, event, room = r.choice([0, 1, 0x80]), r.randrange(8), i % 2, i % 3, i % 5

        def setup(w, target=target, last=last, sized=sized, resolution=resolution, texture=texture, event=event, room=room):
            m = world(w)
            w.u64(syms.va("gfx_renderTargetState"), big())
            w.u32(syms.va("gfx_resolutionInUse"), resolution)
            at = big() + 10 * 0xAE0
            w.write(at, random.Random(9).randbytes(0xAE0))
            w.write(at + 0xA8A, bytes([sized]))
            w.write(at + (resolution if sized else 0) * 0x150, struct.pack("<HH", *target))
            w.write(syms.va("unk_14D818660"), struct.pack("<4i", *last, 0x77, 0x78))
            w.u64(syms.va("unk_14D818670"), m.new(RES) if texture else 0)
            w.write(syms.va("unk_14D818678"), bytes([event > 0]))
            w.u64(syms.va("unk_14D818680"), 0x4444)
            w.u64(syms.va("unk_14D818688"), 0x5555 if room else 0)
            w.write(syms.va("unk_14D818690"), b"\xCC" * 0x20)

        out.append({"args": [*size, r.randrange(1 << 32), r.randrange(1 << 32), r.randrange(1 << 32), r.randrange(1 << 32), ("f", r.random())],
                    "setup": setup})
    return out


def read_inputs():
    r = random.Random(0x142685220)
    out = []

    def add(width, height, x, y, region_width, region_height, tile_x, tile_y, filtered):
        pitch = 64 * 4 + r.choice([0, 4, 60])
        tile = r.randrange(1 << 30)

        def setup(w, pitch=pitch, seed=tile):
            m = world(w, {(CTX, 0x70): mapping(pitch)})
            w.write(big() + 0x10000, random.Random(seed).randbytes(0x2800))
            w.u64(syms.va("unk_14D818670"), m.new(RES))
            w.u64(syms.va("unk_14D818680"), 0x4444)

        before = r.choice([bytes(0x1000), r.randbytes(0x1000)])
        out.append({"args": [before, width, height, ("f", x), ("f", y), ("f", region_width), ("f", region_height), tile_x, tile_y, 0x1234, filtered],
                    "setup": setup})

    for filtered in (0, 1, 0x80):
        add(8, 6, 0, 0, 8, 6, 0, 0, filtered)
        add(8, 6, 0.25, 0.75, 8, 6, 0, 0, filtered)
        add(0, 6, 0, 0, 8, 6, 0, 0, filtered)
        add(8, 0, 0, 0, 8, 6, 0, 0, filtered)
        add(-1, 6, 0, 0, 8, 6, 1, 1, filtered)
        add(6, -1, 0, 0, 8, 6, 1, 1, filtered)
        for tile_y in range(3):
            for tile_x in range(3):
                add(15, 9, 2, 1, 6, 4, tile_x, tile_y, filtered)
                add(16, 5, 1.5, 0.5, 7.5, 4.5, tile_x, tile_y, filtered)
        for _ in range(70):
            tiles = r.choice([1, 1, 2, 3])
            region = r.uniform(3, 9), r.uniform(3, 9)
            size = (max(1, int(region[0] * tiles * r.uniform(0.3, 1))), max(1, int(region[1] * r.choice([1, tiles]) * r.uniform(0.3, 1))))
            x, y = r.choice([0, r.uniform(0, 5), -r.random() * 3]), r.choice([0, r.uniform(0, 5), r.randrange(9)])
            # left of the first row's first texel the offset, unsigned, is 4 GB off: the original faults
            add(*size, x, max(y, 1) if x < 0 else y, *region, r.randrange(tiles), r.randrange(tiles), filtered)
    return out


# ---- pictures -------------------------------------------------------------------------------------------------
def picture_inputs(given=None):
    """`given`: (the step that fails or None, width, height) for each case, for the enhanced build's test too."""
    r = random.Random(0x1421F0A70)
    out = []
    for i, fails in enumerate([c[0] for c in given] if given else [None, "create", "file", "frame", "convert", "size", "copy"] * 5):
        width, height = given[i][1:] if given else r.choice([(1, 1), (4, 3), (7, 2), (0, 5), (16, 9)])
        good = r.choice([0, 1])  # S_FALSE is no failure

        def hr(step, fails=fails, good=good):
            return FAILED if step == fails else good

        def step(name, kind, argument, hr=hr):
            def run(call):
                if name == "file":
                    note(call.mu, "path", mem(call.mu, call.arg(0), 32))
                if not hr(name) & 1 << 31:
                    call.out_object(argument, kind)
                return hr(name)
            return run

        def size(call, width=width, height=height, hr=hr):
            call.write(call.arg(0), struct.pack("<I", width))
            call.write(call.arg(1), struct.pack("<I", height))
            return hr("size")

        def pixel_format(call):
            note(call.mu, "format", mem(call.mu, call.arg(0), 16))
            call.write(call.arg(0), b"\x99" * 16)

        def copy(call, seed=i, hr=hr):
            call.write(call.arg(3), random.Random(seed).randbytes(call.arg(2)))
            return hr("copy")

        def setup(w, step=step, size=size, pixel_format=pixel_format, copy=copy):
            w.m.wic = world(w, {(FAC, 0x18): step("file", ADP, 4), (ADP, 0x68): step("frame", OUT, 1), (OUT, 0x18): size, (OUT, 0x20): pixel_format,
                                (UNK, 0x38): copy})

        def widen(mu):
            source = text(mu, reg(mu, R9))
            note(mu, "mbstowcs_s", source, reg(mu, R8), stack(mu, 4))
            mu.mem_write(reg(mu, RDX), source.decode().encode("utf-16-le") + bytes(2))

        def factory(mu, hr=hr):
            note(mu, "CoCreateInstance", mem(mu, reg(mu, RCX), 16), reg(mu, RDX), low(mu, R8), mem(mu, reg(mu, R9), 16))
            if not hr("create") & 1 << 31:
                mu.mem_write(stack(mu, 4), struct.pack("<Q", _MACHINES[id(mu)].wic.new(FAC, mu)))
            return hr("create")

        def convert(mu, hr=hr):
            m = _MACHINES[id(mu)]
            note(mu, "WICConvertBitmapSource", mem(mu, reg(mu, RCX), 16), m.wic.objects[reg(mu, RDX)])
            if not hr("convert") & 1 << 31:
                mu.mem_write(reg(mu, R8), struct.pack("<Q", m.wic.new(UNK, mu)))
            return hr("convert")

        out.append({"args": [b"C:/mods/some/previewimage.png\0"], "setup": setup, "fakes": {
            "api-ms-win-crt-convert-l1-1-0.dll!mbstowcs_s": widen, "ole32.dll!CoCreateInstance": factory,
            "WindowsCodecs.dll!WICConvertBitmapSource": convert, "??_U@YAPEAX_K@Z": lambda mu: (note(mu, "new", reg(mu, RCX)), big() + 0x100)[1],
            "??_V@YAXPEAX@Z": noted("delete", "q")}})
    return out


# ---- screenshots ----------------------------------------------------------------------------------------------
def screenshot_inputs():
    r = random.Random(0x141DE80C0)
    out = []
    cases = [dict(samples=s, fails=f) for s in (1, 4) for f in (None, "buffer", "first", "second", "map", "none")] * 3
    for i, c in enumerate(cases):
        width, height = r.choice([(5, 3), (8, 8), (1, 6), (0, 4), (4, 0), (-2, 3), (3, -1)]) if i >= 12 else (6, 4)
        gap = r.choice([0, 8, 0x40])
        count = {}

        def describe(call, c=c, count=count):
            n = count["desc"] = count.get("desc", 0) + 1
            call.write(call.arg(0), struct.pack("<11I", 6 + n, 4, 1, 1, 0x1C + n, c["samples"] if n == 1 else 1, 2 + n, 0x31, 0x28 + n, 0x33, 0x34 + n))

        def buffer(call, c=c):
            if c["fails"] != "buffer":
                call.out_object(2, RES)
            return FAILED if c["fails"] == "buffer" else 0

        def texture(call, c=c, count=count):
            n = count["texture"] = count.get("texture", 0) + 1
            note(call.mu, "texture", mem(call.mu, call.arg(0), 44), call.arg(1))
            fails = c["fails"] == ("first" if n == 1 else "second")
            if not fails and not (c["fails"] == "none" and n == (1 if c["samples"] == 1 else 2)):
                call.out_object(2, RES)
            return FAILED if fails else 0

        def setup(w, c=c, count=count, describe=describe, buffer=buffer, texture=texture, pitch=max(width, 0) * 4 + gap):
            count.clear()
            world(w, {(SWC, 0x48): buffer, (RES, 0x50): describe, (DEV, 0x28): texture,
                      (CTX, 0x70): mapping(pitch, hr=FAILED if c["fails"] == "map" else 0)})
            w.write(big() + 0x10000, random.Random(3).randbytes(0x2000))

        out.append({"args": [11, 22, width, height, 33, bytes(0x400)], "setup": setup})
    return out


# ---- thumbnails -----------------------------------------------------------------------------------------------
def thumbnail_inputs():
    r = random.Random(0x1423771C0)
    out = []
    cases = [dict(mode=m, there=t, menu=u, running=v) for m, t, u, v in
             ((2, 0, 1, 1), (2, 1, 0, 0), (0, 1, 1, 1), (1, 0, 0, 1), (3, 0, 1, 0), (0, 1, 1, 1))]
    cases += [dict(jpeg=0), dict(slot=3), dict(slot=31), dict(slot=32), dict(slot=7, empty=True), dict(slot=-5), dict(used=5), dict(used=31), dict(used=32),
              dict(image=0), dict(image=0, used=2), dict(pixels=0), dict(pixels=0, slot=4), dict(decoded=0), dict(decoded=0, slot=0), dict(slot=0),
              dict(gone=True), dict(gone=True, decoded=0)]
    for c in cases * 2:
        def setup(w, c=c):
            m = w.m.wic = world(w, {(CTX, 0x70): mapping(0x123, at=c.get("pixels")), (RES, 0x50): lambda call: call.write(
                call.arg(0), struct.pack("<11I", *range(100, 111)))})
            w.u32(syms.va("cl_gamestateMode"), c.get("mode", 0))
            w.write(syms.va("s_runningUILevel"), bytes([c.get("running", 1)]))
            w.write(syms.va("unk_149ABF738"), bytes([c.get("there", 0)]))
            w.u64(syms.va("unk_149ABF730"), 0x111100000000)
            w.u64(syms.va("unk_1599AE178"), 0x222200000000)
            w.u64(syms.va("ui_level_sv"), 0x3330)
            w.write(syms.va("unk_1490FFD78"), b"\xCC" * 0x18)
            w.u64(syms.va("unk_1490FFE90"), big())  # one past the slots
            for i in range(33):
                at = big() + i * 0x178
                w.write(at, random.Random(i).randbytes(0x178))
                w.u64(at + 0xA8, m.new(VIEW))
            for i in range(32):
                there = i < c.get("used", 0) or i == c.get("slot") and not c.get("empty")
                w.u64(syms.va("unk_1490FFD90") + i * 8, big() + i * 0x178 if there else 0)

        def begin(mu, c=c):
            note(mu, "open", reg(mu, RCX), low(mu, RDX))
            for at, value in ((reg(mu, R8), 320), (reg(mu, R9), 180), (stack(mu, 4), 0x1C)):
                mu.mem_write(at, struct.pack("<I", value))
            return c.get("jpeg", 0x6EED0000000000)

        def decode(mu, c=c):
            note(mu, "decode", reg(mu, RCX), reg(mu, RDX), low(mu, R8), low(mu, R9), struct.unpack("<Q", mem(mu, syms.va("unk_1490FFE90"), 8))[0])
            if c.get("gone"):
                mu.mem_write(syms.va("unk_1490FFE90"), bytes(8))
            return 0x5500 | c.get("decoded", 1)

        def create(mu, c=c):
            note(mu, "create", low(mu, RCX), low(mu, RDX), low(mu, R8), low(mu, R9), text(mu, stack(mu, 4)))
            return c.get("image", big() + 32 * 0x178)

        def print_name(mu):
            note(mu, "sprintf", text(mu, reg(mu, RDX)), text(mu, reg(mu, R8)), low(mu, R9))
            mu.mem_write(reg(mu, RCX), text(mu, reg(mu, R8)) + b"%02d\0" % low(mu, R9))

        thumbnail = bytearray(r.randbytes(0x48))
        struct.pack_into("<i", thumbnail, 0x38, c.get("slot", -1))
        struct.pack_into("<i", thumbnail, 4, 3)
        out.append({"args": [0x99, bytes(thumbnail)], "setup": setup, "fakes": {
            "sub_141DAE450": begin, "sub_141DAE720": decode, "sub_141DAE8F0": noted("close", "q"),
            "?R_CodeImage_Create@@YAPEAUGfxCodeImage@@IIHIPEBD@Z": create, "sprintf": print_name,
            "Dvar_GetBool": returns(c.get("menu", 1), "Dvar_GetBool", "q")}})
    return out


# ---- models from files ----------------------------------------------------------------------------------------
ROOM, ROOM_SIZE = 0x10000000, 0x800000   # the file, and what is allocated: too much to compare byte by byte like image memory


def model_inputs():
    r = random.Random(0x14241BB40)
    out = []
    signs = [0.0, -0.0, 1.0, -1.0, float("nan"), float("inf"), -float("inf"), 1e-40, -1e-40]
    cases = [dict(count=n) for n in (*range(12), 3, 4, 5, 6, 7, 8)]
    cases += [dict(size=0x1F), dict(size=0x20), dict(size=0), dict(magic=b"BO3-UGC!"), dict(magic=b"XO3-UGC "), dict(version=0x100), dict(version=0x10101),
              dict(model=0), dict(file=0), dict(count=0x10005)]
    for c in cases:
        count = c.get("count", 5)
        data = c.get("magic", b"BO3-UGC ") + struct.pack("<I", c.get("version", 0x101)) + r.randbytes(24) + struct.pack("<I", count)
        for i in range(count):
            data += r.randbytes(12) + struct.pack("<f", signs[r.randrange(len(signs))]) + r.randbytes(16)
        for _ in range(2):
            width, height = r.choice([(1, 1), (4, 2), (3, 5), (0, 3)])
            data += struct.pack("<II", width, height) + r.randbytes(width * height * 4)
        state = {}

        def setup(w, state=state, data=data):
            state.clear()
            world(w)
            if not hasattr(w.m, "model_room"):
                w.m.mu.mem_map(ROOM, ROOM_SIZE)
                w.m.model_room = True
            w.m.mu.mem_write(ROOM, data)
            w.m.mu.mem_write(ROOM + ROOM_SIZE // 2, b"\xCC" * 0x4000)
            w.write(big(), random.Random(1).randbytes(0x4000))
            model, lod, surface, buffers, materials = (big() + 0x100 * (2 * i + 1) for i in range(5))
            w.u64(model + 0x88, lod)
            w.u64(lod + 0x68, surface)
            w.u64(lod + 0x70, buffers)
            w.u64(model + 0xC8, materials)
            w.u64(materials + 8, materials + 0x20)
            w.u64(materials + 0x20, materials + 0x40)
            w.u64(materials + 0x40 + 0x280, materials + 0x300)
            w.u64(materials + 0x300, materials + 0x400)

        def allocate(name, state=state):
            def run(mu):
                size, at = reg(mu, RCX), state.get("at", ROOM + ROOM_SIZE // 2)
                state["at"] = at + (size + 31 & ~15)
                note(mu, name, size)
                return at
            return run

        def buffer(mu):
            desc, init = mem(mu, reg(mu, RCX), 24), mem(mu, reg(mu, RDX), 16)
            note(mu, "R_CreateBufferEx", desc, init[8:], mem(mu, struct.unpack("<Q", init[:8])[0], struct.unpack("<I", desc[:4])[0]), place(mu, reg(mu, R8)),
                 low(mu, R9))
            mu.mem_write(reg(mu, R8), struct.pack("<Q", 0xB0F0000 + len(_MACHINES[id(mu)].observed)))

        out.append({"args": [Later(lambda: big() + 0x100) if c.get("model", 1) else 0, ROOM if c.get("file", 1) else 0, c.get("size", len(data))],
                    "setup": setup, "fakes": {
            MALLOC: allocate("malloc"), FREE: noted("free", "q"), "??_U@YAPEAX_K@Z": allocate("new"), "??_V@YAXPEAX@Z": noted("delete", "q"),
            "?R_CreateBufferEx@@YAXPEBX0PEAPEAXH@Z": buffer, "sub_141DD34C0": noted("sub_141DD34C0", "q", 24, "i")}})
    return out


CASES = [
    {"symbol": "?sub_1426848D0@@YA_NHHHHHHM@Z", "ret": "char", "inputs": begin_inputs(),
     "fakes": {"KERNEL32.dll!CreateEventA": returns(0x808, "CreateEventA", "q", "i", "i", "q"), MALLOC: returns(0x9000, "malloc", "q"),
               FREE: noted("free", "q")}},
    {"symbol": "?sub_142685220@@YAXPEAEHHMMMMHHPEAXD@Z", "ret": "void", "inputs": read_inputs(), "limit": 20_000_000,
     "fakes": {**lock_fakes(), "KERNEL32.dll!WaitForSingleObject": returns(0, "WaitForSingleObject", "q", "i")}},
    {"symbol": "?Gfx_LoadTextureFromPng@@YAPEAXPEBD@Z", "ret": "int64", "inputs": picture_inputs(),
     "fakes": {**lock_fakes(), "sub_141DD3220": noted("sub_141DD3220", "q", 44, "i")}},
    {"symbol": "?sub_141DE80C0@@YA_NHHHHHPEAE@Z", "ret": "char", "inputs": screenshot_inputs(), "fakes": lock_fakes()},
    {"symbol": "?sub_1423771C0@@YAXPEAXPEAUGfxThumbnail@@@Z", "ret": "void", "inputs": thumbnail_inputs(), "fakes": lock_fakes()},
    {"symbol": "?sub_14241BB40@@YAXPEADPEBUUgcModelFile@@_K@Z", "ret": "void", "inputs": model_inputs(), "limit": 20_000_000, "fakes": lock_fakes()},
]
