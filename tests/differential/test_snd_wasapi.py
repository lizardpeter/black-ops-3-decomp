"""The sound mixer's output device (src/sound/snd_wasapi.cpp): opening the default one, closing it, and whether the mixer
should make another block. The WASAPI objects are com.py's: every call with its arguments is compared (interface ids by
content), any of them can fail, and the device's format is PCM, float or something else, plain or extensible.
"""
import random
import struct

import syms
from com import ComModel
from harness import _MACHINES, SCRATCH
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_RSP

ENUM, DEV, CLIENT, RENDER, SESSION = "IMMDeviceEnumerator", "IMMDevice", "IAudioClient", "IAudioRenderClient", "IAudioSessionControl"
RELEASE = 2 * 8
SIGS = {
    (ENUM, 4 * 8): "iip", (ENUM, RELEASE): "", (DEV, 3 * 8): "pipp", (DEV, RELEASE): "",
    (CLIENT, 8 * 8): "p", (CLIENT, 3 * 8): "iiqqpp", (CLIENT, 13 * 8): "q", (CLIENT, 4 * 8): "p", (CLIENT, 14 * 8): "pp",
    (CLIENT, 6 * 8): "p", (CLIENT, 10 * 8): "", (CLIENT, 11 * 8): "", (CLIENT, RELEASE): "",
    (RENDER, 3 * 8): "ip", (RENDER, 4 * 8): "ii", (SESSION, 10 * 8): "q", (SESSION, RELEASE): "",
}
DUMPS = {(DEV, 3 * 8): {0: 16}, (CLIENT, 14 * 8): {0: 16}, (CLIENT, 3 * 8): {4: 0x28}}
FORMAT = SCRATCH + 0x100
EVENT = 0x5EE0
TAIL = 0x719B3800AA000080
DEVICE, CLIENT_AT, RENDER_AT, SESSION_AT, FORMAT_AT, FRAMES = 0x14D7FA978, 0x14D7FA980, 0x14D7FA988, 0x14D7FA990, 0x14D7FA948, 0x14D7FA938
STEPS = ("enumerator", "endpoint", "activate", "format", "initialize", "event", "size", "render", "session", "register", "buffer", "release", "start")
FAIL = 0x88890008


def regs(mu):
    return [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]


def record(mu, *values):
    _MACHINES[id(mu)].observed.append(values)


def wave(tag, sub=(0, 0), bits=32, rate=48000, channels=8):
    return struct.pack("<HHIIHHHHI2Q", tag, channels, rate, rate * channels * bits // 8, channels * bits // 8, bits, 22, bits, 0x63F, *sub)


def model_for(c):
    services = {bytes.fromhex("fcac94f246318344a7bfaddca7c260e2"): (RENDER, "render"), bytes.fromhex("99a5b1f466721943a8cae70acb11e8cd"): (SESSION, "session")}

    def out(step, index, kind):
        return lambda call: FAIL if c["fails"] == step else (call.out_object(index, kind), 0)[1]

    def plain(step, then=None):
        def fn(call):
            if c["fails"] == step:
                return FAIL
            if then:
                then(call)
            return 0
        return fn

    def service(call):
        kind, step = services[bytes(call.mu.mem_read(call.arg(0), 16))]
        return FAIL if c["fails"] == step else (call.out_object(1, kind), 0)[1]

    return ComModel(SIGS, {
        (ENUM, 4 * 8): out("endpoint", 2, DEV), (DEV, 3 * 8): out("activate", 3, CLIENT),
        (CLIENT, 8 * 8): plain("format", lambda call: call.write(call.arg(0), struct.pack("<Q", FORMAT))),
        (CLIENT, 3 * 8): plain("initialize"), (CLIENT, 13 * 8): plain("event"),
        (CLIENT, 4 * 8): plain("size", lambda call: call.write(call.arg(0), struct.pack("<I", c["size"]))),
        (CLIENT, 14 * 8): service, (SESSION, 10 * 8): plain("register"),
        (CLIENT, 6 * 8): plain("padding", lambda call: call.write(call.arg(0), struct.pack("<I", c.get("padding", 0)))),
        (RENDER, 3 * 8): plain("buffer", lambda call: call.write(call.arg(1), struct.pack("<Q", SCRATCH + 0x8000))),
        (RENDER, 4 * 8): plain("release"), (CLIENT, 10 * 8): plain("start"),
    }, DUMPS)


def fakes(c, box):
    def create(mu):
        record(mu, "CoCreateInstance", bytes(mu.mem_read(regs(mu)[0], 16)), regs(mu)[1], regs(mu)[2] & 0xFFFFFFFF, bytes(mu.mem_read(regs(mu)[3], 16)))
        if c["fails"] == "enumerator":
            return 0x80040154
        at = struct.unpack("<Q", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RSP) + 0x28, 8)))[0]
        mu.mem_write(at, struct.pack("<Q", box[0].new(ENUM, mu)))
        return 0
    return {"ole32.dll!CoCreateInstance": create,
            "ole32.dll!CoTaskMemFree": lambda mu: record(mu, "CoTaskMemFree", regs(mu)[0]),
            "KERNEL32.dll!Sleep": lambda mu: record(mu, "Sleep", regs(mu)[0] & 0xFFFFFFFF)}


