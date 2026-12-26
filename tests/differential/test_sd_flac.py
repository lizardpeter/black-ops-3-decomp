"""Format 8 decoder slots, FLAC input callbacks, interleaving and sample conversion."""
import struct

from harness import SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX

POOL = 0x14C767B80
FLAC = 0x14D082B80
MEMSET = "VCRUNTIME140.dll!memset"
NEW = "FLAC__stream_decoder_new"


def decoder():
    return struct.pack("<QQ", 2, FLAC) + bytes(0x70)


def consume(channels, frames, start):
    def setup(w):
        w.u32(FLAC + 0x4020, start)
        w.u32(FLAC + 0x4028, frames + 8)
        w.u32(FLAC + 0x403C, channels)
        samples = [-32768, -32767, -135, -1, 0, 1, 8192, 32767] * 12
        w.write(FLAC + 0x20 + 2 * start * channels, struct.pack("<96h", *samples))

    return {"args": [decoder(), frames, b"\xCC" * 512], "setup": setup}


def read(first, second, request, limit, loop, single):
    def setup(w):
        w.write(SCRATCH, bytes(range(128)))
        w.write(FLAC, struct.pack("<Q2Q2I", 0, SCRATCH if first else 0, SCRATCH + 64 if second else 0, first, second))
        w.write(FLAC + 0x4035, bytes([loop, single]))
        w.u32(FLAC + 0x4040, limit)
        w.u32(FLAC + 0x4048, 3)
    return {"args": [0, b"\xCC" * 128, struct.pack("<Q", request), decoder()], "setup": setup}


