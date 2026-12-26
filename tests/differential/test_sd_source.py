"""Source shutdown, loaded data submission, stream progress bounds and decoder release."""
import struct

from harness import _MACHINES

STREAM = 0x1494AEC40
BUFFERS = STREAM + 48 * 0xC0
INTERFACES = 0x14C7676A0
CALLBACK = 0x14234AD90


def source(streamed):
    data = bytearray(b"\xA5" * 0x48)
    struct.pack_into("<I", data, 4, 0xFC00)
    struct.pack_into("<QQ", data, 0x28, 0xABCDEF0123, STREAM if streamed else 0)
    return data


def stream(w, refs, flags):
    w.write(STREAM, b"\xBC" * 0xC0)
    w.u32(STREAM + 0x10, 77)
    for i, index in enumerate((0, 1, 2, 47)):
        address = BUFFERS + 0x58 * index
        w.u32(address, refs if i < 3 else 0)
        w.u32(address + 0x10, 77 if i != 1 else 78)
        w.u64(address + 0x18, 12345)
        w.u32(address + 0x34, 300 + i)
        if flags:
            w.u32(address + flags, 1)
    w.u64(STREAM + 0x70, BUFFERS)
    w.u64(STREAM + 0x80, BUFFERS + 0x58)
    w.u64(STREAM + 0x88, BUFFERS + 0xB0)


def submit(format_id, eos, iterations):
    data = bytearray(0x80)
    struct.pack_into("<I", data, 0x68, eos)
    struct.pack_into("<I", data, 0x78, format_id)

    def step(mu):
        machine = _MACHINES[id(mu)]
        return int(sum(call[0] == 0x14265B1B0 for call in machine.observed) <= iterations)

    return {"args": [source(iterations is not None), data],
            "setup": lambda w: w.u64(INTERFACES + format_id * 0x70 + 0x38, CALLBACK),
            "fakes": {"sub_14265B1B0": step}}


def free(format_id, next_state, streamed, invalidate):
    decoder = bytearray(b"\xBC" * 0x90)
    decoder[0x10:0x58] = source(streamed)
    struct.pack_into("<I", decoder, 0x78, format_id)

    def setup(w):
        w.u64(INTERFACES + format_id * 0x70 + 0x48, CALLBACK)
        stream(w, 2, 0)

    return {"args": [invalidate, decoder], "setup": setup, "fakes": {CALLBACK: lambda mu: next_state}}


# Store ignores the second Stream_FreeRequest parameter (142247F99 overwrites its saved slot).
REQUEST = {"Stream_FreeRequest": "i"}
CASES = [
    {"symbol": "?SD_SourceShutdown@@YAX_NPEAUsd_source@@@Z", "ret": "void", "observe": REQUEST,
     "fakes": {"Stream_FreeRequest": lambda mu: None},
     "inputs": [{"args": [inv, source(True)], "setup": lambda w, r=r, f=f: stream(w, r, f)}
                for inv in (0, 1) for r in (1, 2, 3) for f in (0, 0x40, 0x44, 0x48, 0x50)]
               + [[0, source(False)], [1, source(False)]]},
    {"symbol": "?SD_SourceUpdate@@YAXPEAUsd_source@@PEAUsd_decoder@@@Z", "ret": "void",
     "observe": {CALLBACK: "qqib", "sub_14265B1B0": "qq"}, "fakes": {CALLBACK: lambda mu: None},
     "inputs": [submit(i, eos, n) for i in (0, 8, 10) for eos in (0, 1) for n in (None, 0, 1, 9, 10, 12)]},
    {"symbol": "?SD_DecoderFree@@YAX_NPEAUsd_decoder@@@Z", "ret": "void",
     "observe": {**REQUEST, CALLBACK: "q"}, "fakes": {"Stream_FreeRequest": lambda mu: None},
     "inputs": [free(i, state, streamed, inv) for i in (0, 8, 10) for state in (0, 3)
                for streamed in (True, False) for inv in (0, 1)]},
]
