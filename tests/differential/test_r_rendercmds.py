"""Hand-written cases for gfx_d3d/r_rendercmds.cpp.

R_BeginRemoteScreenUpdate / R_EndRemoteScreenUpdate: per case the cached thread id (the TLS slot: 0, the main
thread's id or another), GetCurrentThreadId's answer, s_mainThreadId, the disable counter, r_startedRenderThread,
primaryLocalClient (-1, 0, 1) with that client's connection state, r_remoteScreenUpdateInGame, the nesting and the
acknowledge flag are random. SetEvent, Sleep, R_SyncRenderThread and 1423BEC80 are faked and observed; the faked
R_SyncRenderThread sets the acknowledge flag after a random number of calls, so End's two waits run 0..3 times.
The globals left behind (nesting, flag, wait counter, the TLS cache) and the calls are compared.

Mutation check: see the commit adding this file.
"""
import random
import struct

import syms
from harness import TLS_BLOCK, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX

BEGIN = "?R_BeginRemoteScreenUpdate@@YAXXZ"
END = "?R_EndRemoteScreenUpdate@@YAXXZ"
MAIN = 0x1234
TLS_SLOT = 0x2B0  # offset of the cached thread id in the TLS block
SYNC_STATE = {}   # id(machine) -> wait progress of the faked R_SyncRenderThread


def _record(name, with_rcx=False):
    def fn(mu):
        m = _MACHINES[id(mu)]
        m.observed.append((name, mu.reg_read(UC_X86_REG_RCX)) if with_rcx else (name,))
        return 0
    return fn


def _sync(waits):
    """Sets the acknowledge flag on the waits[i]-th call of wait i. Counted per machine, reset by each case's setup:
    the original and the reconstruction each start from zero."""
    state = SYNC_STATE

    def fn(mu):
        m = _MACHINES[id(mu)]
        m.observed.append(("R_SyncRenderThread",))
        s = state.setdefault(id(mu), {"wait": 0, "n": 0})
        s["n"] += 1
        if s["n"] >= waits[min(s["wait"], len(waits) - 1)]:
            mu.mem_write(syms.va("r_remoteScreenUpdateAck"), struct.pack("<i", 1))
            s["wait"] += 1
            s["n"] = 0
        return None
    return fn


def _thread_id(value):
    def fn(mu):
        _MACHINES[id(mu)].observed.append(("GetCurrentThreadId",))
        return value
    return fn


def inputs(seed):
    r = random.Random(seed)
    out = []
    for _ in range(200):
        cached = r.choice([0, 0, MAIN, MAIN, 0x999])
        current = r.choice([MAIN, MAIN, 0x777])
        disabled = r.choice([0, 0, 0, 1, -1])
        started = r.choice([0, 1, 1, 1])
        client = r.choice([-1, 0, 1])
        state = r.choice([0, 9, 11, 11])
        ingame = r.choice([0, 1])
        nesting = r.choice([0, 1, 1, 2, 5, -1])
        ack = r.choice([0, 0, 1])
        waits = [r.randrange(1, 4), r.randrange(1, 4)]

        def setup(w, cached=cached, disabled=disabled, started=started, client=client, state=state, ingame=ingame,
                  nesting=nesting, ack=ack):
            SYNC_STATE.pop(id(w.m.mu), None)
            w.write(TLS_BLOCK + TLS_SLOT, struct.pack("<Q", cached))
            w.u64(syms.va("s_mainThreadId"), MAIN)
            w.write(syms.va("dword_1486F0D98"), struct.pack("<i", disabled))
            w.write(syms.va("r_startedRenderThread"), bytes([started]))
            w.write(syms.va("primaryLocalClient"), struct.pack("<i", client))
            for i in range(2):
                w.write(syms.va("clientUIActives") + 0x1078 * i + 8, struct.pack("<i", state if i == client else 0))
            w.write(syms.va("r_remoteScreenUpdateInGame"), struct.pack("<i", ingame))
            w.write(syms.va("dx_remoteScreenUpdateNesting"), struct.pack("<i", nesting))
            w.write(syms.va("r_remoteScreenUpdateAck"), struct.pack("<i", ack))
            w.write(syms.va("dword_147C79C08"), struct.pack("<i", 0))
            w.u64(syms.va("s_rendererEvent"), 0xEEE0)

        fakes = {"KERNEL32.dll!GetCurrentThreadId": _thread_id(current), "KERNEL32.dll!SetEvent": _record("SetEvent", True),
                 "KERNEL32.dll!Sleep": _record("Sleep", True), "R_SyncRenderThread": _sync(waits),
                 "sub_1423BEC80": _record("1423BEC80")}
        out.append({"args": [], "setup": setup, "fakes": fakes})
    return out


CASES = [{"symbol": BEGIN, "ret": "void", "inputs": inputs(0x141DCD4D0)},
         {"symbol": END, "ret": "void", "inputs": inputs(0x141DCD590)}]
