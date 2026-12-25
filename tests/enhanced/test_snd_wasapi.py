"""P0108: the sound output with less waiting in front of the device (enhanced/sound/snd_wasapi.cpp), on a WASAPI played by the
test: which period and buffer it ends up with on each kind of driver, that every object is let go of whatever fails, and a
device that takes its periods while the mixer is on time, late, or held up."""
import struct

import syms  # noqa: F401
from com import ComModel
from harness import _MACHINES, SCRATCH
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_RSP

OPEN, ROOM = "?sub_1423450B0@@YAXXZ", "?sub_142345BE0@@YA_NXZ"
ENUM, DEV, OLD, NEW, RENDER, SESSION = "IMMDeviceEnumerator", "IMMDevice", "IAudioClient", "IAudioClient3", "IAudioRenderClient", "IAudioSessionControl"
RELEASE = 2 * 8
CLIENT3 = bytes.fromhex("07eed47e678ed44c8c1a2b7a5987ad42")
RENDER_ID = bytes.fromhex("fcac94f246318344a7bfaddca7c260e2")
SIGS = {(ENUM, 4 * 8): "iip", (ENUM, RELEASE): "", (DEV, 3 * 8): "pipp", (DEV, RELEASE): "", (RENDER, 3 * 8): "ip", (RENDER, 4 * 8): "ii",
        (SESSION, 10 * 8): "q", (SESSION, RELEASE): "", (NEW, 18 * 8): "ppppp", (NEW, 19 * 8): "pp", (NEW, 20 * 8): "iipp"}
for kind in (OLD, NEW):
    SIGS.update({(kind, 8 * 8): "p", (kind, 3 * 8): "iiqqpp", (kind, 13 * 8): "q", (kind, 4 * 8): "p", (kind, 14 * 8): "pp", (kind, 6 * 8): "p",
                 (kind, 9 * 8): "pp", (kind, 10 * 8): "", (kind, 11 * 8): "", (kind, RELEASE): ""})
FORMAT = SCRATCH + 0x100
DEVICE, CLIENT, EVENT, FORMAT_AT, FRAMES = 0x14D7FA978, 0x14D7FA980, 0x14D7FA940, 0x14D7FA948, 0x14D7FA938
FAIL, LOCKED = 0x88890008, 0x88890028
DVAR = 0x6300_0000_0200
RUNNING = 0x14C767694


def regs(mu):
    return [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]


