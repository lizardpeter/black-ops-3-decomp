"""P0102: what a new player starts with (docs/defaults.md): the monitor's native size at its highest rate, 240 frames a second
or the refresh rate when higher, the best settings on a card with 6 GB or more and the original's below, no motion blur."""
import struct

import syms
import test_r_autodetect as faithful
from harness import _MACHINES
from unicorn.x86_const import (UC_X86_REG_R8, UC_X86_REG_RCX, UC_X86_REG_RDX)

MONITOR, QUERY, INFO = (syms.va(n) for n in ("sub_141DA9270", "sub_141DA94D0", "sub_141DABB90"))
NAMES = {"MonitorFromWindow": MONITOR, "QueryDisplayConfig": QUERY, "DisplayConfigGetDeviceInfo": INFO}


def fnv(name):
    value = 0x4B9ACE2F
    for byte in name.lower().encode() + b"\0":
        value = ((value ^ byte) * 0x1000193) & 0xFFFFFFFF
    return value


def windows(native, displays=("\\\\.\\DISPLAY1", "\\\\.\\DISPLAY2"), primary=1, has=True):
    """user32 of a PC whose displays are listed second first; `native`: the preferred size of the primary one, or None."""
    def proc(mu):
        return NAMES.get(_MACHINES[id(mu)].read_cstr(mu.reg_read(UC_X86_REG_RDX)).decode(), 0) if has else 0

    def monitor_info(mu):
        assert mu.reg_read(UC_X86_REG_RCX) == 0x1234
        mu.mem_write(mu.reg_read(UC_X86_REG_RDX) + 0x28, displays[primary].encode() + b"\0")
        return 1

    def query(mu):
        assert mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF == 2
        for i in range(2):
            mu.mem_write(mu.reg_read(UC_X86_REG_R8) + 72 * i,
                         struct.pack("<IIIII", 7, 0, 100 + i, 0, 0) + struct.pack("<III", 8, 0, 200 + i) + bytes(40))
        mu.mem_write(mu.reg_read(UC_X86_REG_RDX), struct.pack("<I", 2))
        return 0

    def info(mu):
        at = mu.reg_read(UC_X86_REG_RCX)
        kind, size, adapter, _, which = struct.unpack("<5I", mu.mem_read(at, 20))
        if kind == 1:
            assert (size, adapter) == (84, 7)
            mu.mem_write(at + 20, displays[which - 100].encode("utf-16-le") + b"\0\0")
            return 0
        assert (kind, size, adapter) == (3, 80, 8)
        if native is None:
            return 87
        mu.mem_write(at + 20, struct.pack("<II", *(native if which - 200 == primary else (640, 480))))
        return 0
    return {"kernel32.dll!GetModuleHandleA": lambda mu: 0x7000, "kernel32.dll!GetProcAddress": proc,
            "user32.dll!GetMonitorInfoA": monitor_info, MONITOR: lambda mu: 0x1234, QUERY: query, INFO: info}


def run(env, modes, megabytes=8192, classes=(1, 2), native=(2560, 1440), desktop=(1920, 1080), source=0, has=True):
    """{dvar: value} of what is set, by name (r_mode: the size), checking the source each is set with."""
    known = {0x70000 + i: name for i, name in enumerate(faithful.DVARS)}
    hashes = {}

    def find(mu):
        hashed = mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF
        hashes[0x90000 + len(hashes)] = hashed
        return 0x90000 + len(hashes) - 1

    def setup(w):
        faithful.modes_setup(modes, 1)(w)
        w.u32(syms.va("dx_desktopWidth"), desktop[0])
        w.u32(syms.va("dx_desktopHeight"), desktop[1])
    fakes = {**faithful.FAKES, **windows(native, has=has), "Dvar_FindVar": find, "Dvar_SetBool": faithful.observe("bool", "i"),
             "sub_141DAC2B0": faithful.observe("volumetric", "i")}
    calls = env.call(faithful.SYM, [megabytes, *classes, 0, source], "void", setup, fakes)[3]
    values = {}
    for kind, at, value, by in calls:
        if kind == "r_mode":
            values["r_mode"] = (at & 0xFFFFFFFF, value)
            assert by == source
        elif kind == "volumetric":
            values["volumetric"] = at & 0xFFFFFFFF
        else:
            name = known.get(at) or hashes[at]
            values[name] = struct.unpack("<f", struct.pack("<I", value))[0] if kind == "float" else value & (0xFF if kind == "bool" else ~0)
            assert by == (0 if name == "com_maxfps" else source), (name, by)
    return values


MODES = [(1920, 1080, (60, 1)), (1920, 1080, (143998, 1000)), (2560, 1440, (59951, 1000)), (2560, 1440, (165, 1)),
         (3840, 2160, (60, 1)), (5120, 2880, (60, 1))]


def test_defaults_display(env):
    got = run(env, MODES)
    assert (got["r_mode"], got["r_refreshRate"], got["r_monitor"], got["r_fullscreen"]) == ((2560, 1440), 165.0, 1, 1), got
    assert got["com_maxfps"] == 240
    # without Windows' word on it, or a mode of that size, the desktop's; without that either, the original's
    for options in ({"native": None}, {"has": False}, {"native": (1234, 567)}):
        got = run(env, MODES, **options)
        assert got["r_mode"] == (1920, 1080) and abs(got["r_refreshRate"] - 143.998) < 1e-4, got
        assert run(env, MODES, desktop=(1, 1), **options)["r_mode"] == (5120, 2880)
    # a monitor faster than 240 isn't held to it
    for rate, want in ((240, 240), (239, 240), (360, 360), (540, 540), (1000, 1000), (1080, 1000), (2000, 1000)):
        got = run(env, [(2560, 1440, (60, 1)), (2560, 1440, (rate, 1))])
        assert (got["com_maxfps"], got["r_refreshRate"]) == (want, rate), got


def test_defaults_modern_card(env):
    for classes in ((1, 2), (1, 0), (0, 0), (2, 3)):
        got = run(env, [(3840, 2160, (144, 1))], megabytes=6000, classes=classes, native=(3840, 2160), source=1)
        assert got["r_sceneResolutionMultiplier"] == 100 and got["volumetric"] == 2, got
        for name, value in (("r_picmip", 0), ("r_texFilterQuality", 2), ("r_spotShadowRes", 4096), ("r_aaTechnique", 5),
                            ("r_ssaoTechnique", 5), ("r_OIT", 1), ("r_deferredForceShadowNeverUpdate", 0), ("r_motionBlurMode", 0)):
            assert got[fnv(name)] == value, (name, got)


def test_defaults_small_card(env):
    """What the original gives, at the size chosen; only motion blur is touched beside it."""
    for megabytes in (1024, 3000, 4500):
        for classes in ((0, 0), (1, 0), (1, 1), (2, 2)):
            got = run(env, [(2560, 1440, (60, 1))], megabytes=megabytes, classes=classes)
            hooks = {va: fn for s, fn in faithful.FAKES.items() for va in env.at(s)}
            calls = env.machine.call(env.original("sub_141DA9620"), [megabytes, *classes, 0, 0], "void",
                                     faithful.modes_setup([(2560, 1440, (60, 1))], 1), hooks)[3]
            percent = next(c[2] for c in calls if c[1] == 0x70000 + faithful.DVARS.index("r_sceneResolutionMultiplier"))
            assert got["r_sceneResolutionMultiplier"] == percent, (megabytes, classes, got)
            assert [k for k in got if isinstance(k, int)] == [fnv("r_motionBlurMode")], got