def prepare(c, box, opened=()):
    def setup(w):
        box[0] = model_for(c)
        box[0].install(w.m)
        w.m.mu.mem_write(FORMAT, c["format"])
        w.u64(0x14D7FA940, EVENT)
        for at in (DEVICE, CLIENT_AT, RENDER_AT, SESSION_AT, FORMAT_AT):
            w.u64(at, 0)
        for at, kind in ((DEVICE, DEV), (CLIENT_AT, CLIENT), (RENDER_AT, RENDER), (SESSION_AT, SESSION)):
            if at in opened:
                w.u64(at, box[0].new(kind))
        if FORMAT_AT in opened:
            w.u64(FORMAT_AT, FORMAT)
        for at, value in c.get("ints", {}).items():
            w.u32(at, value)
        w.u64(0x15A122CF8, c.get("last", 0))
        w.write(0x14D7FAA00, b"\x11" * 0x8000)
        w.write(0x14D802A04, b"\x22" * 0x807C)
    return setup


def formats(r):
    pcm, real = 0x0010000000000001, 0x0010000000000003
    return [wave(1, bits=16), wave(1, bits=24), wave(3), wave(0xFFFE, (pcm, TAIL), 16), wave(0xFFFE, (pcm, TAIL), 32), wave(0xFFFE, (real, TAIL)),
            wave(0xFFFE, (real, TAIL + 1)), wave(0xFFFE, (pcm, TAIL + 1), 16), wave(0xFFFE, (2, TAIL)), wave(2)] + [
            wave(3, rate=rate, channels=r.choice([2, 6, 8])) for rate in (44099, 44100, 88200, 96000, 192000, 192001, 8000)]


def case(c, opened=()):
    box = [None]
    return {"args": [], "setup": prepare(c, box, opened), "fakes": fakes(c, box)}


def open_inputs():
    r = random.Random(0x50B0)
    out = [case({"fails": None, "format": f, "size": r.choice([1200, 1056, 1103])}) for f in formats(r)]
    return out + [case({"fails": step, "format": wave(3), "size": 1200}) for step in STEPS]


ALL = (DEVICE, CLIENT_AT, RENDER_AT, SESSION_AT, FORMAT_AT)


def close_inputs():
    c = {"fails": None, "format": wave(3), "size": 1200}
    return [case(c, opened) for opened in ((), ALL, *[(at,) for at in ALL], ALL[:2], (DEVICE, CLIENT_AT, FORMAT_AT))]


