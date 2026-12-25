"""Hand-written cases for qcommon/common.cpp's Com_Frame (1422174C0).

Com_Frame is the main loop body: the frame rate limit and wait, com_smoothFrames, the deferred calls, the fs_game mod
check, the command buffers, the GDK task queue, the server frame, the client frame and the frame-time histories.
Every function it calls is faked and recorded with its arguments (the client frame with its float); the dvars it
reads get sentinel pointers that the faked Dvar_GetInt / Dvar_GetBool answer per case. The clocks are scripted:
timeGetTime returns a millisecond clock that Sleep advances (so the waits end), and QueryPerformanceCounter a counter
that moves by a per-case step per call. Each case draws the dvars (com_maxfps 0..1000 and below 0, the server limit,
com_smoothFrames, sv_running, ...), the time since the last frame (including a clock that went backwards), the
smoothing state, the frame-time history indexes (31 wraps), the connection states, the deferred calls (some
pending, a hold that Sleep(0) releases), fs_game (absent, a string or a session-mode variant, equal to the loaded
one or not) and the server kill. The globals it writes are compared, and the calls in order.

Mutation check: see the commit adding this file.
"""
import random
import struct

import syms
from harness import _MACHINES, HEAP, HEAP_SIZE, program_write
from unicorn.x86_const import (UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_XMM2)

SYM = "?Com_Frame@@YAXXZ"
DVARS = ["com_maxfps", "com_smoothFrames", "com_forceSVLockStep", "com_statmon", "sv_running", "sv_paused",
         "cl_paused", "allowTaskManagerRSU", "ui_level_sv", "dvar_DC3DB9C4"]
SENTINEL = {name: 0x6200_0000_0000 + 0x40 * i for i, name in enumerate(DVARS)}
RECORDED = ["?R_BeginRemoteScreenUpdate@@YAXXZ", "?R_EndRemoteScreenUpdate@@YAXXZ", "TaskManager2_ProcessTasks", "?sub_142218A60@@YAXXZ", "sub_1421F0750", "sub_142218640",
            "sub_142218730", "UGC_LoadModByPublisherId", "Cbuf_Execute", "ProcessInviteJoin", "?Com_TimeScaleMsec@@YAHH@Z",
            "Demo_Frame", "Com_Shutdown", "sub_142325D00", "SV_WaitServer", "SV_FrameInternal", "?SV_Frame@@YAHH@Z",
            "?sub_1413ED0D0@@YAXXZ", "?NetStats_Frame@@YAXXZ", "BG_Cache_CheckForChecksumMismatchForClient", "?sub_1422170E0@@YAXXZ",
            "SCR_UpdateScreen", "?GPad_UpdateRumbles@@YAXH@Z", "?GPad_StopRumbles@@YAXH@Z", "StatMon_Warning", "ScopedCriticalSection_Construct",
            "ScopedCriticalSection_Destruct", "?Com_EventLoop@@YAX_N@Z"]


def regs(mu):
    return [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]


def record(mu, *values):
    _MACHINES[id(mu)].observed.append(values)


def s32(v):
    v &= 0xFFFFFFFF
    return v - (1 << 32) if v >> 31 else v


def byte_arg(name):
    return lambda mu: record(mu, name, regs(mu)[0] & 0xFF)


def int_args(name, *which):
    return lambda mu: record(mu, name, *[s32(regs(mu)[i]) for i in which])


