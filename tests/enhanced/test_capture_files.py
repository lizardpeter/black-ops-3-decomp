"""P0078 to P0082: pictures and models from outside the fastfiles, and pictures of the screen (enhanced/gfx_d3d/r_capture.cpp).

Memory that code must not leave lies at the end of a mapped piece with nothing after it: a read or write past it is a fault.

- Model files (B0136, B0142): cut off at every length; counts, sizes and offsets that overflow; some thousand files with a few bytes
  changed. What must be loaded and what refused is decided by a check written for the test. The original faults on, or uses, what the enhanced one
  refuses, and both make the same of a good file.
- Thumbnails (B0137, B0138): a slot used again for a wider, taller, smaller and equal picture.
- The video capture (B0139, B0140): textures of the right and wrong size; parts at the edge of the frame and past it.
- Screenshots (B0141): larger and smaller than the window.
"""
import math
import random
import struct

import syms
import test_r_capture as C
from com import ComModel
from harness import _MACHINES
from test_r_cmdbuf import big, low, note, reg
from test_r_device_layer import lock_fakes
from test_r_startup import CTX, DEV, R8, R9, RCX, RDX, RES, VIEW, mem, noted, returns, stack

MODEL = "?sub_14241BB40@@YAXPEADPEBUUgcModelFile@@_K@Z"
THUMBNAIL = "?sub_1423771C0@@YAXPEAXPEAUGfxThumbnail@@@Z"
BEGIN = "?sub_1426848D0@@YA_NHHHHHHM@Z"
READ = "?sub_142685220@@YAXPEAEHHMMMMHHPEAXD@Z"
SCREENSHOT = "?sub_141DE80C0@@YA_NHHHHHPEAE@Z"
CREATE_BUFFER = "?R_CreateBufferEx@@YAXPEBX0PEAPEAXH@Z"
PIECES, PIECE = 0x20000000, 0x400000  # each piece is mapped but for its last page


def map_pieces(machine):
    if not getattr(machine, "capture_pieces", False):
        for i in range(12):
            machine.mu.mem_map(PIECES + i * PIECE, PIECE - 0x1000)
        machine.capture_pieces = True


def at_end(i, size):
    return PIECES + (i + 1) * PIECE - 0x1000 - size


class Memory:
    """malloc and new: each at the end of its own piece, and everything must be given back."""
    def __init__(self):
        self.sizes, self.live, self.next = {}, set(), 0

    def reset(self):
        self.__init__()

    def allocate(self, mu):
        size = reg(mu, RCX)
        at = at_end(2 + self.next % 10, size + 15 & ~15) + (-size & 15)  # the end is exact; then the start isn't aligned
        self.next += 1
        self.sizes[at] = size
        self.live.add(at)
        return at

    def release(self, mu):
        if reg(mu, RCX):
            self.live.remove(reg(mu, RCX))

    def fakes(self):
        return {C.MALLOC: self.allocate, C.FREE: self.release, "??_U@YAPEAX_K@Z": self.allocate, "??_V@YAXPEAX@Z": self.release}


# ---- model files -----------------------------------------------------------------------------------------------
def model_file(count=6, sizes=((4, 2), (3, 5)), seed=1, bounds=(-1.0, -2.0, -3.0, 4.0, 5.0, 6.0), magic=b"BO3-UGC ", version=0x101):
    r = random.Random(seed)
    data = magic + struct.pack("<I6fI", version, *bounds, count)
    for _ in range(count):
        data += struct.pack("<4f", *[r.uniform(-9, 9) for _ in range(4)]) + r.randbytes(16)
    for width, height in sizes:
        data += struct.pack("<II", width, height) + r.randbytes(width * height * 4)
    return data


def is_good(data):
    """By reading the file from the front with sizes that can't overflow."""
    if len(data) < 0x28 or data[:8] != b"BO3-UGC " or struct.unpack_from("<I", data, 8)[0] != 0x101:
        return False
    if not all(math.isfinite(x) for x in struct.unpack_from("<6f", data, 12)):
        return False
    count, = struct.unpack_from("<I", data, 0x24)
    if not 1 <= count <= 0xFFFF:
        return False
    rest = data[0x28:]
    if len(rest) < count * 32:
        return False
    rest = rest[count * 32:]
    for _ in range(2):
        if len(rest) < 8:
            return False
        width, height = struct.unpack_from("<II", rest)
        if not (1 <= width <= 16384 and 1 <= height <= 16384) or len(rest) - 8 < width * height * 4:
            return False
        rest = rest[8 + width * height * 4:]
    return True


