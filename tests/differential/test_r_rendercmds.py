"""Hand-written cases for gfx_d3d/r_rendercmds.cpp.

R_BeginRemoteScreenUpdate / R_EndRemoteScreenUpdate: per case the cached thread id (the TLS slot: 0, the main
thread's id or another), GetCurrentThreadId's answer, s_mainThreadId, the disable counter, r_startedRenderThread,
primaryLocalClient (-1, 0, 1) with that client's connection state, r_remoteScreenUpdateInGame, the nesting and the
acknowledge flag are random. SetEvent, Sleep, R_SyncRenderThread and 1423BEC80 are faked and observed; the faked
R_SyncRenderThread sets the acknowledge flag after a random number of calls, so End's two waits run 0..3 times.
The globals left behind (nesting, flag, wait counter, the TLS cache) and the calls are compared.

R_SyncRenderThread, sub_141DCAC80 and sub_141DCAD40: the waits are faked to time out a random number of times; the job counters
and the published frontend are cleared by the faked Sleep, one per call, so every wait loop runs. The events set, reset
and waited for, in order, the average of the waits (with a counter that moves by a random amount) and the globals
are compared.

Mutation check: see the commit adding this file.
"""
import random
import struct

import syms
from harness import TLS_BLOCK, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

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
                 "KERNEL32.dll!Sleep": _record("Sleep", True), "?R_SyncRenderThread@@YAHXZ": _sync(waits),
                 "sub_1423BEC80": _record("1423BEC80")}
        out.append({"args": [], "setup": setup, "fakes": fakes})
    return out


SYNC = "?R_SyncRenderThread@@YAHXZ"
IDLE = "?sub_141DCAC80@@YAXXZ"
HAND_OVER = "?sub_141DCAD40@@YAXXZ"
RENDER = 0x4321
JOBS = """1431633A0 1431632E0 143163100 143141240 143141420 143141180 1431412A0 1431413A0 1431630A0 143163340 14A32C268 143163160
143163450 143163280 143388760 143162680 143162320 143162380 143141590 143162620 143141320 1431633F0 143162C20 143163220
1431631C0""".split()
PROGRESS = {}


def _wait(timeouts):
    """WaitForSingleObject: times out as often as the list says, then succeeds."""
    def fn(mu):
        _MACHINES[id(mu)].observed.append(("Wait", mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF))
        s = PROGRESS.setdefault(id(mu), {"wait": 0, "ticks": 0})
        s["wait"] += 1
        return timeouts[(s["wait"] - 1) % len(timeouts)]
    return fn


def _sleep(mu):
    """Finishes one job, or takes the published frontend."""
    _MACHINES[id(mu)].observed.append(("Sleep", mu.reg_read(UC_X86_REG_RCX)))
    for va in ["qword_" + j for j in JOBS] + ["s_publishedFrontEnd"]:
        if any(mu.mem_read(syms.va(va), 8)):
            mu.mem_write(syms.va(va), b"\0" * 8)
            break
    return None


def _counter(steps):
    def fn(mu):
        s = PROGRESS.setdefault(id(mu), {"wait": 0, "ticks": 0})
        s["ticks"] += 1
        mu.mem_write(mu.reg_read(UC_X86_REG_RCX), struct.pack("<q", steps[(s["ticks"] - 1) % 2]))
        return 1
    return fn


def hand_over_inputs(seed):
    r = random.Random(seed)
    out = []
    for _ in range(120):
        cached = r.choice([0, MAIN, MAIN, RENDER, 0x999])
        current = r.choice([MAIN, RENDER, 0x777])
        nesting = r.choice([0, 0, 1, 2])
        started = r.choice([0, 1])
        published = r.choice([0, 0x1234000])
        jobs = [r.choice([0, 0, 0, 1, 0x100000000]) for _ in JOBS]
        slot = r.choice([0, 5, 30, 31, 32, -1])
        waits = [r.uniform(0, 4) for _ in range(32)]
        steps = [r.randrange(0, 1 << 40)]
        steps.append(steps[0] + r.choice([0, 1, 12345, 1 << 30, -5]))
        timeouts = [0x102] * r.randrange(0, 3) + [0]
        together = r.choice([0, 0, 1, 2, -1])

        def setup(w, cached=cached, nesting=nesting, started=started, published=published, jobs=jobs, slot=slot, waits=waits):
            PROGRESS.pop(id(w.m.mu), None)
            w.write(TLS_BLOCK + TLS_SLOT, struct.pack("<Q", cached))
            w.u64(syms.va("s_mainThreadId"), MAIN)
            w.u64(syms.va("s_renderThreadId"), RENDER)
            w.write(syms.va("dx_remoteScreenUpdateNesting"), struct.pack("<i", nesting))
            w.write(syms.va("r_startedRenderThread"), bytes([started]))
            for i, name in enumerate(("s_renderThreadDone", "s_renderThreadIdle", "unk_1598048A0", "s_rendererEvent")):
                w.u64(syms.va(name), 0xEE00 + i)
            w.u64(syms.va("s_publishedFrontEnd"), published)
            w.u64(syms.va("frontEndDataOut"), 0x7770000)
            for name, left in zip(JOBS, jobs):
                w.u64(syms.va("qword_" + name), left)
            w.write(syms.va("flt_159B46820"), struct.pack("<32f", *waits))
            w.write(syms.va("flt_159B468A0"), struct.pack("<f", sum(waits)))
            w.write(syms.va("dword_159B468A4"), struct.pack("<i", slot))
            w.write(syms.va("com_msecPerTick"), struct.pack("<d", 0.0001))
            w.u64(syms.va("unk_1486BF710"), 0xD0D0)

        def ended(mu):
            """The nested loading screen ends one at a time."""
            _MACHINES[id(mu)].observed.append(("End",))
            va = syms.va("dx_remoteScreenUpdateNesting")
            mu.mem_write(va, struct.pack("<i", struct.unpack("<i", mu.mem_read(va, 4))[0] - 1))
            return None

        fakes = {"KERNEL32.dll!GetCurrentThreadId": _thread_id(current), "KERNEL32.dll!SetEvent": _record("SetEvent", True),
                 "KERNEL32.dll!ResetEvent": _record("ResetEvent", True), "KERNEL32.dll!Sleep": _sleep,
                 "KERNEL32.dll!WaitForSingleObject": _wait(timeouts), "KERNEL32.dll!QueryPerformanceCounter": _counter(steps),
                 BEGIN: _record("Begin"), END: ended, "?R_BeginFrame@@YAXXZ": _record("BeginFrame"),
                 "Dvar_GetInt": lambda mu, together=together: together & 0xFFFFFFFF}
        out.append({"args": [], "setup": setup, "fakes": fakes})
    return out


CASES = [{"symbol": SYNC, "ret": "int", "inputs": hand_over_inputs(0x142253630)},
         {"symbol": IDLE, "ret": "void", "inputs": hand_over_inputs(0x141DCAC80)},
         {"symbol": HAND_OVER, "ret": "void", "inputs": hand_over_inputs(0x141DCAD40)},
         {"symbol": BEGIN, "ret": "void", "inputs": inputs(0x141DCD4D0)},
         {"symbol": END, "ret": "void", "inputs": inputs(0x141DCD590)}]