def room_inputs():
    r = random.Random(0x5BE0)
    out = []
    for changed in (0, 1):      # without a device
        for silent in (0, 1):
            for last in (7, 8, -1):
                ints = {0x14D7FA920: changed, 0x14D7FA924: silent, 0x14C76769C: 0xFFFFFFFF if last == -1 else 7}
                out.append(case({"fails": r.choice([None, "endpoint"]), "format": wave(3), "size": 1200, "ints": ints, "last": last & 0xFFFFFFFFFFFFFFFF}))
    for rate in (44100, 48000, 96000, 192000, 0x900000):
        block = max(256, rate * 256 // 48000)
        for room in (0, block - 1, block, block + 1, 1200):
            out.append(case({"fails": None, "format": wave(3, rate=rate), "size": 0, "padding": 5000 - room & 0xFFFFFFFF, "ints": {FRAMES: 5000}}, ALL))
    out.append(case({"fails": "padding", "format": wave(3), "size": 0, "ints": {FRAMES: 5000}}, ALL))
    out.append(case({"fails": None, "format": wave(3), "size": 0, "padding": 700, "ints": {FRAMES: 600}}, ALL))
    return out


CASES = [
    {"symbol": "?sub_1423450B0@@YAXXZ", "ret": "void", "inputs": open_inputs()},
    {"symbol": "?sub_142345010@@YAXXZ", "ret": "void", "inputs": close_inputs()},
    {"symbol": "?sub_142345BE0@@YA_NXZ", "ret": "char", "inputs": room_inputs()},
]


def resample_inputs():
    rng = random.Random(0x44D10)
    source = struct.pack("<2048f", *(rng.uniform(-1, 1) for _ in range(2048)))
    previous = struct.pack("<8f", *(rng.uniform(-1, 1) for _ in range(8)))
    output = b"\xAA" * 0x8000
    return [[rate, ("f", 48000 / rate), source, output, struct.pack("<f", phase), previous]
            for rate in (44100, 48000, 88200, 96000, 120000, 176400, 191999, 192000)
            for phase in (0.0, 0.25, 0.5, 0.875)]


CASES.append({"symbol": "?sub_142344D10@@YAIIMPEBMPEAM11@Z", "ret": "int", "inputs": resample_inputs()})


def submit_inputs():
    r = random.Random(0x453A0)
    buses = struct.pack("<6144f", *(r.uniform(-0.8, 0.8) for _ in range(6144)))
    previous = struct.pack("<8f", *(r.uniform(-1, 1) for _ in range(8)))

    def submit(rate, channels, bits, fails=None):
        c = {"format": wave(1 if bits == 16 else 3, rate=rate, channels=channels, bits=bits), "fails": fails}
        box = [None]

        def release(call):
            # Compare every byte passed back to the device, including the unused tail of its buffer.
            record(call.mu, "samples", bytes(call.mu.mem_read(SCRATCH + 0x8000, 0x8000)))
            return FAIL if fails == "release" else 0

        def setup(w):
            prepare(c, box, () if fails == "device" else ALL)(w)
            box[0].results[RENDER, 4 * 8] = release
            w.write(0x14D748480, buses)
            w.write(0x14D74E480, b"\xAA" * 0x2000)
            w.u32(0x14D7FA93C, int(bits == 16))
            w.write(0x14D802A04, struct.pack("<f", 0.75))
            w.write(0x14D802A10, previous)
            w.m.mu.mem_write(SCRATCH + 0x8000, b"\xCC" * 0x8000)

        return {"args": [], "setup": setup}

    return [submit(rate, channels, bits) for rate, channels, bits in (
        (48000, 8, 32), (96000, 6, 32), (192000, 8, 16), (44100, 2, 32), (88200, 2, 16),
        (48000, 6, 16), (48000, 2, 32), (48000, 4, 32), (48000, 1, 16),
    )] + [submit(48000, 2, 16, fails) for fails in ("device", "buffer", "release")]


CASES.append({"symbol": "?sub_1423453A0@@YAXXZ", "ret": "void", "inputs": submit_inputs()})