ROOM = 0x1C00
NAMES = "model lod surface mesh materials material images".split()


def load(env, data, original=False, size=None, old=None, flags=2, fail=None, missing=None):
    """What loading the file gives: the fault or None, the textures, the buffers, what was released, and what is in the model after."""
    map_pieces(env.machine)
    memory = Memory()
    made, got = [], {"textures": [], "buffers": [], "stats": [], "forgotten": [], "released": [], "synced": 0}
    where = {}
    calls = {"texture": 0, "view": 0, "buffer": 0}

    def fails(what):
        calls[what] += 1
        return fail == (what, calls[what])

    def create_texture(call):
        desc = struct.unpack("<11I", mem(call.mu, call.arg(0), 44))
        pixels, pitch, _ = struct.unpack("<QII", mem(call.mu, call.arg(1), 16))
        if not (0 < desc[0] <= 16384 and 0 < desc[1] <= 16384) or fails("texture"):
            return 0x80070057
        got["textures"].append((desc, pitch, mem(call.mu, pixels, desc[0] * desc[1] * 4)))
        made.append(call.out_object(2, RES))
        return 0

    def create_view(call):
        if fails("view"):
            return 0x8007000E
        made.append(call.out_object(2, VIEW))
        return 0

    def release(call):
        got["released"].append(call.model.objects[call.obj][1])

    def buffer(mu):
        desc = struct.unpack("<6I", mem(mu, reg(mu, RCX), 24))
        got["buffers"].append((desc, mem(mu, struct.unpack("<Q", mem(mu, reg(mu, RDX), 8))[0], desc[0])))
        new = 0 if fails("buffer") else w_model[0].new(RES, mu)
        made.append(new)
        mu.mem_write(reg(mu, R8), struct.pack("<Q", new))

    w_model = [None]

    def setup(w):
        memory.reset()
        m = w_model[0] = ComModel(C.SIGS, {(DEV, 0x28): create_texture, (DEV, 0x38): create_view, (RES, 0x10): release, (VIEW, 0x10): release})
        m.install(w.m)
        w.u64(syms.va("dx_device"), m.new(DEV))
        w.m.mu.mem_write(at_end(0, len(data)), data)
        w.write(big(), bytes(ROOM))
        for i, name in enumerate(NAMES):
            where[name] = big() + 0x400 * i
        w.u64(where["model"] + 0x88, where["lod"])
        w.u64(where["lod"] + 0x68, where["surface"])
        w.u64(where["lod"] + 0x70, where["mesh"])
        w.u64(where["model"] + 0xC8, where["materials"])
        w.u64(where["materials"] + 8, where["materials"] + 0x20)
        w.u64(where["materials"] + 0x20, where["material"])
        w.u64(where["material"] + 0x280, where["material"] + 0x300)
        w.u64(where["material"] + 0x300, where["images"])
        w.u32(where["mesh"], flags)
        if old:
            for at in (where["mesh"] + 0x30, where["mesh"] + 0x38, where["mesh"] + 0x40, where["mesh"] + 0x48):
                w.u64(at, m.new(RES))
            for i in range(2):
                w.u64(where["images"] + i * 0x108 + 0xA8, m.new(VIEW) if old != "stand-in" else big() + 2 * ROOM)
        if missing:
            name, offset = missing
            w.u64(where[name] + offset, 0)

    def sync(mu):
        got["synced"] += 1

    fakes = {**memory.fakes(), **lock_fakes(), CREATE_BUFFER: buffer,
             "sub_141DD34C0": lambda mu: got["stats"].append((reg(mu, RCX), low(mu, R8))),
             "sub_141DD3220": lambda mu: got["stats"].append((reg(mu, RCX), low(mu, R8))),
             "sub_141DD3730": lambda mu: (got["forgotten"].append((w_model[0].objects.get(reg(mu, RCX), (0, reg(mu, RCX)))[1], low(mu, RDX))), 0)[1],
             "R_SyncRenderThread": sync}
    value, _, writes, _ = env.call(MODEL, [syms_later(where), at_end(0, len(data)), len(data) if size is None else size], "void", setup, fakes,
                                   original=original, limit=20_000_000)
    lo, hi = big(), big() + ROOM
    got.update(fault=value, wrote={a - lo: b for a, b in writes.items() if lo <= a < hi}, made=made, live=set(memory.live), where=dict(where),
               objects=dict(w_model[0].objects))
    return got


