"""win32/win_voice.cpp: Mixer_InitWaveInLineInfo (Store 141EEA680), on a model set of Windows mixers.

The model is the call's one buffer argument (the function takes none, so it is only ever read through the winmm
fakes, and the harness compares it after the call): per mixer, whether it has a wave-in line, its id, volume and
mute, and which calls fail. Every winmm call is appended to a log in it, so both runs must make the same calls with
the same arguments in the same order. The table the function fills (s_waveInLineInfo, 1548F7460) is the exe's,
compared as the harness compares every global; a model with more than eight lines shows the write past it (B0100).
Ported from modern-warfare-3-decomp's test of the same function.
"""
import random
import struct

from unicorn import x86_const as X

from harness import HEAP

rng = random.Random(2015)

SYM = "?Mixer_InitWaveInLineInfo@@YAXXZ"
TABLE = 0x1548F7460
MODEL = HEAP                        # u32 mixer count, u32 wave-in device count
MIXERS = MODEL + 0x100              # 0x24 bytes a mixer
LOG = MODEL + 0x1000                # u32 count, then (u32 call, u32 a, u32 b, u32 c) entries
SIZE = 0x3000
# open_fail: a bitmask over this mixer's opens (bit i: the i-th mixerOpen fails; "opens" counts them);
# controls_fail and details_fail: bit 0 the volume control, bit 1 the mute control
FIELDS = ("has_line", "line", "volume", "mute", "caps_fail", "open_fail", "controls_fail", "details_fail", "opens")
VOLUME, MUTE = 0x50030001, 0x20010002
HANDLE = 0x4000
ARGS = (X.UC_X86_REG_RCX, X.UC_X86_REG_RDX, X.UC_X86_REG_R8, X.UC_X86_REG_R9)
CALLS = ("mixerGetNumDevs", "waveInGetNumDevs", "mixerGetDevCapsA", "mixerOpen", "mixerClose", "mixerGetLineInfoA",
         "mixerGetLineControlsA", "mixerGetControlDetailsA", "mixerSetControlDetails")


def u32(mu, va):
    return struct.unpack("<I", bytes(mu.mem_read(va, 4)))[0]


def u64(mu, va):
    return struct.unpack("<Q", bytes(mu.mem_read(va, 8)))[0]


def arg(mu, i):
    return mu.reg_read(ARGS[i])


def field(mixer, name):
    return MIXERS + 0x24 * mixer + 4 * FIELDS.index(name)


def log(mu, name, *values):
    n = u32(mu, LOG)
    mu.mem_write(LOG + 4 + 16 * n, struct.pack("<4I", CALLS.index(name), *((list(values) + [0, 0, 0])[:3])))
    mu.mem_write(LOG, struct.pack("<I", n + 1))


def mixerGetNumDevs(mu):
    log(mu, "mixerGetNumDevs")
    return u32(mu, MODEL)


def waveInGetNumDevs(mu):
    log(mu, "waveInGetNumDevs")
    return u32(mu, MODEL + 4)


def mixerGetDevCapsA(mu):
    mixer = arg(mu, 0) & 0xFFFFFFFF
    log(mu, "mixerGetDevCapsA", mixer, arg(mu, 2))
    return 1 if mixer >= u32(mu, MODEL) or u32(mu, field(mixer, "caps_fail")) else 0


def mixerOpen(mu):
    mixer = arg(mu, 1) & 0xFFFFFFFF
    log(mu, "mixerOpen", mixer, arg(mu, 2), arg(mu, 3))
    if mixer >= u32(mu, MODEL):
        return 2  # MMSYSERR_BADDEVICEID
    opens = u32(mu, field(mixer, "opens"))
    mu.mem_write(field(mixer, "opens"), struct.pack("<I", opens + 1))
    if u32(mu, field(mixer, "open_fail")) >> min(opens, 31) & 1:
        return 2
    mu.mem_write(arg(mu, 0), struct.pack("<Q", HANDLE + mixer))
    return 0


def mixerClose(mu):
    log(mu, "mixerClose", arg(mu, 0) - HANDLE)
    return 0


def mixerGetLineInfoA(mu):
    mixer, line, flags = arg(mu, 0) - HANDLE, arg(mu, 1), arg(mu, 2) & 0xFFFFFFFF
    # MIXERLINEA (packed, 0xAC bytes): cbStruct +0, dwLineID +12, dwComponentType +28
    log(mu, "mixerGetLineInfoA", mixer, flags, u32(mu, line + (28 if flags == 3 else 12)))
    assert u32(mu, line) == 0xAC, "MIXERLINEA.cbStruct"
    if not u32(mu, field(mixer, "has_line")):
        return 1025  # MIXERR_INVALLINE
    if flags == 3:  # MIXER_GETLINEINFOF_COMPONENTTYPE: the wave-in destination
        if u32(mu, line + 28) != 7:
            return 1025
        mu.mem_write(line + 12, struct.pack("<I", u32(mu, field(mixer, "line"))))
        return 0
    return 0 if u32(mu, line + 12) == u32(mu, field(mixer, "line")) else 1025


