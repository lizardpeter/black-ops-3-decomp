"""Hand-written cases for ui/ui_main.cpp: UI_DrawBuildNumber.

Everything it reads is set per input, and every call it makes is faked identically for both copies:

- dvar_7C93E5BA and live_timewarp hold sentinels that the faked Dvar_GetBool / Dvar_GetFloat answer for (hidden or
  not; a time warp of 0 or not);
- clientGameStates' entry for the local client (matching it or not, so the controller is its own or -1), the HUD
  scale (flt_1440E5A14, including 0, negative and NaN), the context's scrPlaceView scales, dword_15492622C;
- Live_SystemInfo writes a chosen version string (empty, short, 127 characters) and succeeds or fails;
  _time64 returns a chosen time; LiveStorage_GetLocalizedTimeString returns a fixed string; Com_sprintf formats
  in Python; UI_GetFontHandle returns a font with a chosen pixel height; R_TextWidth returns a chosen width;
- the draw (sub_142363ED0) is faked and observed with all eleven arguments, so position, alignment, scale, color and
  text are compared. Live_SystemInfo's controller and kind, the font scale and the time string's seconds are
  observed too (Com_sprintf's destination is a stack address, different in each copy; what it wrote reaches the
  draw).

Mutation check: see the commit adding this file.
"""
import random
import struct

from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RSP, UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_XMM0

import syms
from harness import program_write

SYM = "?UI_DrawBuildNumber@@YAXHH@Z"
GET_BOOL = "?Dvar_GetBool@@YA_NPEBUdvar_t@@@Z"
GET_FLOAT = "?Dvar_GetFloat@@YAMPEBUdvar_t@@@Z"
SYSINFO = "Live_SystemInfo"
TIMESTR = "LiveStorage_GetLocalizedTimeString"
SPRINTF = "Com_sprintf"
FONT = "UI_GetFontHandle"
WIDTH = "R_TextWidth"
DRAW = "sub_142363ED0"
TIME = "api-ms-win-crt-time-l1-1-0.dll!_time64"

HIDE, WARP = 0x1111_0000, 0x2222_0000
FONT_AT, TIMESTR_AT = 0x0058_0000, 0x0058_1000  # inside the harness's scratch region

VERSIONS = [b"33.1.9.1", b"", b"1.0.0.0 BEYQBBUILD132 CL(20660835)", b"v" * 127, b"\x7f\x01weird"]


def cstr_at(mu, va, limit=512):
    return bytes(mu.mem_read(va, limit)).split(b"\0", 1)[0]


def ret(value):
    return lambda mu: value


def fake_bool(hidden):
    return lambda mu: {HIDE: int(hidden)}.get(mu.reg_read(UC_X86_REG_RCX), 0x5A)


def fake_float(warp):
    def fn(mu):
        v = warp if mu.reg_read(UC_X86_REG_RCX) == WARP else 7.0
        mu.reg_write(UC_X86_REG_XMM0, struct.unpack("<I", struct.pack("<f", v))[0])
    return fn


def fake_sysinfo(text, ok):
    def fn(mu):
        buf, size = mu.reg_read(UC_X86_REG_R8), mu.reg_read(UC_X86_REG_R9) & 0xFFFFFFFF
        program_write(mu, buf, (text[:size - 1] if ok else b"") + b"\0")
        return int(ok)
    return fn


def fake_sprintf(mu):
    dest = mu.reg_read(UC_X86_REG_RCX)
    rsp = mu.reg_read(UC_X86_REG_RSP)
    fmt = cstr_at(mu, mu.reg_read(UC_X86_REG_R8))
    a = cstr_at(mu, mu.reg_read(UC_X86_REG_R9))
    b = cstr_at(mu, struct.unpack("<Q", bytes(mu.mem_read(rsp + 0x28, 8)))[0])
    out = (fmt.replace(b"%s", b"{}", 2).decode("latin-1").format(a.decode("latin-1"), b.decode("latin-1"))
           .encode("latin-1"))[:255]
    program_write(mu, dest, out + b"\0")
    return len(out)


def fake_time(now):
    def fn(mu):
        p = mu.reg_read(UC_X86_REG_RCX)
        if p:
            program_write(mu, p, struct.pack("<q", now))
        return now & 0xFFFFFFFFFFFFFFFF
    return fn


def setup(lc, ctx, owner, controller, hud, sx, sy, offset, height):
    def apply(w):
        w.u64(syms.va("dvar_7C93E5BA"), HIDE)
        w.u64(syms.va("live_timewarp"), WARP)
        w.write(syms.va("clientGameStates") + lc * 0x24 + 4, struct.pack("<ii", owner, controller))
        w.write(syms.va("flt_1440E5A14"), struct.pack("<f", hud))
        w.write(syms.va("scrPlaceView") + ctx * 0x7C, struct.pack("<ff", sx, sy))
        w.u32(syms.va("dword_15492622C"), offset)
        w.write(FONT_AT, struct.pack("<Qi", 0, height))
        w.write(TIMESTR_AT, b"Sat Dec 12 2026\0")
    return apply


def one(r, hidden=None, ok=None, warp=None):
    lc, ctx = r.choice([0, 1]), r.choice([0, 1, 2, 3])
    owner = lc if r.random() < 0.7 else r.choice([-1, 1 - lc])
    controller = r.choice([0, 1, 3])
    hud = r.choice([1.0, 1.0, 0.5, 2.0, 0.0, -1.0, float("nan")])
    sx, sy = r.choice([(1.0, 1.0), (1.5, 1.5), (0.75, 1.25), (0.0, 1.0), (-1.0, 1.0), (2.0, 0.0)])
    height = r.choice([16, 48, 7, 64, 1])
    width = r.choice([0, 37, 120, 1000, -5, 2**31 - 1])
    text = r.choice(VERSIONS)
    hidden = r.random() < 0.15 if hidden is None else hidden
    ok = r.random() < 0.85 if ok is None else ok
    warp = r.choice([0.0, 0.0, 0.0, 1.5, -2.0, 0.25]) if warp is None else warp
    now = 1_800_000_000 + r.randint(0, 100000)
    return {
        "args": [lc, ctx],
        "setup": setup(lc, ctx, owner, controller, hud, sx, sy, r.choice([0, 3600, -7200]), height),
        "fakes": {GET_BOOL: fake_bool(hidden), GET_FLOAT: fake_float(warp), SYSINFO: fake_sysinfo(text, ok),
                  TIME: fake_time(now), TIMESTR: ret(TIMESTR_AT), SPRINTF: fake_sprintf, FONT: ret(FONT_AT),
                  WIDTH: ret(width), DRAW: ret(None)},
        "hidden": hidden, "ok": ok, "warp": warp,
    }


def inputs():
    r = random.Random(11)
    out = [one(r, hidden=False, ok=True, warp=0.0) for _ in range(90)]
    out += [one(r, hidden=False, ok=True, warp=w) for w in (1.5, -2.0, 0.25) for _ in range(12)]
    out += [one(r) for _ in range(60)]
    out += [one(r, hidden=True), one(r, hidden=True, ok=True), one(r, ok=False, hidden=False)]
    return out


OBSERVE = {SYSINFO: "ii", FONT: "f", TIMESTR: "iii", DRAW: "qsiqffiifqi"}

CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs(), "observe": OBSERVE}]
