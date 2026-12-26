"""Sound voice progress, recursive playback stops, alias fades and listener jumps."""
import struct

from harness import SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9

G_SND = 0x1433BFD80
VOICES = G_SND + 0x380
HASHES = G_SND + 0x10280


def voice(w, index, alias=SCRATCH, played=10, rate=48000, playback=77, secondary=-1):
    address = VOICES + index * 0x2A8
    w.u32(HASHES + 4 * index, 0x456)
    w.u32(address + 0x68, rate)
    w.u32(address + 0xA8, playback)
    w.u32(address + 0xB0, secondary)
    w.u64(address + 0xF8, alias)
    w.write(address + 0x194, struct.pack("<3f", 0.65, 1, 0.25))
    w.u64(address + 0x270, played)


def stop(index, sustain, fade, played):
    def setup(w):
        voice(w, index, played=played)
        w.u32(SCRATCH + 0x48, sustain)
        w.write(SCRATCH + 0xC8, struct.pack("<h", fade))
    return {"args": [index], "setup": setup}


def listener(count, played, flag):
    def setup(w):
        w.u32(G_SND + 0x54, count)
        for index, flags, sustain, extra in ((0, 0, 1, 0), (2, 2, 1, 0), (6, 3, 0, 0), (92, 2, 0, 0), (95, 2, 0, 1)):
            alias = SCRATCH + index * 0x100
            voice(w, index, alias=alias, played=played)
            w.u32(VOICES + 0x2A8 * index + 0x88, flag)
            w.u32(alias + 0x48, sustain)
            w.u32(alias + 0x68, flags)
            w.u32(alias + 0x6C, extra << 30)
    return {"args": [], "setup": setup}


def chain(w):
    voice(w, 95, playback=77, secondary=21)
    voice(w, 13, playback=21, secondary=42)
    voice(w, 0, playback=42)
    voice(w, 8, playback=42)


def elapsed(index, rate, played):
    return {"args": [77], "setup": lambda w: voice(w, index, rate=rate, played=played)}


STOP = {"fakes": {"SND_StopImmediate": lambda mu: None}, "observe": {"SND_StopImmediate": "i"}}
CASES = [
    {"symbol": "?SND_Stop@@YAXH@Z", "ret": "void", **STOP,
     "inputs": [stop(i, sustain, fade, played) for i in (0, 95) for sustain in (0, 1)
                for fade in (-1, 0, 1, 200, 500, 32767) for played in (0, 1)]},
    {"symbol": "?SND_Fade@@YAXH@Z", "ret": "void", **STOP,
     "inputs": [stop(i, 1, 100, played) for i in (0, 33, 95) for played in (0, 1, 1 << 34)]},
    {"symbol": "?SND_ListenerDiscontinuity@@YAXXZ", "ret": "void", **STOP,
     "inputs": [listener(count, played, flag) for count in (0, 1, 2) for played in (0, 500) for flag in (0, 1)]},
    {"symbol": "?SNDL_StopPlayback@@YAXH@Z", "ret": "void", **STOP,
     "inputs": [{"args": [playback], "setup": chain} for playback in (-1, 11, 21, 42, 77)]},
    {"symbol": "?SNDL_GetPlaybackTime@@YAHH@Z", "ret": "int",
     "inputs": [elapsed(i, rate, played) for i in (0, 19, 95) for rate in (0, 8000, 44100, 48000)
                for played in (0, 25, 48000, (1 << 32) + 33)] + [[-1], [11]]},
]

DUCKS = G_SND + 0xB3A00
CATEGORIES = G_SND + 0xB5A00
PLAYBACK = G_SND + 0xB6458


def duck(w, index, category, linked):
    address = DUCKS + 64 * index
    w.write(address, b"\xBB" * 64)
    w.u64(address + 8, VOICES if linked else 0)
    w.u64(VOICES + 0x288, SCRATCH)
    w.u64(VOICES + 0x290, address if linked == 1 else DUCKS + 64)
    w.write(CATEGORIES, b"\xFF" * 56)
    if category is not None:
        w.u32(CATEGORIES + 4 * category, index)
        w.u32(CATEGORIES + 52, index)  # only the first match is removed


def immediate(index, active, driver, playback, paused=False, effect=0.0, length=0.0):
    address = VOICES + index * 0x2A8

    def setup(w):
        w.write(address, b"\xAA" * 0x2A8)
        w.write(G_SND + 0x10400 + 12 * index, b"\xCC" * 12)
        w.u32(HASHES + 4 * index, int(active))
        w.u32(G_SND + 0x14, 6789)
        w.u64(0x14D7FA500 + index * 8, 0x14D522400 + 0x1F0 * 143 if driver else 0)
        w.u64(address + 0xA0, PLAYBACK if playback else 0)
        w.u32(PLAYBACK + 0x14, 5)
        w.u64(address + 0x290, 0)
        if effect is not None:
            w.u64(address + 0x290, DUCKS)
            w.write(address + 0x298, bytes([int(paused)]))
            w.u64(DUCKS, SCRATCH)
            w.u64(DUCKS + 8, address)
            w.write(DUCKS + 0x38, struct.pack("<f", effect))
            w.write(SCRATCH + 0x54, struct.pack("<f", length))

    return {"args": [index], "setup": setup}


def free_playback(mu):
    args = [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8)]
    payload = bytes(mu.mem_read(mu.reg_read(UC_X86_REG_R9), 8))
    _MACHINES[id(mu)].observed.append(("release", *args, payload))


CASES.extend([
    {"symbol": "?SND_StopDuck@@YAXPEAUSndDuckActive@@@Z", "ret": "void",
     "inputs": [{"args": [DUCKS + 64 * i], "setup": lambda w, i=i, c=c, linked=linked: duck(w, i, c, linked)}
                for i in (0, 8, 127) for c in (None, 0, 7, 13) for linked in (0, 1, 2)]},
    {"symbol": "?SND_StopImmediate@@YAXH@Z", "ret": "void", "observe": {"SND_StopVoicePFutz": "i"},
     "fakes": {"SND_StopVoicePFutz": lambda mu: None, "SND_QueueAdd": free_playback},
     "inputs": [immediate(i, active, driver, playback, effect=None) for i in (0, 95)
                for active in (True, False) for driver in (True, False) for playback in (True, False)] +
               [immediate(3, True, True, True, paused, effect, length) for paused in (True, False)
                for effect in (0.0, 1.52879e-5, 0.2) for length in (0.0, 1.0)]},
])