def mixerGetLineControlsA(mu):
    mixer, mxlc = arg(mu, 0) - HANDLE, arg(mu, 1)
    # MIXERLINECONTROLSA (packed, 0x1C bytes): dwLineID +4, dwControlType +8, cControls +12, cbmxctrl +16, pamxctrl +20
    control = u32(mu, mxlc + 8)
    log(mu, "mixerGetLineControlsA", mixer, u32(mu, mxlc + 4), control)
    assert (u32(mu, mxlc), u32(mu, mxlc + 12), u32(mu, mxlc + 16)) == (0x1C, 1, 0x94), "MIXERLINECONTROLSA"
    if control not in (VOLUME, MUTE) or u32(mu, field(mixer, "controls_fail")) & (1 if control == VOLUME else 2):
        return 1026  # MIXERR_INVALCONTROL
    mu.mem_write(u64(mu, mxlc + 20) + 4, struct.pack("<I", (mixer << 8) | (1 if control == VOLUME else 2)))
    return 0


def control_field(cid):
    return field(cid >> 8, "volume" if cid & 0xFF == 1 else "mute")


def mixerGetControlDetailsA(mu):
    mixer, mxcd = arg(mu, 0) - HANDLE, arg(mu, 1)
    # MIXERCONTROLDETAILS (packed, 0x20 bytes): dwControlID +4, cChannels +8, cbDetails +20, paDetails +24
    cid = u32(mu, mxcd + 4)
    log(mu, "mixerGetControlDetailsA", mixer, cid, u32(mu, mxcd + 8) | u32(mu, mxcd + 20) << 8 | u32(mu, mxcd) << 16)
    if u32(mu, field(mixer, "details_fail")) & (1 if cid & 0xFF == 1 else 2):
        return 1026
    mu.mem_write(u64(mu, mxcd + 24), struct.pack("<I", u32(mu, control_field(cid))))
    return 0


def mixerSetControlDetails(mu):
    mxcd = arg(mu, 1)
    cid = u32(mu, mxcd + 4)
    value = u32(mu, u64(mu, mxcd + 24))
    log(mu, "mixerSetControlDetails", arg(mu, 0) - HANDLE, cid, value)
    mu.mem_write(control_field(cid), struct.pack("<I", value))
    return 0


WINMM = [mixerGetNumDevs, waveInGetNumDevs, mixerGetDevCapsA, mixerOpen, mixerClose, mixerGetLineInfoA,
         mixerGetLineControlsA, mixerGetControlDetailsA, mixerSetControlDetails]
FAKES = {f"winmm.dll!{f.__name__}": f for f in WINMM}


def mixers(n, wavein=1, line_chance=0.8, fail_chance=0.1):
    out = []
    for _ in range(n):
        out.append({"has_line": int(rng.random() < line_chance), "line": rng.randrange(0x10000, 0x20000),
                    "volume": rng.choice([0, 0x1234, 0x8000, 0xFFFF]), "mute": rng.randrange(2),
                    "caps_fail": int(rng.random() < fail_chance),
                    "open_fail": sum(1 << i for i in range(3) if rng.random() < fail_chance),
                    "controls_fail": sum(1 << i for i in range(2) if rng.random() < fail_chance),
                    "details_fail": sum(1 << i for i in range(2) if rng.random() < fail_chance), "opens": 0})
    return n, wavein, out


def model_bytes(model):
    n, wavein, entries = model
    buf = bytearray(SIZE)
    buf[0:8] = struct.pack("<II", n, wavein)
    for i, e in enumerate(entries):
        o = 0x100 + 0x24 * i
        buf[o:o + 0x24] = struct.pack("<9I", *(e[k] for k in FIELDS))
    return bytes(buf)


def stale_lines(w):
    # lines a previous start left: the function must clear them
    w.write(TABLE, struct.pack("<5I", 1, 7, 0x777, 0x1111, 1) * 3)


def case(model, stale=True):
    return {"args": [model_bytes(model)], "setup": stale_lines if stale else None}


def inputs():
    out = [case((0, 1, [])),                                  # no mixer
           case(mixers(3, wavein=0)),                         # no recording device
           case(mixers(4, line_chance=1, fail_chance=0), stale=False),
           case(mixers(10, line_chance=1, fail_chance=0))]    # B0100: ten lines
    for _ in range(40):
        out.append(case(mixers(rng.randrange(1, 9))))
    for _ in range(20):  # mostly failures: each of the three opens, both controls, both reads
        out.append(case(mixers(rng.randrange(1, 6), fail_chance=0.4)))
    return out


CASES = [
    {"symbol": SYM, "ret": "void", "fakes": FAKES, "inputs": inputs()},
]
