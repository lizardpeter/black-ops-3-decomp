"""Output ring filling and format 8 updates, using stand-in codec callbacks."""
import struct

INTERFACES = 0x14C7676A0
POOL = 0x14C767B80
LOCK, UNLOCK, AVAILABLE, COMPLETE, CONSUME, FRAME_COUNT = (
    0x14234AD90, 0x14234ADC0, 0x14234AEE0, 0x14234AF20, 0x142348F10, 0x14234AF50)


def fill(channels=2, count=0, available=16, done=0, last=0, eos=0, looping=0, frames=0, total=12, complete=True):
    decoder = bytearray(128)
    struct.pack_into("<QQIIIII", decoder, 0x58, last, frames, eos, 0, 0, done, 8)
    source = bytearray(0x48)
    source[0x19:0x1B] = bytes([channels, looping])
    output = bytearray(0x800C)
    struct.pack_into("<II", output, 0x8000, 8192 // channels - 6, count)

    def setup(w):
        codec = INTERFACES + 8 * 0x70
        w.write(codec + 0x10, struct.pack("<4Q", LOCK, UNLOCK, AVAILABLE, COMPLETE))
        w.u64(codec + 0x40, CONSUME)
        w.u64(codec + 0x58, FRAME_COUNT)

    return {"args": [decoder, source, output], "setup": setup,
            "fakes": {AVAILABLE: lambda mu: available, COMPLETE: lambda mu: int(complete), FRAME_COUNT: lambda mu: total}}


def update(state, primed, source_error, decoder_error, done, count):
    def setup(w):
        for i in (0, 142, 287):
            slot = POOL + i * 0x8180
            w.u32(slot, state)
            w.u32(slot + 0x48, primed)
            w.u32(slot + 0x4C, source_error)
            w.u32(slot + 0x6C, decoder_error)
            w.u32(slot + 0x8084, count)
    return {"args": [], "setup": setup, "fakes": {"sub_14265A680": lambda mu: done}}


CASES = [
    {"symbol": "?sub_14265A680@@YA_NPEAUsd_decoder@@PEAUsd_source@@PEAUsd_decoder_output@@@Z", "ret": "char",
     "observe": {LOCK: "q", UNLOCK: "q", AVAILABLE: "qi", COMPLETE: "qq", CONSUME: "qiq", FRAME_COUNT: "q"},
     "fakes": {LOCK: lambda mu: None, UNLOCK: lambda mu: None, CONSUME: lambda mu: None},
     "inputs": [fill(channels=c, count=n, available=a) for c in (1, 2, 6, 8) for n in (0, 511, 512)
                for a in (0, 7, 8, 23, 9000)] +
               [fill(last=0x5555, eos=1, frames=frames, available=a, looping=looping, complete=complete)
                for frames in (11, 12, 13) for a in (7, 8) for looping in (0, 1) for complete in (True, False)]
               + [fill(done=1), fill(last=0x5555, eos=0)]},
    {"symbol": "?sub_14233A4C0@@YAXXZ", "ret": "void",
     "observe": {"SD_SourceUpdate": "qq", "sub_14265A680": "qqq"}, "fakes": {"SD_SourceUpdate": lambda mu: None},
     "inputs": [update(s, p, e, d, done, count) for s, p, e, d in
                ((0, 1, 0, 0), (1, 1, 0, 0), (2, 1, 0, 0), (2, 0, 0, 0), (2, 1, 1, 0), (2, 1, 0, 1))
                for done in (0, 1) for count in (0, 1)]},
]
