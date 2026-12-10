"""Hand-written cases for qcommon/common.cpp's sub_1422170E0 (the initial menu and lobby_beginPlay step of Com_Frame).

Each case draws: the primary local client (0 or 1); each client's active flag and connection state, including the
entry before clientUIActives that the original reads when no client has the picked controller; the clients'
localClientNum and controllerIndex (-1, 0, 1, 2); split screen absent or present, splitscreen_playerCount absent or
present with 0..3; the session mode (front end, with mode bits, 3, others); the stream progress (below, at and above
1, NaN); ui_level_sv, s_runningUILevel, s_uiScreen, ui_enabled; whether the critical section can be taken;
s_luaInFrontend and each root's initialScreenShown (s_rootData[-1] too, for controller -1); the message dialog model;
lobby_beginPlay (-1..3), the model found for lobbyRoot.beginPlay (none or one) and that node's data type and value.
The thread's TLS guard is set or not (the on-demand initializer is faked and observed) and some lock may already be
chained. Every call is faked and recorded with its arguments; the globals written are compared.

Mutation check: 17 mutations are all caught: the lock's leave, s_luaInFrontend, the initialScreenShown store, the
dialog test, UI_Model_SetInt's type test, the active count, the mode bits, the player count limit, the active index,
the controller fallback, the client fallback, the stream test (NaN), both menu conditions, the menu numbers, the
lobby_beginPlay range and where Dvar_SetInt sits.
"""
import random
import struct

import syms
from harness import _MACHINES, TLS_BLOCK
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_XMM0

SYM = "?sub_1422170E0@@YAXXZ"
DVARS = {"splitscreen": 0x6200_0000_0010, "splitscreen_playerCount": 0x6200_0000_0020,
         "ui_level_sv": 0x6200_0000_0030, "ui_enabled": 0x6200_0000_0040, "lobby_beginPlay": 0x6200_0000_0050}
NODE = 0x1234


def regs(mu):
    return [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]


def record(mu, *values):
    _MACHINES[id(mu)].observed.append(values)


def s32(v):
    v &= 0xFFFFFFFF
    return v - (1 << 32) if v >> 31 else v


def fakes(c):
    def dvar(kind):
        def fn(mu):
            p = regs(mu)[0]
            name = next((n for n, v in DVARS.items() if v == p), hex(p))
            record(mu, kind, name)
            return c["dvars"].get(name, 0) & 0xFFFFFFFF
        return fn

    def progress(mu):
        record(mu, "R_Stream_GetProgress")
        mu.reg_write(UC_X86_REG_XMM0, struct.unpack("<I", struct.pack("<f", c["progress"]))[0])

    def try_enter(mu):
        record(mu, "try", s32(regs(mu)[0]))
        return c["try"]

    def get_model(mu):
        a = regs(mu)
        record(mu, "UI_Model_GetModelFromPath", a[0] & 0xFFFF, _MACHINES[id(mu)].read_cstr(a[1]), a[2] & 0xFF, a[3] & 0xFF)
        return c["model"]

    return {
        "Dvar_GetBool": dvar("Dvar_GetBool"), "Dvar_GetInt": dvar("Dvar_GetInt"),
        "Dvar_SetInt": lambda mu: record(mu, "Dvar_SetInt", next((n for n, v in DVARS.items() if v == regs(mu)[0]), hex(regs(mu)[0])), s32(regs(mu)[1]), s32(regs(mu)[2])),
        "R_Stream_GetProgress": progress,
        "Sys_TryEnterCriticalSection": try_enter,
        "Sys_EnterCriticalSection": lambda mu: record(mu, "enter", s32(regs(mu)[0])),
        "Sys_LeaveCriticalSection": lambda mu: record(mu, "leave", s32(regs(mu)[0])),
        "__dyn_tls_on_demand_init": lambda mu: record(mu, "tls init"),
        "Com_SetupInitialMode": lambda mu: record(mu, "Com_SetupInitialMode", s32(regs(mu)[0])),
        "UI_SetActiveMenu": lambda mu: record(mu, "UI_SetActiveMenu", s32(regs(mu)[0]), s32(regs(mu)[1])),
        "UI_Model_NotifySubscriptions": lambda mu: record(mu, "notify", regs(mu)[0] & 0xFFFF),
        "UI_Model_GetModelFromPath": get_model,
    }