def syms_later(where):
    return C.Later(lambda: big())


def untouched(got):
    return got["fault"] is None and not got["wrote"] and not got["textures"] and not got["buffers"] and not got["live"]


def field(got, name, offset, n=8):
    at = got["where"][name] - big() + offset
    return int.from_bytes(b"".join(got["wrote"][at + i] for i in range(n)), "little")


def check_loaded(got, data):
    assert got["fault"] is None and not got["live"], got["fault"]
    count, = struct.unpack_from("<I", data, 0x24)
    at = 0x28 + count * 32
    for desc, pitch, pixels in got["textures"]:
        width, height = struct.unpack_from("<II", data, at)
        assert desc[:2] == (width, height) and pitch == width * 4 and pixels == data[at + 8:at + 8 + width * height * 4]
        at += 8 + width * height * 4
    assert len(got["textures"]) == 2 and [d[0] for d, _ in got["buffers"]] == [count * 12, count * 16, count * 12, count * 2]
    positions = b"".join(data[0x28 + i * 32:0x28 + i * 32 + 12] for i in range(count))
    assert got["buffers"][0][1] == positions and got["buffers"][3][1] == struct.pack(f"<{count}H", *range(count))
    views = [va for va in got["made"] if got["objects"][va][0] == VIEW]
    buffers = [va for va in got["made"] if got["objects"][va][0] == RES][2:]
    assert [field(got, "images", 0xA8), field(got, "images", 0x108 + 0xA8)] == views[::-1]
    assert [field(got, "mesh", 0x30 + i * 8) for i in range(4)] == buffers
    assert field(got, "mesh", 4, 4) == field(got, "mesh", 0xC, 4) == count
    assert field(got, "surface", 4, 2) == count and field(got, "surface", 6, 2) == count // 3
    assert got["stats"] == [(v, 0) for v in views] + [(b, 2) for b in buffers], "statistics by view"


def test_model_file_loaded_as_the_original_does(env):
    for count, sizes in ((1, ((1, 1), (1, 1))), (2, ((4, 2), (3, 5))), (6, ((4, 2), (3, 5))), (11, ((16, 1), (1, 16))), (301, ((33, 7), (8, 8)))):
        data = model_file(count, sizes, seed=count)
        want, got = load(env, data, original=True), load(env, data)
        assert is_good(data)
        assert want["textures"] == got["textures"] and want["buffers"] == got["buffers"]
        check_loaded(got, data)
        pointers = {got["where"][n] - big() + o + i for n, o in [("mesh", 0x30 + k * 8) for k in range(4)] + [("images", 0xA8), ("images", 0x1B0)]
                    for i in range(8)}
        rest = lambda g: {a: b for a, b in g["wrote"].items() if a not in pointers}
        assert rest(want) == rest(got)


def test_model_file_with_most_vertices(env):
    data = model_file(0xFFFF, ((1, 1), (1, 1)))
    check_loaded(load(env, data), data)
    assert untouched(load(env, model_file(0x10000, ((1, 1), (1, 1)))))


def test_model_file_cut_off_is_refused(env):
    data = model_file(3, ((2, 2), (3, 1)))
    for n in range(len(data)):
        assert untouched(load(env, data[:n])), n
    # the size is what counts, not what happens to be in memory after the file
    for n in range(len(data)):
        assert untouched(load(env, data, size=n)), n
    used = [n for n in range(0x28, len(data)) if load(env, data[:n], original=True)["fault"]]
    assert len(used) == len(data) - 0x28, "the original reads past the end of every one"


