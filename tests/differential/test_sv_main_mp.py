"""Hand-written cases for server_mp/sv_main_mp.cpp.

SV_Frame: msec random (0, -1, small, any int); sv_allowSelfTick, sv_killServer and sv_killReason (null, an empty
string or a reason in scratch) set per case. Dvar_GetBool (sv_running) and the pause check 142325D00 answer per
case; Com_Shutdown (with the reason's text), SV_WaitServer and SV_FrameInternal (with msec) are faked and
observed, so which path runs, with which arguments, and the globals left behind are compared.

Mutation check: see the commit adding this file.
"""
import random

import syms
from harness import SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX

SYM = "?SV_Frame@@YAHH@Z"
REASON = SCRATCH + 0x400


def _record(name, with_arg=False, read_string=False):
    def fn(mu):
        arg = mu.reg_read(UC_X86_REG_RCX)
        if read_string:
            arg = bytes(mu.mem_read(arg, 32)).split(b"\0")[0]
        elif with_arg:
            arg &= 0xFFFFFFFF
        _MACHINES[id(mu)].observed.append((name, arg) if (with_arg or read_string) else (name,))
        return None
    return fn


def _answer(value):
    return lambda mu: value


def inputs():
    r = random.Random(0x142327390)
    out = []
    for _ in range(200):
        msec = r.choice([0, 0, 0, -1, 1, 16, 50, r.randrange(-(1 << 31), 1 << 31)])
        allow = r.choice([0, 1])
        kill = r.choice([0, 0, 1])
        reason = r.choice(["null", "empty", "text"])
        running = r.choice([0, 1])
        paused = r.choice([0, 1])

        def setup(w, allow=allow, kill=kill, reason=reason):
            w.write(syms.va("sv_allowSelfTick"), bytes([allow]))
            w.write(syms.va("sv_killServer"), bytes([kill]))
            w.write(syms.va("s_runningUILevel"), b"\0")
            text = {"empty": b"\0", "text": b"EXE_DISCONNECTED_FROM_SERVER\0"}.get(reason)
            if text:
                w.m.mu.mem_write(REASON, text)
            w.u64(syms.va("sv_killReason"), REASON if text else 0)

        fakes = {"Dvar_GetBool": _answer(running), "sub_142325D00": _answer(paused),
                 "Com_Shutdown": _record("Com_Shutdown", read_string=True), "SV_WaitServer": _record("SV_WaitServer"),
                 "SV_FrameInternal": _record("SV_FrameInternal", with_arg=True)}
        out.append({"args": [msec & 0xFFFFFFFF], "setup": setup, "fakes": fakes})
    return out


CASES = [{"symbol": SYM, "ret": "int", "inputs": inputs()}]
