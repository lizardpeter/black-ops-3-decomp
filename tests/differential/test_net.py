"""Hand-written cases for qcommon/net.cpp.

NetStats_Frame: s_nextTick (-1, past, now, future against a faked timeGetTime and sys_timeBase, with
sys_timeInitialized 0 or 1), the 60x5 sample table (small and large random values, so sums overflow in some
cases), the averaging bits, s_currSecond (0, 1..58, 59, 60, 200) and the five UI model indexes (0 or a pool entry
whose data is already the new value, another int, or another type). UI_Model_NotifySubscriptions is faked and
observed. The table, the pool entries, the counters and s_nextTick are compared.

Mutation check: see the commit adding this file.
"""
import random
import struct

import syms
from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX

SYM = "?NetStats_Frame@@YAXXZ"
NOW = 50000


def _notify(mu):
    _MACHINES[id(mu)].observed.append(("UI_Model_NotifySubscriptions", mu.reg_read(UC_X86_REG_RCX) & 0xFFFF))
    return None


def _time(value):
    return lambda mu: value


def inputs():
    r = random.Random(0x1422417C0)
    out = []
    for _ in range(200):
        init = r.choice([0, 1, 1])
        base = r.choice([0, 1000, 40000])
        now = NOW
        elapsed = (now - base) if init else 0
        tick = r.choice([-1, elapsed - 5, elapsed, elapsed + 1, elapsed + 5000])
        big = r.random() < 0.2
        table = [r.randrange(-(1 << 31), 1 << 31) if big else r.randrange(0, 500) for _ in range(300)]
        avg = r.randrange(0, 32)
        second = r.choice([0, 1, r.randrange(2, 59), 59, 60, 200])
        models = [r.choice([0, r.randrange(1, 40)]) for _ in range(5)]
        nodes = {m: (r.choice([0, 3, 3, 5]), r.choice([0, r.randrange(0, 30000)])) for m in models if m}

        def setup(w, init=init, base=base, tick=tick, table=table, avg=avg, second=second, models=models, nodes=nodes):
            w.write(syms.va("sys_timeInitialized"), struct.pack("<i", init))
            w.write(syms.va("sys_timeBase"), struct.pack("<i", base if init else 0))
            w.write(syms.va("s_nextTick"), struct.pack("<i", tick))
            w.write(syms.va("s_netstatsPerMin"), struct.pack("<300i", *table))
            w.write(syms.va("s_averageTypes"), struct.pack("<I", avg))
            w.write(syms.va("s_currSecond"), struct.pack("<i", second))
            w.write(syms.va("s_uiModels"), struct.pack("<5H", *models))
            for m, (dtype, value) in nodes.items():
                w.write(syms.va("s_modelNodePool") + 0x28 * m + 8, struct.pack("<iiq", dtype, 0, value))

        out.append({"args": [], "setup": setup,
                    "fakes": {"WINMM.dll!timeGetTime": _time(NOW)}})
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs(),
          "fakes": {"UI_Model_NotifySubscriptions": _notify}}]