def test_model_file_with_counts_that_overflow_is_refused(env):
    base = model_file(6)
    texture = 0x28 + 6 * 32
    second = texture + 8 + 4 * 2 * 4
    bad = [(0x24, struct.pack("<I", n)) for n in (0, 7, 8, 0x10000, 0x10006, 0x08000000, 0x08000006, 0x10000006, 0x15555556, 0x7FFFFFFF, 0x80000006, 0xFFFFFFFF)]
    for at in (texture, second):
        # width * height * 4 is a small number or 0 in 32 bits for some of these
        for size in ((0, 2), (4, 0), (0x10000, 0x10000), (0x40000000, 1), (0x40000001, 1), (1, 0x40000000), (0x80000000, 2), (0x20000, 0x8000), (16385, 1), (1, 16385),
                     (16384, 16384), (0xFFFFFFFF, 0xFFFFFFFF), (0x80000000, 0x80000000), (0xFFFFFFFF, 1), (5, 0xCCCCCCCD)):
            bad.append((at, struct.pack("<II", *size)))
    for value in (float("nan"), float("inf"), -float("inf")):
        bad += [(12 + i * 4, struct.pack("<f", value)) for i in range(6)]
    bad += [(0, b"C"), (7, b"\0"), (8, b"\2"), (11, b"\1")]
    for at, change in bad:
        data = base[:at] + change + base[at + len(change):]
        assert not is_good(data) and untouched(load(env, data)), (at, change)
    assert untouched(load(env, b"")) and untouched(load(env, model_file(0)))
    for size in ((16385, 1), (1, 16385)):  # all there, but no texture is this large
        assert untouched(load(env, model_file(2, (size, (1, 1))))) and untouched(load(env, model_file(2, ((1, 1), size))))
    check_loaded(load(env, model_file(2, ((16384, 1), (1, 16384)))), model_file(2, ((16384, 1), (1, 16384))))


def test_model_files_damaged_at_random(env):
    r = random.Random(0x14241BB40)
    base = [model_file(6), model_file(1, ((1, 1), (1, 1))), model_file(9, ((5, 3), (2, 9)))]
    numbers = (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0x7F, 0xFF, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x40000000, 0x08000000)
    loaded = refused = 0
    for _ in range(1500):
        data = bytearray(r.choice(base))
        count, = struct.unpack_from("<I", data, 0x24)
        first = 0x28 + count * 32
        width, height = struct.unpack_from("<II", data, first)
        fields = [8, 0x24, first, first + 4, first + 8 + width * height * 4, first + 12 + width * height * 4]
        for _ in range(r.choice([1, 1, 2, 4])):
            kind = r.randrange(5)
            if kind in (1, 2) and len(data) < fields[-1] + 4:
                continue
            if kind == 0:
                data[r.randrange(len(data))] = r.randrange(256)
            elif kind == 1:
                struct.pack_into("<I", data, r.choice(fields), r.choice(numbers))
            elif kind == 2:
                struct.pack_into("<I", data, r.choice(fields), r.randrange(1 << r.randrange(1, 33)))
            elif kind == 3:
                data += r.randbytes(r.randrange(64))
            elif len(data) > 0x60:
                del data[len(data) - r.randrange(1, 40):]
        data = bytes(data)
        got = load(env, data)
        if is_good(data):
            check_loaded(got, data)
            loaded += 1
        else:
            assert untouched(got), data.hex()
            refused += 1
    assert loaded > 300 and refused > 300


def test_model_loaded_over_another_releases_it(env):
    data = model_file()
    # objects are numbered as they are made: the device 1, the buffers 2 to 5 and the images' views 6 and 7
    got = load(env, data, old=True)
    check_loaded(got, data)
    assert got["synced"] == 1, "the render thread is done with them"
    assert got["forgotten"] == [(2, 2), (3, 2), (4, 2), (5, 2), (6, 0), (7, 0)]
    textures = [got["objects"][va][1] for va in got["made"][:4:2]]
    assert sorted(got["released"]) == sorted([2, 3, 4, 5, 6, 7, *textures])
    want = load(env, data, original=True, old=True)
    assert not set(range(2, 8)) & set(want["released"])
    # a blend buffer that isn't the mesh's stays, and so do addresses that only stand for textures
    got = load(env, data, old="stand-in", flags=2 | 8)
    check_loaded(got, data)
    assert got["forgotten"] == [(2, 2), (3, 2), (5, 2)]


def test_model_that_can_not_be_made_is_left_alone(env):
    data = model_file()
    for fail in [("texture", 1), ("texture", 2), ("view", 1), ("view", 2), *[("buffer", i) for i in range(1, 5)]]:
        got = load(env, data, old=True, fail=fail)
        assert got["fault"] is None and not got["wrote"] and not got["live"], fail
        made = sorted(got["objects"][va][1] for va in got["made"] if va)
        assert sorted(got["released"]) == made, (fail, "what was made is released, and only that")
    for missing in (("model", 0x88), ("model", 0xC8), ("lod", 0x68), ("lod", 0x70), ("materials", 8), ("materials", 0x20), ("material", 0x280), ("material", 0x300)):
        assert untouched(load(env, data, missing=missing)), missing