# the arguments each recorded function takes (stack addresses, such as the scoped lock's, are left out)
ARGS = {
    "?Com_EventLoop@@YAX_N@Z": byte_arg,
    "ScopedCriticalSection_Construct": lambda n: int_args(n, 1, 2),
    "ScopedCriticalSection_Destruct": lambda n: int_args(n),
    "TaskManager2_ProcessTasks": lambda n: int_args(n, 0),
    "UGC_LoadModByPublisherId": lambda n: (lambda mu: record(mu, n, s32(regs(mu)[0]), _MACHINES[id(mu)].read_cstr(regs(mu)[1]) if regs(mu)[1] else None, regs(mu)[2] & 0xFF)),
    "Cbuf_Execute": lambda n: int_args(n, 0, 1),
    "ProcessInviteJoin": lambda n: (lambda mu: record(mu, n, regs(mu)[0])),
    "Demo_Frame": lambda n: int_args(n, 0, 1),
    "Com_Shutdown": lambda n: (lambda mu: record(mu, n, _MACHINES[id(mu)].read_cstr(regs(mu)[0]))),
    "SV_FrameInternal": lambda n: int_args(n, 0),
    "?SV_Frame@@YAHH@Z": lambda n: int_args(n, 0),
    "BG_Cache_CheckForChecksumMismatchForClient": lambda n: int_args(n, 0, 1),
    "?GPad_UpdateRumbles@@YAXH@Z": lambda n: int_args(n, 0),
    "?GPad_StopRumbles@@YAXH@Z": lambda n: int_args(n, 0),
    "StatMon_Warning": lambda n: int_args(n, 0),
}


class State:
    def __init__(self, r):
        self.r = r
        self.dvars = {
            "com_maxfps": r.choice([0, 0, -5, 1, 30, 60, 125, 144, 240, 333, 500, 999, 1000, 1001]),
            "com_smoothFrames": r.choice([0, 1, 1]), "com_forceSVLockStep": r.choice([0, 0, 1]),
            "com_statmon": r.choice([0, 1]), "sv_running": r.choice([0, 1]), "sv_paused": r.choice([0, 0, 3]),
            "cl_paused": r.choice([0, 0, 1]), "allowTaskManagerRSU": r.choice([0, 1]),
            "ui_level_sv": r.choice([0, 1, 1]), "dvar_DC3DB9C4": r.choice([0, 1, 2]),
        }
        self.limit = r.choice([0, 0, -1, 30, 100, 144, 2000])
        self.step = r.choice([0, 1, 1, 2, 5, 17])        # ms each timeGetTime call moves the clock
        self.qpc_step = r.choice([1, 1000, 123457, 1 << 40])
        self.returns = {n: r.choice([0, 1]) for n in ("sub_1421F0750", "sub_142218640", "sub_142218730",
                                                       "sub_142325D00", "Live")}
        self.server_msec = r.choice([None, None, 7, 0])     # None: echo the frame msec
        self.dispatch = r.choice([0, 0, 1, 3])
        self.hold_sleeps = r.choice([0, 0, 2])

    def reset(self, base):
        self.clock = base
        self.qpc = 0x1000_0000
        self.dispatched = 0
        self.holds = self.hold_sleeps