class Device:
    """`periods`: usual, step, shortest, longest; `size`: the buffer Windows makes for a short period."""
    def __init__(self, periods=(480, 32, 128, 480), size=lambda period: period * 8, rate=48000, newer=True, fails=None, theirs=None, setting=1):
        self.periods, self.size, self.rate, self.newer, self.fails, self.theirs, self.setting = periods, size, rate, newer, fails, theirs, setting
        self.running = 1
        self.chosen, self.frames, self.started, self.silence, self.waiting, self.now = None, 0, False, None, 0, 1000
        self.tried, self.initialized, self.model, self.known, self.released, self.freed = [], {}, None, {}, [], []

    def build(self):
        def step(name, then=None):
            def fn(call):
                if self.fails == name:
                    return FAIL
                return (then(call) if then else 0) or 0
            return fn

        def ints(call, *values):
            for i, v in values:
                call.write(call.arg(i), struct.pack("<I", v))

        def activate(call):
            newer = bytes(call.mu.mem_read(call.arg(0), 16)) == CLIENT3
            if newer and not self.newer:
                return 0x80004002
            call.out_object(3, NEW if newer else OLD)

        def short(call):
            assert call.obj not in self.initialized, "a client initialized twice"
            assert call.arg(0) == 0x40000, "only the event flag is allowed"
            usual, step_, shortest, longest = self.periods
            period = call.arg(1)
            self.tried.append(period)
            assert shortest <= period <= longest and period % step_ == 0, period
            if self.theirs and period != self.theirs:
                return LOCKED
            self.initialized[call.obj] = True
            self.chosen, self.frames = period, self.size(period)

        def usual_one(call):
            assert call.obj not in self.initialized, "a client initialized twice"
            assert call.args[:4] == [0, 0xC0000, 250000, 0]
            self.initialized[call.obj] = True
            self.chosen, self.frames = "usual", self.rate // 40

        def service(call):
            render = bytes(call.mu.mem_read(call.arg(0), 16)) == RENDER_ID
            if self.fails == ("render" if render else "session"):
                return FAIL
            call.out_object(1, RENDER if render else SESSION)

        def put(call):
            assert call.arg(0) <= self.frames - self.waiting, "more than fits"
            call.write(call.arg(1), struct.pack("<Q", SCRATCH + 0x8000))

        def put_done(call):
            assert call.arg(1) == 2
            self.silence = call.arg(0)
            self.waiting += call.arg(0)

        def start(call):
            self.started = True

        def pointer(call, i, value):
            call.write(call.arg(i), struct.pack("<Q", value))

        def current(call):
            pointer(call, 0, FORMAT + 0x80)
            ints(call, (1, self.theirs))

        results = {(ENUM, 4 * 8): step("endpoint", lambda c: (c.out_object(2, DEV), 0)[1]), (DEV, 3 * 8): step("activate", activate),
                   (NEW, 18 * 8): step("periods", lambda c: ints(c, *enumerate(self.periods, 1))), (NEW, 19 * 8): step("current", current),
                   (NEW, 20 * 8): step("short", short), (RENDER, 3 * 8): step("buffer", put), (RENDER, 4 * 8): step("silence", put_done),
                   (SESSION, 10 * 8): step("register")}
        for kind in (OLD, NEW):
            results.update({(kind, 8 * 8): step("format", lambda c: pointer(c, 0, FORMAT)), (kind, 3 * 8): step("initialize", usual_one),
                            (kind, 9 * 8): step("times", lambda c: (pointer(c, 0, 100000), pointer(c, 1, 30000), 0)[2]), (kind, 13 * 8): step("event"),
                            (kind, 4 * 8): step("size", lambda c: ints(c, (0, self.frames))), (kind, 14 * 8): service,
                            (kind, 6 * 8): step("padding", lambda c: ints(c, (0, self.waiting))), (kind, 10 * 8): step("start", start)})
        for kind in (ENUM, DEV, OLD, NEW, SESSION):
            results[(kind, RELEASE)] = lambda c: self.released.append(c.obj)
        self.model = ComModel(SIGS, results)
        return self.model

    def fakes(self):
        def create(mu):
            at = struct.unpack("<Q", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RSP) + 0x28, 8)))[0]
            mu.mem_write(at, struct.pack("<Q", self.model.new(ENUM, mu)))
            return 0
        return {"ole32.dll!CoCreateInstance": create, "ole32.dll!CoTaskMemFree": lambda mu: self.freed.append(regs(mu)[0]),
                "WINMM.dll!timeGetTime": lambda mu: int(self.now), "KERNEL32.dll!Sleep": lambda mu: 0, "Dvar_GetBool": lambda mu: self.setting,
                "KERNEL32.dll!LoadLibraryA": lambda mu: 0}

    def setup(self, env, writes=()):
        def fn(w):
            if not self.model:
                self.build()
                self.model.install(w.m)
            wave = struct.pack("<HHIIHHHHI2Q", 0xFFFE, 8, self.rate, self.rate * 32, 32, 32, 22, 32, 0x63F, 0x0010000000000003, 0x719B3800AA000080)
            w.m.mu.mem_write(FORMAT, wave)
            w.m.mu.mem_write(FORMAT + 0x80, wave)
            for at in (DEVICE, CLIENT, FORMAT_AT, 0x14D7FA990):  # as the mixer's thread does first (14265A120)
                w.u64(at, 0)
            w.u64(EVENT, 0x5EE0)
            w.u32(RUNNING, self.running)
            w.u64(env.data("snd_lowLatency"), DVAR)
            for a, v in sorted(dict(writes).items()):
                w.write(a, v)
        return fn

    def open(self, env):
        value, _, writes, _ = env.call(OPEN, [], "void", self.setup(env), self.fakes())
        assert not isinstance(value, str), (value, self.fails, self.newer, env.machine.observed[-6:])
        assert not isinstance(value, str), value
        self.writes = dict(writes)
        return self

    def room(self, env):
        value, _, writes, _ = env.call(ROOM, [], "char", self.setup(env, self.writes), self.fakes())
        assert not isinstance(value, str), value
        self.writes.update(writes)
        return bool(value & 0xFF)

    def word(self, at):
        return b"".join(self.writes.get(at + i, b"\0") for i in range(8)) != bytes(8)


def test_sound_period_chosen(env):
    """A block (256), a period and half a block are kept waiting."""
    for device, tried, chosen, silence in (
            (Device(), [128], 128, 512),
            (Device(size=lambda p: p * 3), [128, 256], 256, 640),              # a buffer of 384 leaves nothing to spare
            (Device(periods=(480, 1, 1, 480)), [128], 128, 512), (Device(periods=(480, 48, 48, 480)), [144], 144, 528),
            (Device(size=lambda p: p), [128, 256], "usual", 864),
            (Device(theirs=256), [128, 256], 256, 640),                        # another program's short period
            (Device(theirs=480), [128], "usual", 864),
            (Device(periods=(480, 480, 480, 480)), [], "usual", 864),          # a driver with only the usual one
            (Device(newer=False), [], "usual", 864),                           # Windows before 10
            (Device(fails="periods"), [], "usual", 864), (Device(fails="short"), [], "usual", 864),
            (Device(fails="times"), [128], 128, 512), (Device(newer=False, fails="times"), [], "usual", 864),
            (Device(setting=0), [], "usual", 1200),                            # as the original
            (Device(rate=96000, periods=(960, 32, 256, 960)), [256], 256, 1024),
            (Device(rate=192000, periods=(1920, 4, 192, 1920)), [512], 512, 2048),
            (Device(rate=44100, periods=(441, 1, 118, 441), size=lambda p: 1000), [128], 128, 256 + 128 + 117)):
        device.open(env)
        assert device.started and device.word(DEVICE), (tried, chosen)
        assert (device.tried, device.chosen, device.silence) == (tried, chosen, silence), (device.tried, device.chosen, device.silence)
        # everything but the device, its client and the session's controls is let go of
        kinds = [k for va, (k, _) in device.model.objects.items() if va not in device.released]
        assert sorted(kinds) == sorted([DEV, RENDER, SESSION, NEW if device.chosen != "usual" else OLD]), kinds
        assert len(device.released) == len(set(device.released))
        assert device.freed == ([FORMAT + 0x80] if device.theirs else [])