# ---- thumbnails ------------------------------------------------------------------------------------------------
POOL_ENTRY = 0x178


def thumbnail(env, original, had, size, slot=3, jpeg=0x6EED, decoded=1, room=True, whole=True):
    """A picture of `size` decoded to a slot whose image is `had`."""
    map_pieces(env.machine)
    memory = Memory()
    got = {"decode": [], "update": [], "refs": {}, "copied": 0, "closed": 0}
    width, height = size
    r = random.Random(5)
    row = lambda y: random.Random(y).randbytes(min(width, 20000) * 4)

    def begin(mu):
        mu.mem_write(reg(mu, R8), struct.pack("<I", width))
        mu.mem_write(reg(mu, R9), struct.pack("<I", height))
        return jpeg

    def decode(mu):
        out, pitch, rows = reg(mu, RDX), low(mu, R8), low(mu, R9)
        got["decode"].append((pitch, rows))
        got["fits"] = pitch >= width * 4
        if not original:  # the original's would go past the end
            for y in range(min(rows, height) if whole else 1):
                mu.mem_write(out + y * pitch, row(y))
        return decoded

    def create(mu):
        at = syms.va("unk_150013CC0") + 20 * POOL_ENTRY
        mu.mem_write(at + 0xC4, struct.pack("<HH", low(mu, RCX) & 0xFFFF, low(mu, RDX) & 0xFFFF))
        mu.mem_write(at + 0xA8, struct.pack("<Q", com[0].new(VIEW, mu)))
        return at

    def get_resource(call):
        va = call.out_object(0, RES)
        got["refs"][com[0].objects[va][1]] = 1

    def release(call):
        number = call.model.objects[call.obj][1]
        got["refs"][number] = got["refs"].get(number, 0) - 1

    def describe(call):
        call.write(call.arg(0), struct.pack("<11I", *had, 1, 1, 28, 1, 0, 0, 40, 0, 0))

    def staging(call):
        got["staging"] = struct.unpack("<2I", mem(call.mu, call.arg(0), 8))
        va = call.out_object(2, RES)
        got["refs"][com[0].objects[va][1]] = 1
        return 0

    def map_it(call):
        call.write(call.arg(4), struct.pack("<QII", big() + 0x20000, had[0] * 4, 0))
        return 0

    def update(call):
        assert call.arg(1) == 0 and call.arg(2) == 0
        got["update"].append((call.arg(4), mem(call.mu, call.arg(3), call.arg(4) * height)))

    com = [None]

    def setup(w):
        memory.reset()
        m = com[0] = ComModel({**C.SIGS, (CTX, 0x180): "pippii"}, {(DEV, 0x28): staging, (VIEW, 0x38): get_resource, (RES, 0x10): release, (RES, 0x50): describe,
                                          (CTX, 0x70): map_it, (CTX, 0x180): update})
        m.install(w.m)
        w.u64(syms.va("dx_device"), m.new(DEV))
        w.u64(syms.va("dx_context"), m.new(CTX))
        w.u32(syms.va("cl_gamestateMode"), 0)
        w.write(syms.va("s_runningUILevel"), b"\0")
        w.write(syms.va("unk_1490FFD90"), bytes(32 * 8))
        w.write(syms.va("unk_150013CC0"), bytes(POOL_ENTRY * 32))
        w.u64(syms.va("unk_14A332A70"), 1000)
        if had:
            at = syms.va("unk_150013CC0") + 7 * POOL_ENTRY
            w.write(at + 0xC4, struct.pack("<HH", *had))
            w.u64(at + 0xA8, m.new(VIEW))
            w.write(at + 0x108, b"ui_screenshot03\0")
            if slot >= 0:
                w.u64(syms.va("unk_1490FFD90") + slot * 8, at)

    data = bytearray(0x48)
    struct.pack_into("<i", data, 0x38, slot)
    struct.pack_into("<i", data, 4, 3)
    fakes = {**memory.fakes(), **lock_fakes(), "sub_141DAE450": begin, "sub_141DAE720": decode,
             "sub_141DAE8F0": lambda mu: got.__setitem__("closed", got["closed"] + 1), "?R_CodeImage_Create@@YAPEAUGfxCodeImage@@IIHIPEBD@Z": create,
             "sprintf": returns(0, "sprintf"), "Dvar_GetBool": returns(0, "Dvar_GetBool")}
    if not room:
        fakes[C.MALLOC] = lambda mu: 0
    value, buffers, writes, _ = env.call(THUMBNAIL, [0, bytes(data)], "void", setup, fakes, original=original)
    after = buffers[0] if buffers else bytes(0x48)
    got.update(fault=value, live=memory.live, state=struct.unpack_from("<i", after, 4)[0], slot=struct.unpack_from("<i", after, 0x38)[0],
               image=struct.unpack_from("<Q", after, 8)[0], pixels=lambda: b"".join(row(y) if whole or not y else bytes(width * 4) for y in range(height)),
               released_at=int.from_bytes(b"".join(writes.get(syms.va("unk_150013CC0") + 7 * POOL_ENTRY + 0x158 + i, b"\0") for i in range(8)), "little"))
    return got


