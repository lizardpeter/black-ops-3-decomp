"""Hand-written cases for Com_TimeScaleMsec (qcommon/common.cpp).

msec 1..300 (and 0 once in a while: the original divides by it as a float); slow motion off, delayed or ramping
(start/end timescales up, down, equal, NaN; start/end msec equal or not; com_codeTimeScale before, at and past the
end); com_timescale and dev_timescale 1 or not; com_fixedtime 0 or an int; com_fixedtime_float 0 or a fraction;
exactly reaching the end timescale; the demo playing with playbackMode or not; g_acculMsec and s_fixedtime_frac carried in. Dvar_GetFloat and
Dvar_GetInt answer per dvar from the case and are observed. The return and every global it writes are compared.

Mutation check: ten mutations (delay test, both ramp-end comparisons, the end store, the dev_timescale factor, the
fixed-time ratio, the carried g_acculMsec, the demo test, the carried fraction, the clamp) are all caught.
"""
import math
import random
import struct

import syms
from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_XMM0

SYM = "?Com_TimeScaleMsec@@YAHH@Z"
DVARS = {"com_timescale": 0x7000, "dev_timescale": 0x7100, "com_fixedtime": 0x7200, "com_fixedtime_float": 0x7300}


def _getter(kind, values):
    by_ptr = {}

    def fn(mu):
        ptr = mu.reg_read(UC_X86_REG_RCX)
        name = by_ptr.get(ptr, "?")
        _MACHINES[id(mu)].observed.append((kind, name))
        v = values.get(name, 0)
        if kind == "Dvar_GetFloat":
            mu.reg_write(UC_X86_REG_XMM0, struct.unpack("<I", struct.pack("<f", v))[0])
            return None
        return v & 0xFFFFFFFF
    fn.by_ptr = by_ptr
    return fn


def inputs():
    r = random.Random(0x142216EB0)
    out = []
    for _ in range(400):
        msec = r.choice([1, 16, 33, 50, r.randrange(1, 300), 0]) if r.random() > 0.02 else 0
        enable = r.choice([0, 1, 1])
        delay = r.choice([0, 0, -5, 10, 1000])
        start_ts = r.choice([1.0, 0.25, 0.5, 2.0])
        end_ts = r.choice([1.0, 0.25, 0.5, 2.0, start_ts, float("nan")])
        start_ms = r.randrange(0, 1000)
        end_ms = r.choice([start_ms, start_ms + r.randrange(1, 3000), start_ms - 100])
        code = r.choice([1.0, start_ts, end_ts if not math.isnan(end_ts) else 1.0, r.uniform(0.1, 2.5)])
        if r.random() < 0.1:
            # The ramp lands exactly on the end timescale: 0.5 over twice msec is a step of 0.25.
            enable, delay, msec = 1, 0, r.choice([8, 16, 50])
            start_ts, end_ts = r.choice([(0.5, 1.0), (1.0, 0.5)])
            start_ms, end_ms = 0, 2 * msec
            code = end_ts - (0.25 if end_ts > start_ts else -0.25)
        values = {"com_timescale": r.choice([1.0, 1.0, 0.5, 2.0]), "dev_timescale": r.choice([1.0, 1.0, 0.3]),
                  "com_fixedtime": r.choice([0, 0, 0, 16, 50]),
                  "com_fixedtime_float": r.choice([0.0, 0.0, 16.5, 33.333, 0.4])}
        demo_state = r.choice([0, 2, 2, 3])
        playback = r.choice([0, 1])
        accul = r.choice([0.0, r.random()])
        frac = r.choice([0.0, r.random()])

        getf = _getter("Dvar_GetFloat", values)
        geti = _getter("Dvar_GetInt", values)

        def setup(w, enable=enable, delay=delay, start_ts=start_ts, end_ts=end_ts, start_ms=start_ms, end_ms=end_ms,
                  code=code, demo_state=demo_state, playback=playback, accul=accul, frac=frac, getf=getf, geti=geti):
            s = syms.va("g_slowmoCommon")
            w.write(s, bytes([enable, 0, 0, 0]) + struct.pack("<iiffii", 0, delay, start_ts, end_ts, start_ms, end_ms))
            w.write(syms.va("com_codeTimeScale"), struct.pack("<f", code))
            w.write(syms.va("com_timescaleValue"), struct.pack("<f", -7.0))
            w.write(syms.va("g_acculMsec"), struct.pack("<f", accul))
            w.write(syms.va("s_fixedtime_frac"), struct.pack("<f", frac))
            w.write(syms.va("demo") + 0x98, struct.pack("<iB", demo_state, playback))
            for name, ptr in DVARS.items():
                w.u64(syms.va(name), ptr)
                getf.by_ptr[ptr] = name
                geti.by_ptr[ptr] = name

        out.append({"args": [msec], "setup": setup, "fakes": {"Dvar_GetFloat": getf, "Dvar_GetInt": geti}})
    return out


CASES = [{"symbol": SYM, "ret": "int", "inputs": inputs()}]
