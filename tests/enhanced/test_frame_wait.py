"""P0034: Com_FrameWait, the frame rate limit to the microsecond.

The enhanced Com_FrameWait runs on a simulated clock: QueryPerformanceCounter at 10 MHz moves 0.5 us per call and by
whole milliseconds in Sleep (the waitable timer is absent here, as on Windows before 10 1803, so the wait sleeps with
Sleep(1) and spins its last stretch); timeGetTime is the counter in milliseconds. Each case starts with the next
frame's deadline (s_nextFrame) somewhere around now and the last frame's start (com_frameTime) a few milliseconds back,
for limits of none, 60, 144, 240, 333 and 1000. It must:
- return no earlier than the deadline and no more than 50 us after it (a quarter millisecond when it was waiting for
  the millisecond clock to move);
- return the milliseconds since com_frameTime (at least 1) and set com_frameTime to now;
- move the deadline on by exactly one period (counter ticks / limit), or restart it from now when the frame is more
  than a period late;
- run the event loop at least once a millisecond while it waits, and once when it ends.
"""
import random
import struct

from harness import _MACHINES, program_write
from unicorn.x86_const import UC_X86_REG_RCX

FREQ = 10_000_000
TICK = FREQ // 1000
WAIT = "?Com_FrameWait@@YAHHH@Z"


class Clock:
    def __init__(self, start):
        self.qpc = start
        self.loops = []

    def fakes(self, env):
        def qpc(mu):
            self.qpc += 5
            program_write(mu, mu.reg_read(UC_X86_REG_RCX), struct.pack("<q", self.qpc))
            return 1

        def time_get_time(mu):
            return (self.qpc // TICK) & 0xFFFFFFFF

        def sleep(mu):
            self.qpc += (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF) * TICK

        def event_loop(mu):
            self.loops.append(self.qpc)
            _MACHINES[id(mu)].observed.append(("Com_EventLoop", mu.reg_read(UC_X86_REG_RCX) & 0xFF))

        return {"kernel32.dll!QueryPerformanceCounter": qpc, "winmm.dll!timeGetTime": time_get_time,
                "kernel32.dll!Sleep": sleep, "Com_EventLoop": event_loop}


def run(env, max_fps, start, next_frame, last_ms):
    clock = Clock(start)
    statics = {name: env.data(name) for name in ("s_qpcFrequency", "s_nextFrame", "s_frameTimer")}

    def setup(w):
        w.u64(statics["s_qpcFrequency"], FREQ)
        w.u64(statics["s_nextFrame"], next_frame)
        w.u64(statics["s_frameTimer"], 0)
        w.u32(env.original("sys_timeInitialized"), 1)
        w.u32(env.original("sys_timeBase"), 0)
        w.u32(env.original("com_frameTime"), last_ms)

    value, _, writes, observed = env.call(WAIT, [max_fps, 1000 // max_fps if max_fps else 1], "int", setup,
                                          clock.fakes(env))
    assert not isinstance(value, str), value

    def u(addr, size):
        if addr not in writes:
            return None
        return int.from_bytes(b"".join(writes[addr + i] for i in range(size)), "little")
    return value, u(statics["s_nextFrame"], 8), u(env.original("com_frameTime"), 4), clock, observed


def test_cadence_and_precision(env):
    r = random.Random(34)
    for _ in range(150):
        max_fps = r.choice([0, 60, 144, 240, 333, 1000])
        start = r.randrange(10**8, 10**9)
        period = FREQ // max_fps if max_fps else 0
        next_frame = start + r.choice([-3 * period - 7, -period // 2, -1, 0, 3, 499, period // 3, period, 12345])
        last_ms = start // TICK - r.choice([0, 1, 2, 7, 16])
        value, new_next, frame_ms, clock, observed = run(env, max_fps, start, next_frame, last_ms)
        end = clock.qpc
        now_ms = end // TICK
        # not before the deadline nor before the millisecond clock moved, and promptly after both
        assert end >= next_frame and now_ms - last_ms >= 1
        due = max(next_frame, (last_ms + 1) * TICK, start)
        # while the millisecond clock hasn't moved the wait polls it every quarter millisecond
        slack = TICK // 4 + 50 if (last_ms + 1) * TICK > start else 500
        assert end - due <= slack, (max_fps, end - due)
        assert value == now_ms - last_ms and frame_ms == now_ms
        # the cadence
        # (end is the counter value read when the frame was let go: the last read before returning)
        if period and end - next_frame < period:
            assert new_next == next_frame + period, (max_fps, new_next, next_frame + period)
        else:
            assert new_next == end + period, (max_fps, new_next, end + period)
        # the event loop at least once a millisecond, and every time with "no poll"
        gaps = [b - a for a, b in zip([start] + clock.loops, clock.loops)]
        assert all(g <= TICK + 50 for g in gaps), max(gaps)
        assert observed and all(c == ("Com_EventLoop", 0) for c in observed)


def test_steady_rate(env):
    # frame after frame at 144 with no work in between: starts exactly 1/144 s apart, 144 per second on average
    start, next_frame, last_ms = 10**8, 10**8, 10**8 // TICK - 7
    period = FREQ // 144
    starts = []
    for _ in range(40):
        value, next_frame, last_ms, clock, _ = run(env, 144, start, next_frame, last_ms)
        starts.append(clock.qpc)
        start = clock.qpc + 2000  # 0.2 ms of frame work
    deltas = [b - a for a, b in zip(starts, starts[1:])]
    assert all(abs(d - period) <= 500 for d in deltas), deltas
    assert abs((starts[-1] - starts[0]) / (len(starts) - 1) - period) < 50