def test_sound_open_fails(env):
    for newer in (True, False):
        for step in ("endpoint", "activate", "format", "initialize", "event", "size", "render", "session", "register", "buffer", "silence", "start"):
            if step == "initialize" and newer:
                continue
            device = Device(newer=newer, fails=step).open(env)
            assert not device.word(DEVICE) and not device.word(CLIENT) and not device.word(FORMAT_AT), step
            left = [k for va, (k, _) in device.model.objects.items() if va not in device.released and k != RENDER]  # the original keeps that one
            assert not left and len(device.released) == len(set(device.released)), (step, left)
            assert device.freed.count(FORMAT) == (step not in ("endpoint", "activate", "format")), step


def play(env, device, late, periods, most=None):
    """The device takes a period, then the mixer comes `late` frames after and fills up. Returns what waited before each
    period, and how often the device ran dry."""
    period = device.chosen if device.chosen != "usual" else 480
    waited, dry = [], 0
    for i in range(periods):
        behind = late(i)
        for _ in range(1 + behind // period):
            waited.append(device.waiting)
            dry += device.waiting < period
            device.waiting = max(0, device.waiting - period)
        device.now += (1 + behind // period) * period / 48
        for _ in range(20):
            if not device.room(env):
                break
            device.waiting += 256
            assert device.waiting <= device.frames
        else:
            raise AssertionError("never full")
        if most:
            assert device.waiting <= most, device.waiting
    return waited, dry


def test_sound_keeps_little_waiting(env):
    for device, most in ((Device(), 512), (Device(newer=False), 864)):
        device.open(env)
        waited, dry = play(env, device, lambda i: 0, 60, most)
        assert not dry
    device = Device(setting=0).open(env)
    waited, _ = play(env, device, lambda i: 0, 20)
    assert min(waited[2:]) > 1200 - 256  # the original's way: nearly full all the time


def test_sound_gives_more_when_late(env):
    """Three periods late now and then: more is kept waiting until that is no longer heard."""
    device = Device().open(env)
    late = lambda i: 3 * 128 if i % 8 == 7 else 0  # noqa: E731
    _, dry = play(env, device, late, 80)
    assert dry
    _, dry = play(env, device, late, 40)
    assert not dry
    assert device.waiting < device.frames - 128  # and no more than that
    # held up for longer than the whole buffer: nothing would have helped, so nothing changes
    device = Device().open(env)
    play(env, device, lambda i: 0, 10)
    _, dry = play(env, device, lambda i: 40 * 128 if i == 2 else 0, 20)
    assert dry
    play(env, device, lambda i: 0, 30, 512)


def test_sound_opens_again_with_a_longer_period(env):
    """Later than even the whole buffer allows, all the time: the device is opened again with twice the period, in the end with
    the usual one, and that is where it stays."""
    changed = 0x14D7FA920
    device, chosen = Device(size=lambda p: p * 5).open(env), []
    for _ in range(4):
        chosen.append(device.chosen)
        size = device.frames
        for _ in range(6):
            play(env, device, lambda i: size - 100 if i % 4 == 3 else 0, 8)
            if device.writes.get(changed, b"\0") != b"\0":
                break
        else:
            break
        writes = device.writes
        writes.update({changed + i: b"\0" for i in range(4)})
        device = Device(size=lambda p: p * 5)
        value, _, more, _ = env.call(OPEN, [], "void", device.setup(env, writes), device.fakes())
        assert not isinstance(value, str), value
        device.writes = {**writes, **more}
    assert chosen == [128, 256, "usual"], chosen


def test_sound_mixer_stops_without_a_device(env):
    """P0109: without a device the mixer goes on by the clock, but not once it is told to stop (B0159)."""
    device = Device(fails="endpoint").open(env)
    assert not device.word(DEVICE) and device.room(env)
    device.running = 0
    assert not device.room(env)
    device = Device().open(env)  # with one, telling it is enough: the buffer fills up
    device.running = 0
    device.waiting = device.frames
    assert not device.room(env)