def write(channels, frames, wrap):
    def setup(w):
        w.u32(FLAC + 0x4024, 8192 // channels - 2 if wrap else 0)
        w.u32(FLAC + 0x4028, 10)
        w.u32(FLAC + 0x402C, 1234)
        for i in range(channels):
            ptr = SCRATCH + 0x100 * i
            w.write(ptr, struct.pack("<16i", *[(j - 8) * 12345 + i for j in range(16)]))

    return {"args": [0, struct.pack("<III", frames, 48000, channels),
                     struct.pack(f"<{channels}Q", *[SCRATCH + 0x100 * i for i in range(channels)]), decoder()],
            "setup": setup}


CASES = [
    {"symbol": "?sub_14233A290@@YAXPEAUsd_decoder@@IPEAM@Z", "ret": "void",
     "inputs": [consume(c, frames, start) for c in (1, 2, 6) for frames in (0, 1, 7, 8, 9, 16) for start in (0, 32)]},
    # Observe the single 14 MiB clear and start with the zeroed BSS. This
    # keeps the byte journal limited to the 576 instance and decoder pointers.
    {"symbol": "?sub_14233A3C0@@YAXXZ", "ret": "void", "observe": {MEMSET: "qbq", NEW: ""},
     "fakes": {MEMSET: lambda mu: mu.reg_read(UC_X86_REG_RCX),
               NEW: lambda mu: 0x123400000 + 32 * len(_MACHINES[id(mu)].observed)}, "inputs": [[]]},
    {"symbol": "?sub_14233A550@@YAHPEBUFLAC__StreamDecoder@@PEAEPEA_KPEAUsd_decoder@@@Z", "ret": "int",
     "inputs": [read(a, b, n, limit, loop, single) for a, b in ((0, 0), (8, 0), (8, 12))
                for n, limit in ((0, 20), (5, 20), (8, 20), (12, 20), (24, 20), (20, 11), (0x100000001, 20))
                for loop, single in ((0, 0), (1, 0), (1, 1))]},
    {"symbol": "?sub_14233A660@@YAHPEBUFLAC__StreamDecoder@@PEBUFLAC__Frame@@PEBQEBHPEAUsd_decoder@@@Z", "ret": "int",
     "inputs": [write(c, frames, wrap) for c in (1, 2, 6, 8) for frames in (0, 1, 7, 16) for wrap in (False, True)]},
]


def queued(first, second, *args):
    def setup(w):
        w.write(FLAC + 8, struct.pack("<QQII", first, second, 300, 600))
    return {"args": [decoder(), *args], "setup": setup}


def create(stream_size, channels, loop):
    entry = bytearray(36)
    struct.pack_into("<II", entry, 4, 0x1234, 56789)
    entry[0x19:0x1B] = bytes([channels, loop])
    slot = bytearray(decoder())
    if stream_size is not None:
        struct.pack_into("<Q", slot, 0x40, SCRATCH)

    def setup(w):
        w.write(FLAC + 0x4030, b"\xCC" * 32)
        w.u64(SCRATCH + 0xB0, SCRATCH + 256)
        w.u32(SCRATCH + 260, stream_size or 0)
    return {"args": [slot, entry], "setup": setup}


PAIR = [(0, 0), (0x1111, 0), (0, 0x2222), (0x1111, 0x2222)]
CASES.extend([
    {"symbol": "?sub_14233A1A0@@YAXPEAUsd_decoder@@@Z", "ret": "void", "inputs": [[decoder()]]},
    {"symbol": "?sub_14233A1B0@@YAXPEAUsd_decoder@@@Z", "ret": "void", "inputs": [[decoder()]]},
    {"symbol": "?sub_14233A1C0@@YAIPEAUsd_decoder@@I@Z", "ret": "int",
     "inputs": [{"args": [decoder(), requested], "setup": lambda w, n=n: w.u32(FLAC + 0x4028, n)}
                for requested in (0, 1, 63) for n in (0, 13, 8192)]},
    {"symbol": "?sub_14233A1D0@@YA_NPEAUsd_decoder@@PEBX@Z", "ret": "char",
     "inputs": [queued(a, b, p) for a, b in PAIR for p in (0, 0x1111, 0x2222, 0x3333)]},
    {"symbol": "?sub_14233A200@@YA_NPEAUsd_decoder@@@Z", "ret": "char",
     "inputs": [queued(a, b) for a, b in PAIR]},
    {"symbol": "?sub_14233A230@@YAXPEAUsd_decoder@@PEBX_J_N@Z", "ret": "void",
     "inputs": [queued(a, b, 0x123456789, size, eos) for a, b in PAIR for size in (0, 256, 0x100000007)
                for eos in (0, 1)]},
    {"symbol": "?sub_14233A3B0@@YAHPEAUsd_decoder@@@Z", "ret": "int", "inputs": [[decoder()]]},
    {"symbol": "?sub_14233A440@@YAXXZ", "ret": "void", "inputs": [[]]},
    {"symbol": "?sub_14233A450@@YAXPEAUsd_decoder@@PEBUSndAssetBankEntry@@@Z", "ret": "void",
     "inputs": [create(size, c, loop) for size in (None, 0x3FFFF, 0x40000, 0x40001)
                for c in (1, 2, 6) for loop in (0, 1)]},
    {"symbol": "?sub_14233A720@@YAXPEBUFLAC__StreamDecoder@@HPEAUsd_decoder@@@Z", "ret": "void",
     "inputs": [[0, status, decoder()] for status in (0, 1, 2)]},
    {"symbol": "?sub_14233A900@@YAHPEAUsd_decoder@@@Z", "ret": "int",
     "inputs": [{"args": [decoder()], "setup": lambda w, n=n: w.u32(FLAC + 0x4038, n)}
                for n in (0, 7, 8, 9, 255, 0xFFFFFFFF)]},
])

INIT = "FLAC__stream_decoder_init_stream"
RESET = "FLAC__stream_decoder_reset"
PROCESS = "FLAC__stream_decoder_process_single"
STATE = "FLAC__stream_decoder_get_state"


def thread(slot, state=2, initialized=True, data=True, available=0, looping=False, single=False, eof=True, ended=False):
    flac = FLAC + 0x4060 * slot

    def setup(w):
        w.u32(POOL + slot * 0x8180, state)
        w.u64(POOL + slot * 0x8180 + 8, flac)
        w.u32(flac, 9)
        if data:
            w.u64(flac + 8, SCRATCH)
            w.u32(flac + 0x18, 1024)
        w.write(flac + 0x20, b"\x88" * 32)
        w.write(flac + 0x4020, struct.pack("<IIIII4B5I", 12, 15, available, 146, int(initialized),
                                          1, int(looping), int(single), int(ended), 987, 2, 8192, 23, 30))
        w.u64(flac + 0x4050, 0x12345678)

    def process(mu):
        machine = _MACHINES[id(mu)]
        count = struct.unpack("<I", mu.mem_read(flac + 0x4028, 4))[0]
        machine._emulated_write(flac + 0x4028, struct.pack("<I", count + 1024))
        return 1

    return {"args": [], "setup": setup,
            "fakes": {INIT: lambda mu: 0, RESET: lambda mu: 1, PROCESS: process, STATE: lambda mu: 4 if eof else 0}}


CASES.append({"symbol": "?sub_14233A730@@YAXXZ", "ret": "void",
              "observe": {INIT: "qqqqqqqqqq", RESET: "q", PROCESS: "q", STATE: "q"},
              "inputs": [thread(i, initialized=initialized, data=data, eof=eof)
                         for i in (0, 287) for initialized in (True, False) for data in (True, False) for eof in (True, False)]
              + [thread(2, looping=True, single=single, available=count)
                 for single in (True, False) for count in (0, 3072, 3073)]
              + [thread(3, state=1), thread(2, ended=True), thread(0, state=3), thread(287, state=3, initialized=False)]})