def test_thumbnail_slot_used_again_for_another_size(env):
    pool = syms.va("unk_150013CC0")
    for had, size in (((32, 18), (640, 360)), ((32, 18), (33, 18)), ((32, 18), (32, 200)), ((32, 18), (16, 9)), ((32, 18), (32, 17))):
        got = thumbnail(env, False, had, size)
        assert got["fault"] is None and got["state"] == 4 and not got["live"], got["fault"]
        assert got["update"] == [(size[0] * 4, got["pixels"]())], "the whole picture"
        assert got["image"] == pool + 20 * POOL_ENTRY and got["slot"] == 0 and got["released_at"] == 1003, "another image, and the old one goes when it isn't used"
        assert not any(got["refs"].values()), "a texture is still held"
    want = thumbnail(env, True, (32, 18), (640, 360))
    assert want["decode"] == [(32 * 4, 18)] and not want["fits"], "the original writes 640 pixels to rows of 32"
    assert any(want["refs"].values()), "and holds on to the texture (B0138)"


def test_thumbnail_slot_used_again_for_the_same_size(env):
    got = thumbnail(env, False, (32, 18), (32, 18))
    assert got["fault"] is None and got["state"] == 4 and got["slot"] == 3 and got["image"] == syms.va("unk_150013CC0") + 7 * POOL_ENTRY
    assert got["update"] == [(128, got["pixels"]())] and got["released_at"] == 0 and not any(got["refs"].values()) and not got["live"]
    new = thumbnail(env, False, None, (7, 5), slot=-1)
    assert new["state"] == 4 and new["slot"] == 0 and new["update"] == [(28, new["pixels"]())]


def test_thumbnail_that_fails(env):
    for size in ((0, 5), (5, 0), (16385, 4), (4, 16385), (65500, 65500), (0x10020, 18)):
        got = thumbnail(env, False, (32, 18), size)
        assert got["fault"] is None and got["state"] == 5 and got["closed"] == 1 and not got["update"] and not got["decode"], size
    got = thumbnail(env, False, (32, 18), (32, 18), jpeg=0)
    assert got["state"] == 5 and not got["closed"]
    got = thumbnail(env, False, (32, 18), (32, 18), decoded=0, whole=False)  # breaks off: the rest is black, not what was in memory
    assert got["state"] == 5 and got["update"] == [(128, got["pixels"]())] and not got["live"]
    got = thumbnail(env, False, (32, 18), (32, 18), room=False)
    assert got["fault"] is None and got["state"] == 5 and got["closed"] == 1
    got = thumbnail(env, False, (32, 18), (32, 18), slot=32)
    assert got["fault"] is None and got["state"] == 3 and got["closed"] == 1


# ---- pictures from files (P0089, B0144) -------------------------------------------------------------------------
PICTURE = "?Gfx_LoadTextureFromPng@@YAPEAXPEBD@Z"


def picture(env, original, fails, width, height):
    c, = C.picture_inputs([(fails, width, height)])
    news = []
    fakes = {**c["fakes"], "sub_141DD3220": returns(0, "counted"), "??_U@YAPEAX_K@Z": lambda mu: (news.append(reg(mu, RCX)), big() + 0x100)[1]}
    value, *_ = env.call(PICTURE, c["args"], "int64", c["setup"], fakes, original=original)
    return value, news