def fakes(state):
    def time_get_time(mu):
        state.clock = (state.clock + state.step) & 0xFFFFFFFF
        return state.clock

    def sleep(mu):
        ms = regs(mu)[0] & 0xFFFFFFFF
        record(mu, "Sleep", ms)
        state.clock = (state.clock + ms) & 0xFFFFFFFF
        if ms == 0 and state.holds:
            state.holds -= 1
            if not state.holds:
                program_write(mu, syms.va("com_deferredCallsHold"), b"\0\0\0\0")

    def qpc(mu):
        state.qpc += state.qpc_step
        program_write(mu, regs(mu)[0], struct.pack("<q", state.qpc))
        return 1

    def dvar_get(kind):
        def fn(mu):
            name = next(n for n, v in SENTINEL.items() if v == regs(mu)[0])
            record(mu, kind, name)
            return state.dvars[name] & 0xFFFFFFFF
        return fn

    def recorder(name, nargs, ret=None):
        def fn(mu):
            args = [s32(a) for a in regs(mu)[:nargs]]
            record(mu, name, *args)
            if callable(ret):
                return ret(args) & 0xFFFFFFFF
            return ret
        return fn

    def client_frame(mu):
        a = regs(mu)
        xmm2 = mu.reg_read(UC_X86_REG_XMM2) & 0xFFFFFFFF
        record(mu, "CL_RunOncePerClientFrame", s32(a[0]), s32(a[1]), xmm2)

    def dispatch(mu):
        a = regs(mu)
        record(mu, "XTaskQueueDispatch", a[0], a[1] & 0xFFFFFFFF, a[2] & 0xFFFFFFFF)
        state.dispatched += 1
        return 1 if state.dispatched <= state.dispatch else 0

    def live(mu):
        a = regs(mu)
        record(mu, "Live_GetConnectivityInformation", s32(a[0]), a[2] & 0xFFFFFFFF)
        return state.returns["Live"]

    def variant(mu):
        record(mu, "Dvar_GetSessionModeSpecificDvarInternal", regs(mu)[0], s32(regs(mu)[1]))
        return state.variant

    def string_value(mu):
        record(mu, "sub_142396F80", regs(mu)[0])
        return state.string_value

    out = {
        "WINMM.dll!timeGetTime": time_get_time, "KERNEL32.dll!Sleep": sleep,
        "KERNEL32.dll!QueryPerformanceCounter": qpc,
        "Dvar_GetInt": dvar_get("Dvar_GetInt"), "Dvar_GetBool": dvar_get("Dvar_GetBool"),
        "Com_GetClientFpsLimit": recorder("Com_GetClientFpsLimit", 1, lambda a: state.limit),
        "CL_RunOncePerClientFrame": client_frame, "XTaskQueueDispatch": dispatch,
        "Live_GetConnectivityInformation": live, "Dvar_GetSessionModeSpecificDvarInternal": variant, "sub_142396F80": string_value,
        state.deferred_fn: lambda mu: record(mu, "deferred", regs(mu)[0]),
    }
    for name in RECORDED:
        if name in ("sub_1421F0750", "sub_142218640", "sub_142218730", "sub_142325D00"):
            out[name] = recorder(name, 1 if name == "sub_1421F0750" else 0, (lambda n: lambda a: state.returns[n])(name))
        elif name == "?Com_TimeScaleMsec@@YAHH@Z":
            out[name] = recorder(name, 1, lambda a: a[0] if state.server_msec is None else state.server_msec)
        else:
            out[name] = ARGS.get(name, (lambda n: recorder(n, 0)))(name)
    return out


def history(r):
    return struct.pack("<32f", *[r.choice([0.0, 1.5, 16.6, 7.0]) for _ in range(32)]) + \
        struct.pack("<fi", r.choice([0.0, 100.0, 250.5]), r.choice([0, 5, 30, 31]))


