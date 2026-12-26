"""Source shutdown, loaded data submission, stream progress bounds and decoder release."""
import struct

from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX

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

DECODERS = 0x14C767B80


def allocate(streamed, slot, stream_slot=0, fmt=8, delay=None):
    entry = bytearray(range(36))
    entry[0x1B] = fmt

    def setup(w):
        w.u64(INTERFACES + 8 * 0x70 + 0x50, CALLBACK)
        w.u64(0x14D7FA940, 0x12345)
        for i in range(288 if delay or slot is None else slot):
            w.u32(DECODERS + i * 0x8180, 2)
        if slot is not None:
            address = DECODERS + slot * 0x8180
            w.write(address + 4, b"\xCC" * 124)
            w.write(address + 0x8080, b"\xAA" * 0x90)
        for i in range(stream_slot):
            w.u32(STREAM + 0xC0 * i, 1)

    def create(mu):
        decoder = mu.reg_read(UC_X86_REG_RCX)
        _MACHINES[id(mu)].observed.append(("creating", bytes(mu.mem_read(decoder, 0x80))))

    def sleep(mu):
        machine = _MACHINES[id(mu)]
        machine.observed.append(("sleep", mu.reg_read(UC_X86_REG_RCX)))
        if sum(c[0] == "sleep" for c in machine.observed) == delay:
            machine._emulated_write(DECODERS + slot * 0x8180, bytes(4))

    return {"args": [streamed, entry, 0xABCD12345678, 1234, b"asset\0", 22], "setup": setup,
            "fakes": {CALLBACK: create, "KERNEL32.dll!Sleep": sleep}}


CASES.append({"symbol": "?SD_DecoderAllocate@@YAPEAUsd_decoder@@_NPEBUSndAssetBankEntry@@PEBXHPEBDH@Z", "ret": "int64",
              "observe": {CALLBACK: "qq", "SD_SourceUpdate": "qq", "KERNEL32.dll!SetEvent": "q"},
              "fakes": {"SD_SourceUpdate": lambda mu: None},
              "inputs": [allocate(True, 2, stream_slot=i) for i in (0, 29, 47, 48)]
              + [allocate(False, 0, fmt=i) for i in (0, 5, 8, 10)]
              + [allocate(False, i) for i in (10, 287, None)]
              + [allocate(True, 0, delay=delay) for delay in (1, 3, 4)]})
