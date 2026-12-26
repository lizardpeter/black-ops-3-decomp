"""Store stream buffer reuse, preload expiry, scheduling, and completion accounting."""
import struct

STREAMS = 0x1494AEC40
BUFFERS = STREAMS + 0x2400
OFFSET = 0x100004000
HASH = 0x12345678
CLOCK = {"WINMM.dll!timeGetTime": lambda mu: 2000}


def ready(w):
    w.u32(0x15A122D50, 1)
    w.u32(0x149333838, 100)
    w.u32(STREAMS + 0x3488, 3)
    w.u32(STREAMS + 0x3498, 4)


def lookup(slot, flag, valid, preload):
    def setup(w):
        b = BUFFERS + slot * 0x58
        w.u32(b, 2)
        w.u32(b + 0x10, HASH)
        w.u64(b + 0x18, OFFSET)
        w.u32(b + 0x40, valid)
        w.u32(b + 0x4C, preload)
        if flag:
            w.u32(b + flag, 1)
    return {"args": [HASH, OFFSET], "setup": setup}


def acquire(slot, refs, expires):
    def setup(w):
        ready(w)
        for i in range(48):
            w.u32(BUFFERS + 0x58 * i, 3)
        b = BUFFERS + slot * 0x58
        w.write(b, b"\xDD" * 0x58)
        w.u32(b, refs)
        w.write(b + 0x40, struct.pack("<5I", 0, 0, 0, expires, 1))
    return {"args": [], "setup": setup}


def callback(status, actual, latency, elapsed):
    data = bytearray(0x58)
    struct.pack_into("<I", data, 0, 2)
    struct.pack_into("<QII", data, 0x20, 1024, latency, 1900 - elapsed)
    return {"args": [17, status, actual, data], "setup": ready}


def read(slot, hit, accepted, initialized):
    def setup(w):
        if initialized:
            ready(w)
        for i in range(slot):
            w.u32(BUFFERS + i * 0x58, 3)
        if slot < 48:
            b = BUFFERS + slot * 0x58
            w.u64(b + 0x38, STREAMS)
            if hit:
                w.u32(b + 0x10, HASH)
                w.u64(b + 0x18, OFFSET)
                w.u32(b + 0x40, 1)
    return {"args": [b"audio\0", 55, OFFSET, 113, 123], "setup": setup,
            "fakes": {"Stream_AddRequest": lambda mu: int(accepted)}}


CASES = [
    {"symbol": "?sub_14265B5F0@@YAPEAUsd_stream_buffer@@I_J@Z", "ret": "int64",
     "inputs": [lookup(i, flag, valid, preload) for i in (0, 47) for flag in (0, 0x44, 0x48, 0x50)
                for valid in (0, 1) for preload in (0, 9)] + [[HASH, OFFSET]]},
    {"symbol": "?sub_14265B690@@YAPEAUsd_stream_buffer@@XZ", "ret": "int64",
     "fakes": {**CLOCK, "Stream_FreeRequest": lambda mu: None}, "observe": {"Stream_FreeRequest": "i"},
     "inputs": [acquire(i, refs, expires) for i in (0, 23, 47)
                for refs, expires in ((0, 0), (1, 1899), (2, 1899), (1, 1900), (1, 1901))]},
    {"symbol": "?SD_StreamReadCallback@@YAXHH_JPEAX@Z", "ret": "void", "fakes": CLOCK,
     "inputs": [callback(status, size, 0, 800) for status in range(10) for size in (1023, 1024, 1025)] +
               [callback(8, 1024, latency, elapsed) for latency in (0, 90)
                for elapsed in (89, 90, 91, 999, 1000, 1001)]},
    {"symbol": "?SD_StreamBufferRead@@YAPEAUsd_stream_buffer@@PEBDI_J1H@Z", "ret": "int64",
     "fakes": {**CLOCK, "SND_HashName": lambda mu: HASH},
     "observe": {"SND_HashName": "s", "Stream_AddRequest": "iqqqiiqqq"},
     "inputs": [read(slot, hit, accepted, initialized) for slot in (0, 47, 48)
                for hit in (False, True) for accepted in (False, True) for initialized in (False, True)]},
]
