"""P0105: a movement key counts from when it was pressed to when it was let go of (docs/input.md, "When a key counts").

The game's own way from an event to the movement is run: Com_EventLoop's queue, a stand-in for CL_KeyEvent that does what the
original's bindings do (CL_ExecBinding's key down, the original's key up 141397550), and CL_KeyState once a frame."""
import random
import struct

import syms
from harness import _MACHINES, program_write
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX

KEY_EVENT, KEY_STATE = "?Com_KeyEvent@@YAXHHHH@Z", "?CL_KeyState@@YAMPEAUkbutton_t@@@Z"
FORMAT = "<iiIi???xf"


class Player:
    """One button of the second client, frame after frame, with either build's functions."""
    def __init__(self, env, original):
        self.env, self.original = env, original
        self.at = syms.va("playersKb") + 24 * (49 + 3)
        self.kb = struct.pack(FORMAT, 0, 0, 0, 0, False, False, False, 0.0)
        self.memory = {}

    def setup(self, now, frame):
        def fn(w):
            for at, data in self.memory.items():
                w.write(at, data)
            w.write(self.at, self.kb)
            w.u32(syms.va("com_frameTime"), now)
            w.u32(syms.va("cls_frametime"), frame)
        return fn

    def keep(self, writes):
        """What the call left behind, for the next one."""
        kb = bytearray(self.kb)
        for at, data in writes.items():
            for i, byte in enumerate(data):
                if self.at <= at + i < self.at + 24:
                    kb[at + i - self.at] = byte
            if at >= 0x400000000:
                self.memory[at] = data
        self.kb = bytes(kb)

    def event(self, down, time, now, frame):
        def key_event(mu):
            """CL_KeyEvent for a key bound to +forward, with the original's times: com_frameTime"""
            assert [mu.reg_read(r) & 0xFFFFFFFF for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)] == [1, 0x57, down, time]
            kb = list(struct.unpack(FORMAT, mu.mem_read(self.at, 24)))
            if down and not kb[4]:
                kb[0], kb[2], kb[4], kb[5] = 0x57, now, True, True
            elif not down and kb[4]:
                kb[0], kb[3], kb[4] = 0, (kb[3] + now - kb[2]) & 0xFFFFFFFF, False
                kb[3] -= (kb[3] >> 31) << 32
            program_write(mu, self.at, struct.pack(FORMAT, *kb))
        if self.original:
            kb = list(struct.unpack(FORMAT, self.kb))
            if down and not kb[4]:
                kb[0], kb[2], kb[4], kb[5] = 0x57, now, True, True
            elif not down and kb[4]:
                kb[0], kb[3], kb[4] = 0, kb[3] + now - kb[2], False
            self.kb = struct.pack(FORMAT, *kb)
            return
        self.keep(self.env.call(KEY_EVENT, [1, 0x57, down, time], "void", self.setup(now, frame), {"CL_KeyEvent": key_event})[2])

    def state(self, now, frame):
        result = self.env.call(KEY_STATE, [self.at], "float", self.setup(now, frame), original=self.original)
        self.keep(result[2])
        return result[0]


def moved(env, original, frames, events):
    """[(share of each frame, its start, its length)]; `events` are (time, down, the frame it is handed out in)."""
    player, out = Player(env, original), []
    for n, (start, length) in enumerate(frames):
        for time, down, when in events:
            if when == n:
                player.event(down, time, start, length)
        out.append(player.state(start, length))
    return out


def test_key_time_counts_truly(env):
    r = random.Random(105)
    late = 0
    for case in range(60):
        length = r.choice([4, 7, 16, 33])
        frames = [(100000 + n * length, length) for n in range(12)]
        wait = r.choice([0, 0, r.randrange(length)])  # handed out this long after the frame's start
        press = 100000 + r.randrange(2 * length, 4 * length)
        release = press + r.randrange(1, 5 * length)
        when = lambda t: next(n for n, (start, _) in enumerate(frames) if t <= start + wait)
        events = [(press, 1, when(press)), (release, 0, when(release))]
        shares = moved(env, False, frames, events)
        assert abs(sum(shares) * length - (release - press)) < 0.01, (length, wait, press, release, shares)
        for (start, _), share in zip(frames, shares):
            # what is counted by each frame's start is what the key was down for until then, but for a tap within the wait
            down = max(0, min(release, start) - max(press, start - length))
            if when(press) != when(release) or not wait:
                assert abs(share * length - down) < 0.01, (length, wait, press, release, start, share)
        if not wait:
            old = moved(env, True, frames, events)
            late += old[when(press)] == 0 and shares[when(press)] > 0
    assert late > 15, "the original's first frame does count"


def test_key_time_other_buttons(env):
    """A button no key changed keeps its times, and so does one the bindings gave another time than the frame's."""
    base = syms.va("playersKb") + 24 * 49

    def key_event(mu):
        program_write(mu, base + 24 * 9 + 8, struct.pack("<Ii??", 0, 0, True, True))       # went down without a time
        program_write(mu, base + 24 * 12 + 12, struct.pack("<i?", 7777, False))             # came up with a time of its own
    buttons = b"".join(struct.pack(FORMAT, i, 0, 4000 + i, i, i % 3 == 0 and i != 9, False, False, 1.0) for i in range(49))

    def setup(w):
        w.write(base, buttons)
        w.u32(syms.va("com_frameTime"), 5000)
    writes = env.call(KEY_EVENT, [1, 0x20, 1, 4990], "void", setup, {"CL_KeyEvent": key_event})[2]
    left = bytearray(buttons)
    for at, data in writes.items():
        for i, byte in enumerate(data):
            if base <= at + i < base + len(left):
                left[at + i - base] = byte
    want = bytearray(buttons)
    want[24 * 9 + 8:24 * 9 + 18] = struct.pack("<Ii??", 0, 0, True, True)
    want[24 * 12 + 12:24 * 12 + 17] = struct.pack("<i?", 7777, False)
    assert left == want
    # no local client: the original's call and nothing else
    assert env.call(KEY_EVENT, [-1, 0x20, 1, 4990], "void", setup, {"CL_KeyEvent": lambda mu: _MACHINES[id(mu)].observed.append("called")})[3] == ["called"]