def test_picture_of_an_impossible_size(env):
    for size in ((16385, 1), (1, 16385), (65536, 65536), (32768, 32768), (0x40000001, 1), (0, 5), (5, 0)):
        value, news = picture(env, False, None, *size)
        assert not value and not news, size
    for fails in ("size", "copy", "convert", "frame"):
        assert not picture(env, False, fails, 4, 3)[0], fails
        assert bool(picture(env, True, fails, 4, 3)[0]) == (fails in ("size", "copy")), "the original goes on with what it hasn't read"
    for size in ((1, 1), (7, 2), (16, 9)):
        value, news = picture(env, False, None, *size)
        assert value and news == [size[0] * size[1] * 4]
    assert picture(env, True, None, 32768, 32768)[1] == [0], "the original's size overflows"


# ---- the video capture ----------------------------------------------------------------------------------------
def begin(env, original, target, has, last, size):
    got = {}

    def create(call):
        got["made"] = struct.unpack("<2I", mem(call.mu, call.arg(0), 8))
        call.out_object(2, RES)
        return 0

    def setup(w):
        m = ComModel(C.SIGS, {(DEV, 0x28): create, (RES, 0x10): lambda call: got.__setitem__("released", True),
                              (RES, 0x50): lambda call: call.write(call.arg(0), struct.pack("<11I", *has, *[1] * 9))})
        m.install(w.m)
        w.u64(syms.va("dx_device"), m.new(DEV))
        w.u64(syms.va("gfx_renderTargetState"), big())
        w.write(big(), bytes(0x8000))
        w.write(big() + 10 * 0xAE0, struct.pack("<HH", *target))
        w.write(syms.va("unk_14D818660"), struct.pack("<2i", *last))
        w.u64(syms.va("unk_14D818670"), m.new(RES) if has else 0)
        w.write(syms.va("unk_14D818678"), b"\1")
        w.u64(syms.va("unk_14D818688"), 0x5555)

    value, *_ = env.call(BEGIN, [*size, 0, 0, 0, 0, ("f", 1.0)], "char", setup, {**lock_fakes(), C.MALLOC: returns(0x9000, "malloc"), C.FREE: returns(0, "free")}, original=original)
    assert value == 1
    return got


def test_capture_texture_kept_only_when_it_fits(env):
    a, b, video = (1920, 1080), (1280, 720), (640, 360)
    for target in (a, b, (1920, 720), (1280, 1080)):
        for has in (a, b):
            for last in (a, b, video):
                assert begin(env, False, target, has, last, video) == ({} if has == target else {"made": target, "released": True}), (target, has, last)
    assert begin(env, False, a, None, a, video) == {"made": a}
    assert begin(env, True, b, a, b, b) == {}, "the original keeps one of 1920 by 1080 for frames of 1280 by 720"


def read(env, original, width, height, part, tile=(0, 0), filtered=0, frame=(8, 6), before=None, mapped=True, seed=3):
    map_pieces(env.machine)
    pixels = random.Random(seed).randbytes(frame[0] * frame[1] * 4)

    def map_it(call):
        call.write(call.arg(4), struct.pack("<QII", at_end(0, len(pixels)), frame[0] * 4, 0))
        return 0 if mapped else 0x887A0005

    def setup(w):
        m = ComModel(C.SIGS, {(CTX, 0x70): map_it, (RES, 0x50): lambda call: call.write(call.arg(0), struct.pack("<11I", *frame, *[1] * 9))})
        m.install(w.m)
        w.m.mu.mem_write(at_end(0, len(pixels)), pixels)
        w.u64(syms.va("dx_context"), m.new(CTX))
        w.u64(syms.va("unk_14D818670"), m.new(RES))

    out = before or bytes(max(width * height, 1) * 4)
    value, buffers, _, _ = env.call(READ, [out, width, height, *[("f", x) for x in part], *tile, 0, filtered], "void", setup,
                                    {**lock_fakes(), "KERNEL32.dll!WaitForSingleObject": returns(0, "wait")}, original=original, limit=20_000_000)
    return value, buffers[0] if buffers else None, pixels


