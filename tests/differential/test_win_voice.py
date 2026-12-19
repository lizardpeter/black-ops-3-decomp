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


# ---- sub_141EE98E0: GameChat2's data frames ---------------------------------------------------------------------
# The model is the call's second argument (the function takes only localClientNum, so RDX is never read): the frames
# StartProcessingDataFrames hands out, their endpoint lists and packets, and a pool operator new allocates from (its
# next address is kept in the model, so both runs allocate the same addresses). The queues are the exe's globals,
# set up per case; the packets they get are in the pool. The exe's own _Growmap functions, critical section, memcpy_s
# copy and thread-safe static code run as they are; GameChat2, operator new, Dvar_GetBool, _errno and the reliable
# sender (sub_141EE9650) are faked and every call to them is logged in the model.
from harness import STACK, STACK_SIZE, TLS_BLOCK  # noqa: E402

FRAMES_SYM = "?sub_141EE98E0@@YAXH@Z"
INITIALIZED, TALK_ACTIVE, OPEN_MIC, MIC_MUTE = 0x1548A63CF, 0x14F2C6FB0, 0x148D06108, 0x148D06100
OPEN_MIC_DVAR, MIC_MUTE_DVAR = 0x2468ACE0, 0x13579BD0  # what the two dvar pointers hold: Dvar_GetBool tells them apart
ENDPOINTS, SEND_QUEUE, GUARD = 0x14B605290, 0x14A860848, 0x15A3BE890
OPERATOR_NEW, SEND_RELIABLE, DVAR_GET_BOOL = 0x142CFE538, 0x141EE9650, "?Dvar_GetBool@@YA_NPEBUdvar_t@@@Z"
GC = "gamechat2.dll!ChatManager"
ERRNO = "api-ms-win-crt-runtime-l1-1-0.dll!_errno"

FM = HEAP                            # the frame model: the second argument's buffer (the only one)
F_NEXT, F_LOG, F_ARRAY, F_FRAMES, F_TARGETS, F_PACKETS, F_MAPS, F_POOL = (
    0x0, 0x10, 0x800, 0xA00, 0xE00, 0x1800, 0x6000, 0x8000)
F_SIZE = 0x30000
FRAME_CALLS = ("start", "finish", "new", "dvar", "reliable", "errno")


def flog(mu, name, *values):
    n = u32(mu, FM + F_LOG)
    mu.mem_write(FM + F_LOG + 4 + 16 * n, struct.pack("<4I", FRAME_CALLS.index(name),
                                                     *((list(values) + [0, 0, 0])[:3])))
    mu.mem_write(FM + F_LOG, struct.pack("<I", n + 1))


def frames_fakes(dvar_value, mute=0):
    def start(mu):
        count = u32(mu, FM + F_ARRAY - 8)
        flog(mu, "start", count)
        mu.mem_write(arg(mu, 0), struct.pack("<I", count))
        mu.mem_write(arg(mu, 1), struct.pack("<Q", FM + F_ARRAY))
        return 0

    def finish(mu):
        flog(mu, "finish", arg(mu, 0) - FM)
        return 0

    def new(mu):
        size = arg(mu, 0)
        at = u64(mu, FM + F_NEXT)
        mu.mem_write(FM + F_NEXT, struct.pack("<Q", (at + size + 15) & ~15))
        flog(mu, "new", size, at - FM)
        return at

    def dvar(mu):
        flog(mu, "dvar", arg(mu, 0))
        return mute if arg(mu, 0) == MIC_MUTE_DVAR else dvar_value

    def reliable(mu):
        flog(mu, "reliable", arg(mu, 0))
        return 0

    def errno(mu):
        flog(mu, "errno")
        return FM + F_LOG - 8

    return {GC + "StartProcessingDataFrames": start, GC + "FinishProcessingDataFrames": finish,
            OPERATOR_NEW: new, DVAR_GET_BOOL: dvar, SEND_RELIABLE: reliable, ERRNO: errno}


def frame_model(frames):
    """frames: (transport, [endpoints], size, has_buffer)"""
    buf = bytearray(F_SIZE)
    buf[F_NEXT:F_NEXT + 8] = struct.pack("<Q", FM + F_POOL)
    buf[F_ARRAY - 8:F_ARRAY - 4] = struct.pack("<I", len(frames))
    targets, packets = F_TARGETS, F_PACKETS
    for i, (transport, endpoints, size, has_buffer) in enumerate(frames):
        frame = F_FRAMES + 0x20 * i
        buf[F_ARRAY + 8 * i:F_ARRAY + 8 * i + 8] = struct.pack("<Q", FM + frame)
        for j, e in enumerate(endpoints):
            buf[targets + 8 * j:targets + 8 * j + 8] = struct.pack("<Q", e | rng.choice([0, 0xABCD << 32]))
        data = bytes(rng.randrange(256) for _ in range(min(size, 0x200)))
        buf[packets:packets + len(data)] = data
        buf[frame:frame + 0x20] = struct.pack("<I4xQIIQ", len(endpoints), FM + targets, transport, size,
                                              FM + packets if has_buffer else 0)
        targets += 8 * max(len(endpoints), 1)
        packets += (len(data) + 15) & ~15
    return bytes(buf)