def setup(state, r):
    base = r.choice([0, 1000, 0xFFFFFF00, 123456])
    last_gap = r.choice([0, 1, 3, 6, 7, 16, 41, 300, 7000, -5])
    controller = r.choice([0, 0, 1])
    smooth_msec = [r.choice([0, 5, 40, 1000, -3]) for _ in range(3)]
    smooth_sec = [r.choice([0.0, 0.004, 0.04, 1.0]) for _ in range(3)]
    states = [r.choice([0, 4, 6, 9, 10, 11, 12]) for _ in range(2)]
    devices = [(r.choice([0, 1, 5]), r.choice([0, 1, -1])) for _ in range(2)]
    deferred = r.choice([0, 0, 1, 3])
    pending = [r.choice([0, 1]) for _ in range(3)]
    fs = r.choice(["none", "string", "variant", "null"])
    game, loaded = r.choice([(b"mods/a", b"mods/a"), (b"mods/a", b"mods/b"), (b"", b""), (b"z", b"")])
    kill = r.choice([0, 0, 1])
    reason = r.choice([None, b"", b"KICKED"])
    ids = [r.choice([5, 9]), r.choice([5, 9])]

    v1 = r.choice([0, 1])
    v2 = r.choice([0, 1, 2, 7, 0x7FFFFFFF])
    v3 = history(r)
    v4 = history(r)
    v5 = r.choice([0.0001, 1e-7, 0.001])
    v6 = r.choice([0, 0, 77])
    v7 = r.choice([0, 1])
    v8 = r.choice([0, 1, 1])
    v9 = r.choice([7, 8])
    v10 = r.choice([7, 8])
    v11 = r.choice([0, 1, 0xF])
    v12 = r.choice([0, 1])
    v13 = r.choice([0, 1])
    v14 = r.choice([0, 0, 2])
    v15 = r.choice([0, 1])

    def apply(w):
        state.reset(base)
        for name, p in SENTINEL.items():
            w.u64(syms.va(name), p)
        w.u32(syms.va("primaryLocalClient"), controller)
        for i, (ctrl, lc) in enumerate(devices):
            w.u32(syms.va("clientGameStates") + 0x24 * i + 4, ctrl if ctrl != 5 else i)  # localClientNum
            w.u32(syms.va("clientGameStates") + 0x24 * i + 8, lc)  # controllerIndex
        for i, st in enumerate(states):
            w.u32(syms.va("clientUIActives") + 0x1078 * i + 8, st)  # connectionState
        w.u32(syms.va("sys_timeInitialized"), v1)
        w.u32(syms.va("sys_timeBase"), base)
        # the first Sys_Milliseconds is the clock step; the last frame started last_gap ms before it
        w.u32(syms.va("com_frameTime"), (state.step - last_gap) & 0xFFFFFFFF)
        w.u32(syms.va("com_lastFrameIndex"), v2)
        for i in range(3):
            w.u32(syms.va("com_smoothMsec") + 4 * i, smooth_msec[i])
            w.write(syms.va("com_smoothSeconds") + 4 * i, struct.pack("<f", smooth_sec[i]))
        w.write(syms.va("com_frameTimes"), v3)
        w.write(syms.va("com_clientFrameTimes"), v4)
        w.write(syms.va("com_msecPerTick"), struct.pack("<d", v5))
        w.u64(syms.va("com_pendingTime"), v6)
        w.write(syms.va("byte_158835226"), bytes([1 if deferred else v7]))
        w.u32(syms.va("dword_1599E7624"), deferred)
        w.u32(syms.va("com_deferredCallsHold"), 1 if state.hold_sleeps else 0)
        for i in range(deferred):
            entry = syms.va("com_deferredCalls") + 0x18 * i
            w.write(entry, bytes([pending[i]]))
            w.u64(entry + 8, state.deferred_fn)
            w.u64(entry + 0x10, 0x5000 + i)
        w.write(syms.va("s_runningUILevel"), bytes([v8]))
        w.write(syms.va("byte_158A58664"), loaded + b"\0")
        if fs == "none":
            w.u64(syms.va("fs_game"), 0)
        else:
            text = w.alloc(game + b"\0")
            dvar = w.alloc(bytes(0x40))
            w.m.mu.mem_write(dvar + 0x1C, struct.pack("<i", 0xF if fs == "variant" else v9))
            w.m.mu.mem_write(dvar + 0x28, struct.pack("<Q", 0 if fs == "null" else text))
            other = w.alloc(bytes(0x40))
            w.m.mu.mem_write(other + 0x1C, struct.pack("<i", v10))
            w.m.mu.mem_write(other + 0x28, struct.pack("<Q", text))
            state.variant = other
            state.string_value = text
            w.u64(syms.va("fs_game"), dvar)
        w.u32(syms.va("com_sessionModeState"), v11)
        w.u32(syms.va("sv_pausedTime"), 10)
        w.u64(syms.va("qword_148D06420"), 0x7700)
        w.u64(syms.va("qword_1548F7458"), ids[0] if v12 else 3)
        w.write(syms.va("byte_1548F76B8"), bytes([v13]))
        w.u32(syms.va("demo") + 0x98, v14)
        w.write(syms.va("sv_killServer"), bytes([kill]))
        w.u64(syms.va("sv_killReason"), 0 if reason is None else w.alloc(reason + b"\0"))
        w.u32(syms.va("dword_1491000E4"), v15)
        w.u64(syms.va("qword_154896EA8"), 1)
        w.u64(syms.va("qword_154896EB0"), 2)
        # the two ids the table points at
        for i in range(2):
            target = w.alloc(struct.pack("<Q", ids[i]))
            w.u64(syms.va("ptr_1433614D0") + 8 * i, target)
    return apply


def inputs():
    r = random.Random(1422174)
    out = []
    for _ in range(300):
        state = State(r)
        state.variant = state.string_value = 0
        state.deferred_fn = HEAP + HEAP_SIZE - 0x10  # a fake deferred function: hooked, never run
        out.append({"args": [], "fakes": fakes(state), "setup": setup(state, r)})
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs()}]
