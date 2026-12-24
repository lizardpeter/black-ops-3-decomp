"""A list of calls to the exe's own functions in one run, with an enhanced library inside or without (exe_callers.redirects)."""
import hashlib
import struct

import unicorn.x86_const as X

import x64_driver
from exe_callers import MEMCMP, STRCMP, Heap, export, memcmp, redirects, strcmp
from harness import SCRATCH

DRIVER = r"""
typedef unsigned long long u64;
typedef struct { u64 (*fn)(u64, u64, u64, u64, u64, u64, u64, u64, u64, u64); u64 a[10], result; } Call;
int Run(Call *first, int n) { for (int i = 0; i < n; i++) { Call *c = first + i;
    for (int k = 0; k < 10; k++) if (c->a[k] >> 32 == 0x5E5E5E5E) c->a[k] = first[(unsigned)c->a[k]].result;  /* Script.result */
    c->result = c->fn(c->a[0], c->a[1], c->a[2], c->a[3], c->a[4], c->a[5], c->a[6], c->a[7], c->a[8], c->a[9]); } return n; }
"""
AREA, AREA_SIZE = 0x68000000, 0x1000000  # not rolled back after a call
CALLS, DATA, HEAP = AREA, AREA + 0x10000, AREA + 0x400000


class Script:
    """Calls to functions of the exe in one run, and the memory they share. `library`: the exe's functions that go on in the DLL's."""
    library = ()

    def prepare(self, w):
        """More to do before the calls."""

    def __init__(self, env, enhanced):
        self.env, self.enhanced, self.calls, self.at, self.blocks = env, enhanced, [], DATA, []
        self.heap, self.drawn, self.fakes = Heap(HEAP, AREA + AREA_SIZE - HEAP), [], {}
        mu = env.machine.mu
        if not any(low <= AREA <= high for low, high, _ in mu.mem_regions()):
            mu.mem_map(AREA, AREA_SIZE)

    def data(self, content):
        """Memory with this in it, and 0xCC after it."""
        at, self.at = self.at, self.at + len(content) + 47 & ~15
        self.blocks.append((at, bytes(content)))
        return at

    def call(self, fn, *args):
        self.calls.append((self.env.original(fn) if isinstance(fn, str) else fn, [a & (1 << 64) - 1 for a in args]))
        return len(self.calls) - 1

    @staticmethod
    def result(call):
        """An argument: what an earlier call returned."""
        return 0x5E5E5E5E << 32 | call

    def more_fakes(self):
        return {}

    def read(self, at, n):
        return bytes(self.env.machine.mu.mem_read(at, n))

    def run(self, seed=0):
        env, mu, m = self.env, self.env.machine.mu, self.env.machine
        entered = []

        def draw(n):
            self.drawn.append(hashlib.shake_128(f"{seed} {len(self.drawn)}".encode()).digest(n))
            return self.drawn[-1]

        def random_bytes(mu):  # (algorithm or object, out, size)
            m._emulated_write(mu.reg_read(X.UC_X86_REG_RDX), draw(mu.reg_read(X.UC_X86_REG_R8) & 0xFFFFFFFF))
            return 0
        self.random_bytes = random_bytes
        fakes = {at: fn for name, fn in {**self.heap.fakes(), "bcrypt.dll!BCryptGenRandom": random_bytes, MEMCMP: memcmp, STRCMP: strcmp,
                                         **self.fakes, **self.more_fakes()}.items() for at in env.at(name)}
        code, entry = x64_driver.build(DRIVER, "Run")

        def setup(w):
            w.write(SCRATCH, code)
            self.prepare(w)
            mu.mem_write(DATA, b"\xCC" * (self.at - DATA + 64))
            for at, content in self.blocks:
                mu.mem_write(at, content)
            for i, (fn, args) in enumerate(self.calls):
                mu.mem_write(CALLS + 96 * i, struct.pack("<12Q", fn, *(args + [0] * 10)[:10], 0))
        mu.ctl_flush_tb()
        at = redirects(env, self.library) if self.enhanced else {}
        for name in self.library:
            at[env.dll.exports[export(env, name)]] = lambda mu: entered.append(1)
        assert len(self.calls) * 96 <= DATA - CALLS
        got = m.call(SCRATCH + entry, [CALLS, len(self.calls)], "int", setup, fakes, at=at, limit=0)
        assert got[0] == len(self.calls), got[0]
        assert bool(entered) == self.enhanced, "the wrong library ran"
        self.results = [struct.unpack("<i", self.read(CALLS + 96 * i + 88, 4))[0] for i in range(len(self.calls))]
        for at, content in self.blocks:
            end = at + len(content)
            assert self.read(end, 16) == b"\xCC" * 16, f"wrote past the end of a block of {len(content)} bytes"
        return self.results


def both(env, script, build, seed=0):
    """What the check returns that `build` makes of each script: the original's, the enhanced's."""
    out = []
    for enhanced in (False, True):
        s = script(env, enhanced)
        check = build(s)
        s.run(seed)
        out.append(check())
        assert not s.heap.live, "memory kept"
    return out