def deque_presets(presets):
    """Per queue (-1: the send queue, else an endpoint), empty and never used (all zero) or a map of `preset` blocks,
    some already allocated (a block stays allocated when its element is popped), with a size and an offset.
    Returns [(queue va, map offset in the model, map size, off, size, {block: element offset})]."""
    out, maps = [], 0
    for i, preset in presets.items():
        if not preset:
            continue
        va = SEND_QUEUE if i < 0 else ENDPOINTS + 0x38 * i + 0x10
        blocks = {b: F_POOL + 0x20000 + 0x110 * (maps // 8 + b) for b in range(preset) if rng.random() < 0.5}
        out.append((va, F_MAPS + maps, preset, rng.randrange(0, 4 * preset), rng.randrange(0, preset - 1), blocks))
        maps += 8 * preset
    return out


def frames_case(frames, initialized=1, talk=0, dvar_value=0, guard=(5, 5), presets=None, client=0, mute=0):
    model = bytearray(frame_model(frames))
    queues = deque_presets(presets or {})
    for va, map_at, map_size, off, size, blocks in queues:
        for b, element in blocks.items():
            model[map_at + 8 * b:map_at + 8 * b + 8] = struct.pack("<Q", FM + element)

    def setup(w):
        top = STACK + STACK_SIZE - 0x100
        w.m.mu.mem_write(top - 0x20000, b"\xCC" * 0x20000)  # leftover stack bytes are the same in both runs
        w.write(INITIALIZED, bytes([initialized]))
        w.write(TALK_ACTIVE, bytes([talk]))
        w.u64(OPEN_MIC, OPEN_MIC_DVAR)
        w.u64(MIC_MUTE, MIC_MUTE_DVAR)
        w.write(TLS_BLOCK + 0x10, b"\1")  # the thread's dynamic TLS is initialized, as it is in any game thread
        w.u32(GUARD, guard[0])
        w.u32(TLS_BLOCK + 0x14, guard[1])
        for va, map_at, map_size, off, size, blocks in queues:
            w.u64(va + 8, FM + map_at)
            w.u64(va + 0x10, map_size)
            w.u64(va + 0x18, off)
            w.u64(va + 0x20, size)

    return {"args": [client, bytes(model)], "setup": setup, "fakes": frames_fakes(dvar_value, mute)}


def random_frames(n, audio_chance=0.5):
    out = []
    for _ in range(n):
        audio = rng.random() < audio_chance
        size = rng.choice([1, 2, 7, 0x40, 0xFC, 0xFD, 0xFE, 0xFF, 0x100, 0x180]) if rng.random() < 0.3 else \
            rng.randrange(1, 0xF0)
        endpoints = [rng.randrange(18) for _ in range(rng.choice([0, 1, 1, 2, 3]))]
        out.append((1 if audio else 0, endpoints, size, rng.random() > 0.05))
    return out


def frames_inputs():
    out = [frames_case([], initialized=0),                                   # voice not started: nothing at all
           frames_case([]),                                                  # no frames
           frames_case([(0, [3], 10, True)]),                                # one reliable packet, a new queue
           frames_case([(1, [], 10, True)]),                                 # audio, not talking: dropped
           frames_case([(1, [], 10, True)], talk=1),                         # audio while +talk is held
           frames_case([(1, [], 10, True)], dvar_value=1),                   # audio with winvoice_open_mic
           frames_case([(0, [1, 2], 0x100, True), (1, [], 0xFE, True)], talk=1),  # both too big: skipped
           frames_case([(0, [4], 12, False), (1, [], 12, False)], talk=1),   # no packet buffer: memcpy_s's errors
           frames_case([(0, [0], 0, True), (1, [], 0, True)], talk=1),       # empty packets
           frames_case([(0, [5], 9, True)], guard=(0, -0x80000000)),         # first use of the chat_manager static
           ]
    for _ in range(30):
        presets = {i: rng.choice([0, 0, 2, 4, 8]) for i in rng.sample(range(-1, 18), 4)}
        out.append(frames_case(random_frames(rng.randrange(1, 12)), talk=rng.randrange(2),
                               dvar_value=rng.randrange(2), presets=presets, client=rng.randrange(2)))
    for _ in range(10):  # many packets for one queue: the map grows more than once
        frames = [(rng.randrange(2), [7] * rng.randrange(1, 4), rng.randrange(1, 0x80), True) for _ in range(20)]
        out.append(frames_case(frames, talk=1, presets={7: rng.choice([0, 2]), -1: rng.choice([0, 2])}))
    return out


CASES.append({"symbol": FRAMES_SYM, "ret": "void", "inputs": frames_inputs()})