def setup(c):
    def apply(w):
        for name, p in DVARS.items():
            present = c["present"].get(name, True)
            w.u64(syms.va(name), p if present else 0)
        w.u32(syms.va("primaryLocalClient"), c["lc"])
        ui = syms.va("clientUIActives")
        for i in (-1, 0, 1):
            w.u32(ui + 0x1078 * i, c["flags"][i])
            w.u32(ui + 0x1078 * i + 8, c["state"][i])
        gs = syms.va("clientGameStates")
        for i in (0, 1):
            w.u32(gs + 0x24 * i + 4, c["cgs"][i][0])
            w.u32(gs + 0x24 * i + 8, c["cgs"][i][1])
        w.u32(syms.va("com_sessionModeState"), c["mode"])
        w.write(syms.va("s_runningUILevel"), bytes([c["running"]]))
        w.u32(syms.va("s_uiScreen"), c["uiScreen"])
        w.write(syms.va("s_luaInFrontend"), bytes([c["frontend"]]))
        roots = syms.va("s_rootData")
        for i in (-1, 0, 1):
            w.write(roots + 0xB0 * i + 0xAD, bytes([c["shown"][i]]))
        w.write(syms.va("s_fullscreenRootData") + 0xAD, bytes([c["shown"]["full"]]))
        w.write(syms.va("s_messageDialoglInfoMode_2"), struct.pack("<H", c["dialog"]))
        w.write(syms.va("s_globalModel"), struct.pack("<H", 0x77))
        node = syms.va("s_modelNodePool") + 0x28 * NODE
        w.u32(node + 8, c["node_type"])
        w.u32(node + 0x10, c["node_value"])
        w.write(TLS_BLOCK + 0x10, bytes([c["tls_init"]]))
        w.u64(TLS_BLOCK + 0x20, c["held"])
    return apply


def inputs():
    r = random.Random(0x1422170E0)
    out = []
    for _ in range(600):
        controllers = [-1, 0, 0, 1, 1, 2]
        c = {
            "dvars": {"splitscreen_playerCount": r.choice([0, 1, 2, 3]), "ui_level_sv": r.choice([0, 1]),
                      "ui_enabled": r.choice([0, 1, 1]), "lobby_beginPlay": r.choice([0, 0, 1, 2, 3, -1])},
            "present": {"splitscreen": r.random() < 0.6, "splitscreen_playerCount": r.random() < 0.8},
            "lc": r.choice([0, 1]),
            "flags": {i: r.choice([0, 1, 1, 3, 2]) for i in (-1, 0, 1)},
            "state": {i: r.choice([0, 0, 1, 2, 3, 9, 11, 11]) for i in (-1, 0, 1)},
            "cgs": [(r.choice([0, 1, i, i, -1]), r.choice(controllers)) for i in (0, 1)],
            "mode": r.choice([0, 1, 1, 1 | 0x40, 1 | 0x200, 3, 3, 3 | 0x30, 2, 0xF, 0x11]),
            "progress": r.choice([0.0, 0.5, 1.0, 1.0, 2.0, float("nan")]),
            "running": r.choice([0, 1, 1]), "uiScreen": r.choice([0, 0, 1, 7]), "try": r.choice([0, 1, 1]),
            "frontend": r.choice([0, 0, 1]), "shown": {k: r.choice([0, 0, 1]) for k in (-1, 0, 1, "full")},
            "dialog": r.choice([0, 0x55]), "model": r.choice([0, NODE, NODE]),
            "node_type": r.choice([0, 3, 3, 5]), "node_value": r.choice([0, 1, 2, 9]),
            "tls_init": r.choice([1, 1, 1, 0]), "held": r.choice([0, 0x5C0BE000]),
        }
        out.append({"args": [], "setup": setup(c), "fakes": fakes(c), "case": c})
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs()}]
