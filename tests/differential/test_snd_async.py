"""Sound and client command buffers, in FIFO order across the extra flush."""
import struct

from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_R8

POOL = 0x14348C9E0
FREE = POOL + 0x100418
FIRST = POOL + 0x18
SECOND = FIRST + 0x8020
THIRD = SECOND + 0x8020
CLIENT = 0x14358CE00
SOUND = 0x14358CE38
PROCESS = 0x14347D9E4


def command(command_id, payload=b""):
    return struct.pack("<4H", 42, 0x1539, command_id, len(payload)) + payload


def buffer(w, address, payload, link=0):
    w.write(address, struct.pack("<II8xQQ", 12, len(payload), link, POOL) + payload)


def dispatch(mu):
    # Store discards the size parameter entirely. Check the id and payload address.
    _MACHINES[id(mu)].observed.append(("sound", mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_R8)))


def process(payload, enabled, depth):
    def setup(w):
        w.write(POOL, struct.pack("<QIIQ", 5 if depth else 0, depth, 0, POOL))
        w.write(PROCESS, bytes([enabled]))
        w.u64(FREE, SECOND)
        buffer(w, FIRST, payload)
    return {"args": [FIRST], "setup": setup}


def clock(mu):
    calls = _MACHINES[id(mu)].observed
    ticks = 900000 if not calls else 901234
    calls.append(("clock", ticks))
    mu.mem_write(mu.reg_read(UC_X86_REG_RCX), struct.pack("<Q", ticks))
    return 1


def drain(queue, submitted, active, enabled, initialized):
    def setup(w):
        w.u64(POOL + 16, POOL)
        w.u32(0x1433BFD84, int(initialized))
        w.write(0x14930F080, struct.pack("<d", 0.00078))
        w.write(PROCESS, bytes([enabled]))
        w.u64(queue + 16, queue)
        w.u64(queue + 24, THIRD if active is not None else 0)
        w.u64(queue + 32, (0, FIRST, SECOND)[submitted])
        w.u64(queue + 40, POOL)
        buffer(w, FIRST, command(7, b"123"))
        buffer(w, SECOND, command(8) + command(9, b"12345678"), FIRST)
        buffer(w, THIRD, command(10) if active else b"")
    return {"args": [], "setup": setup}


LOCK = {"KERNEL32.dll!GetCurrentThreadId": lambda mu: 5}
SOUND_FAKES = {**LOCK, "SND_CommandSND": dispatch}
CASES = [
    {"symbol": "?sub_142348C10@@YAXPEAUSndCommandBuffer@@@Z", "ret": "void", "fakes": SOUND_FAKES,
     "inputs": [process(data, enabled, depth) for depth in (0, 2) for enabled in (False, True)
                for data in (b"", command(1), command(3, b"hello"), command(7, b"abc") + command(0xFFFF))]},
    {"symbol": "?SND_ProcessCLQueue@@YAXXZ", "ret": "void", "observe": {"sub_142348CB0": "q"},
     "fakes": {**LOCK, "sub_142348CB0": lambda mu: None},
     "inputs": [drain(CLIENT, n, active, False, False) for n in range(3) for active in (None, False, True)]},
    {"symbol": "?SND_ProcessSNDQueue@@YAXXZ", "ret": "void", "observe": {"SNDL_Update": ""},
     "fakes": {**SOUND_FAKES, "KERNEL32.dll!QueryPerformanceCounter": clock, "SNDL_Update": lambda mu: None},
     "inputs": [drain(SOUND, n, active, enabled, initialized) for n in range(3) for active in (None, False, True)
                for enabled in (False, True) for initialized in (False, True)]},
]

PLAYBACK = 0x1434761D8
HEAD = 0x14347D9D8
G_SND = 0x1433BFD80


def allocate(available, failures, counter, invalid):
    def setup(w):
        w.write(G_SND, struct.pack("<II", 7 if invalid else 0x23459876, 1))
        w.u32(G_SND + 0x40, counter)
        w.u32(0x15A122D00, failures)
        w.u64(HEAD, PLAYBACK if available else 0)
        w.u32(HEAD + 8, 37)
        w.write(PLAYBACK, b"\xBB" * 32 + struct.pack("<Q", PLAYBACK + 40))

    return {"args": [0x12345678, 0x445566778899], "setup": setup}


CASES.append({"symbol": "?SND_AllocatePlayback@@YAPEAUSndPlayback@@I_K@Z", "ret": "int64",
              "observe": {"Com_Error_": "siisi"}, "fakes": {"Com_Error_": lambda mu: None},
              "inputs": [allocate(available, failures, counter, invalid) for available in (False, True)
                         for failures in (0, 2, 3, 4) for counter in (0, 42, 0xFFFFFFFF) for invalid in (False, True)]})


def client_commands(payload, initialized=True, invalid=False, active=True, running=True, client=0):
    def setup(w):
        w.write(G_SND, struct.pack("<II", 0x1234 if invalid else 0x23459876, int(initialized)))
        w.write(PLAYBACK, b"\xCC" * 40)
        w.u64(HEAD, PLAYBACK + 40)
        w.u32(HEAD + 8, 2)
        w.u32(G_SND + 0xBF7F0, 1)
        w.u32(0x14310C648, client)
        w.u32(0x1440E38F0 + 0x1078 * client, 1 if active else 0x20)
        w.u64(0x148DEF608, 0x123456)
        w.u64(POOL + 16, POOL)
        w.u64(FREE, THIRD)
        buffer(w, FIRST, payload)
    return {"args": [FIRST], "setup": setup, "fakes": {"Dvar_GetBool": lambda mu: int(running)}}


CLIENT_CALLS = {"SND_SetEntState": "q", "CG_SubtitlePrint": "iq", "Dvar_GetBool": "q", "va": "sii",
                "CL_AddReliableCommand": "iq", "sub_1410F1E30": "is", "CG_PlayFacialAnimation": "qi",
                "Com_Error_": "siisi"}
LENGTH = command(0x36, struct.pack("<II", 5678, 19))
COMMANDS = [
    command(0x34, struct.pack("<Q", 0x112233445566)),
    command(0x35, struct.pack("<I4xQ", 15, 0x132425867)),
    LENGTH,
    command(0x37, struct.pack("<Qfii4x", PLAYBACK, 0.25, 12, 34)),
    command(0x38, struct.pack("<Q", PLAYBACK)),
    command(0x39, struct.pack("<i64s", 21, b"room")),
    command(0x39, struct.pack("<i64s", 0xFFF, b"ignored")),
    command(0x3A), command(0x3B), command(0x3C),
    command(0x3D, struct.pack("<I4xQ", 125, 0x112233445566)),
]
CASES.append({"symbol": "?sub_142348CB0@@YAXPEAUSndCommandBuffer@@@Z", "ret": "void", "observe": CLIENT_CALLS,
              "fakes": {**LOCK, **{name: lambda mu: None for name in CLIENT_CALLS}, "va": lambda mu: 0x6789},
              "inputs": [client_commands(c) for c in [b"", *COMMANDS, command(0xFFFF), command(3, b"x") + b"".join(COMMANDS)]]
              + [client_commands(LENGTH, running=running, active=active, client=client)
                 for client in range(2) for running in (False, True) for active in (False, True)]
              + [client_commands(b"".join(COMMANDS), initialized=init, invalid=True) for init in (True, False)]})