def test_capture_read_past_the_edge_gives_the_edge(env):
    texel = lambda pixels, x, y: pixels[(min(max(y, 0), 5) * 8 + min(max(x, 0), 7)) * 4:][:4]
    # the last column's nearest texel is one past the right edge, and so is the last row's past the lower one
    fault, _, _ = read(env, True, 5, 4, (4.0, 3.0, 4.0, 3.0))
    faults = 0
    for part in ((4.0, 3.0, 4.0, 3.0), (0.0, 0.0, 8.0, 6.0), (4.5, 0.0, 4.0, 6.0), (0.0, 2.5, 8.0, 4.0), (-3.0, -2.0, 8.0, 6.0), (6.0, 5.0, 8.0, 6.0)):
        for width, height in ((3, 2), (5, 4), (7, 5), (8, 6)):
            if width > part[2] or height > part[3]:
                continue
            fault, out, pixels = read(env, False, width, height, part)
            assert fault is None
            want = b"".join(texel(pixels, math.floor(x * (part[2] / width) + part[0] + 0.5), math.floor(y * (part[3] / height) + part[1] + 0.5))
                            for y in range(height) for x in range(width))
            assert out == want, (part, width, height)
            faults += read(env, True, width, height, part)[0] is not None
            for filtered_part in (part, (part[0] + 0.25, part[1] + 0.25, part[2], part[3])):
                assert read(env, False, width, height, filtered_part, filtered=1)[0] is None
                faults += read(env, True, width, height, filtered_part, filtered=1)[0] is not None
    assert faults > 5, "the original reads past the picture"


def test_capture_read_inside_is_unchanged(env):
    r = random.Random(8)
    for i in range(60):
        frame = (40, 30)
        tiles = r.choice([1, 1, 2, 3])
        region = r.uniform(3, 9), r.uniform(3, 9)
        size = max(1, int(region[0] * tiles * r.uniform(0.3, 1))), max(1, int(region[1] * r.choice([1, tiles]) * r.uniform(0.3, 1)))
        args = (*size, (r.uniform(0, 20), r.uniform(0, 15), *region), (r.randrange(tiles), r.randrange(tiles)), i % 2)
        before = r.randbytes(size[0] * size[1] * 4)
        want, got = (read(env, o, *args, frame=frame, before=before, seed=i) for o in (True, False))
        assert want[0] is None and got == want, args
    # flat grey stays flat where it is filtered at the edge
    fault, out, _ = read(env, False, 4, 3, (0.0, 0.0, 8.0, 6.0), filtered=1, before=bytes([9]) * 48, mapped=False)
    assert fault is None and out == bytes([9]) * 48, "nothing to read"


# ---- screenshots -----------------------------------------------------------------------------------------------
def test_screenshot_stops_at_the_windows_edge(env):
    map_pieces(env.machine)
    for samples in (1, 4):
        for width, height in ((6, 4), (3, 2), (8, 4), (6, 7), (9, 9), (0, 3), (3, 0), (-2, 3), (3, -1)):
            for gap in (0, 8):
                pitch = 6 * 4 + gap
                pixels = random.Random(gap).randbytes(pitch * 4 - gap)

                def setup(w):
                    described = [0]

                    def describe(call):
                        described[0] += 1
                        call.write(call.arg(0), struct.pack("<11I", 6, 4, 1, 1, 28, samples if described[0] == 1 else 1, 0, 0, 0, 0, 0))

                    def create(call):
                        call.out_object(2, RES)
                        return 0
                    C.world(w, {(C.SWC, 0x48): lambda call: call.out_object(2, RES) and 0, (RES, 0x50): describe, (DEV, 0x28): create, (CTX, 0x70): lambda call:
                                call.write(call.arg(4), struct.pack("<QII", at_end(0, len(pixels)), pitch, 0))})
                    w.m.mu.mem_write(at_end(0, len(pixels)), pixels)

                before = b"\xEE" * 0x200
                run = lambda original: env.call(SCREENSHOT, [0, 0, width, height, 0, before], "char", setup, lock_fakes(), original=original)
                got = run(False)
                assert got[0] == 1, got[0]
                want = bytearray(before)
                for i in range(max(width, 0) * max(height, 0)):
                    x, y = i % width, i // width
                    if x < 6 and y < 4:
                        want[i * 3:i * 3 + 3] = pixels[y * pitch + x * 4:][:3][::-1]
                assert got[1][0] == bytes(want), (width, height)
                if width <= 6 and height <= 4 and (gap == 0 or width >= 0):
                    original = run(True)
                    assert original[0] == 1 and original[1] == got[1] and [c for c in original[3] if c[0] == "com"] == [c for c in got[3] if c[0] == "com"]
                elif width > 0:
                    assert run(True)[0] != 1, "the original reads past the window"
