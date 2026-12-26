"""Asynchronous sound bank requests, completion and cleanup."""
import struct

from harness import HEAP, SCRATCH, TLS_BLOCK, _MACHINES
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RCX, UC_X86_REG_RDX

G_SB = 0x149474E80
MAGIC = 0x12233445
CHUNK = 64 * 1024 * 1024


def load(pending):
    buf = bytearray(0x1278)
    struct.pack_into("<IIII", buf, 0x1268, 1, 0, 3, pending)
    return bytes(buf)


def ready(w):
    w.u32(G_SB, MAGIC)


def read(size, pending):
    buf = bytearray(load(pending))
    struct.pack_into("<II", buf, 0x1268, 0, 1)
    return {"args": [bytes(buf), 11, 0x100002000, size, SCRATCH], "setup": ready}


CASES = [
    {"symbol": "?SND_BankReadCallback@@YAXHH_JPEAX@Z", "ret": "void",
     "observe": {"Com_PrintWarning": "iis"}, "fakes": {"Com_PrintWarning": lambda mu: None},
     "inputs": [{"args": [11, status, 4096, load(pending)], "setup": ready}
                for status in range(10) for pending in (0, 1, 2)]},
    {"symbol": "?SND_StreamRead@@YAXPEAUSndBankLoad@@H_J1PEAX@Z", "ret": "void",
     "observe": {"Stream_AddRequest": "iqqqiiqqq"}, "fakes": {"Stream_AddRequest": lambda mu: 1},
     "inputs": [read(size, pending) for size in (0, 1, CHUNK - 1, CHUNK, CHUNK + 1, 2 * CHUNK, 2 * CHUNK + 4096)
                for pending in (0, 3)]},
]


def load_error(stream_file, load_file, current):
    buf = bytearray(load(1))
    struct.pack_into("<Q", buf, 0, SCRATCH)
    struct.pack_into("<iI", buf, 0x914, stream_file, 1)
    struct.pack_into("<iI", buf, 0x122C, load_file, 1)

    def setup(w):
        ready(w)
        w.u64(G_SB + 0x38F70, current)
        for i, name in enumerate((b"bank", b"zone", b"game", b"sound")):
            address = SCRATCH + 0x100 + i * 16
            w.write(address, name + b"\0")
            w.u64(SCRATCH + 8 * i, address)

    return {"args": [bytes(buf)], "setup": setup}


def read_toc(named, count, allocated):
    bank = bytearray(0x918)
    struct.pack_into("<I", bank, 8, 36)
    struct.pack_into("<I", bank, 0x14, count)
    struct.pack_into("<Q", bank, 0x28, 0x100004000)
    if named:
        bank[0x800:0x805] = b"audio"
    struct.pack_into("<QII", bank, 0x900, 0xDEAD, 77, 9)
    return {"args": [bytes(load(0)), bytes(bank)], "setup": ready,
            "fakes": {"SD_Alloc": lambda mu: SCRATCH if allocated else 0}}


ERROR_CALLS = {"Stream_CloseFile": "i", "SND_QueueAdd": "qiiq", "Com_Error_": "siisssss"}
CASES.extend([
    {"symbol": "?SND_BankLoadError@@YAXPEAUSndBankLoad@@@Z", "ret": "void",
     "observe": ERROR_CALLS, "fakes": {name: (lambda mu: None) for name in ERROR_CALLS},
     "inputs": [load_error(a, b, current) for a in (-1, 0, 2) for b in (-1, 3) for current in (0, HEAP, SCRATCH)]},
    {"symbol": "?SND_StartTocRead@@YA_NPEAUSndBankLoad@@PEAUSndAssetBankLoad@@@Z", "ret": "char",
     "observe": {"va": "ss", "SD_Alloc": "qii", "SND_BankLoadError": "q", "Com_PrintWarning": "iiss", "SND_StreamRead": "qiqqq"},
     "fakes": {"va": lambda mu: SCRATCH + 0x7000, "SND_BankLoadError": lambda mu: None,
               "Com_PrintWarning": lambda mu: None, "SND_StreamRead": lambda mu: None},
     "inputs": [read_toc(named, count, allocated) for named in (True, False)
                for count in (0, 1, 56, 57, 512, 513) for allocated in (False, True)]},
])


QSORT = "api-ms-win-crt-utility-l1-1-0.dll!qsort"


def enqueue(items):
    buf = bytearray(load(0))
    struct.pack_into("<I", buf, 0x934, len(items))
    buf[0x1120:0x1125] = b"sound"
    struct.pack_into("<QII", buf, 0x1220, SCRATCH, len(items), 9)
    buf[0x1238:0x1258] = b"\xAA" * 32

    def setup(w):
        ready(w)
        w.write(TLS_BLOCK + 0x10, b"\1")
        for i, (size, offset) in enumerate(items):
            w.write(SCRATCH + i * 36, struct.pack("<II8xQ", len(items) - i, size, offset))
    return {"args": [bytes(buf)], "setup": setup}


def sort_entries(mu):
    count = mu.reg_read(UC_X86_REG_RDX)
    data = bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RCX), 36 * count)) if count else b""
    _MACHINES[id(mu)].observed.append(("sort", data))


ENQUEUE_CALLS = {"Sys_EnterCriticalSection": "i", "Sys_LeaveCriticalSection": "i", "va": "ss", "SD_Alloc": "qii",
                 "Com_PrintWarning": "iissqq", "SND_StreamRead": "qiqqq", QSORT: "qqqq"}
CASES.append({"symbol": "?SND_EnqueueLoadedAssets@@YAXPEAUSndBankLoad@@@Z", "ret": "void", "observe": ENQUEUE_CALLS,
              "fakes": {**{name: (lambda mu: None) for name in ENQUEUE_CALLS}, QSORT: sort_entries,
                        "va": lambda mu: SCRATCH + 0x7000,
                        "SD_Alloc": lambda mu: SCRATCH + (0x1000 if mu.reg_read(UC_X86_REG_R8) == 256 else 0x2000)},
              "inputs": [enqueue(items) for items in ([], [(0, 0)], [(4, 0)], [(64, 2048)],
                                                      [(4, 4096), (192, 2048)], [(4096, 0), (128, 2048), (16, 8192)])]})


def update(state, pending=0, error=0, gated=False, fail=None):
    buf = bytearray(load(0))
    struct.pack_into("<Q", buf, 0, SCRATCH)
    struct.pack_into("<III", buf, 0x1268, pending, error, state)
    struct.pack_into("<III", buf, 0x914, 10, 1, 1)
    struct.pack_into("<III", buf, 0x122C, 11, 1, 1)
    struct.pack_into("<I", buf, 0x934, 103)

    def setup(w):
        ready(w)
        w.u32(G_SB + 0x38F60, int(gated))
        w.u64(G_SB + 0x38F70, SCRATCH if gated else 0 if state == 0 else HEAP)
        w.write(G_SB + 0x38F78, b"\xCC" * 2048)
        for offset in (0x50, 0x60, 0x10060, 0x14058, 0x14060):
            w.u64(G_SB + offset, 0x1234)

    def check(what):
        def call(mu):
            # Both checks ignore their first argument in Store.
            asset = mu.reg_read(UC_X86_REG_RDX)
            _MACHINES[id(mu)].observed.append((what, asset, bytes(mu.mem_read(asset, 16)),
                                              bytes(mu.mem_read(G_SB + 0x38F70, 8))))
            return int(fail != what)
        return call

    def start_toc(mu):
        if fail == "start":
            mu.mem_write(HEAP + 0x1270, struct.pack("<I", 8))
        return int(fail != "start")

    return {"args": [bytes(buf)], "setup": setup, "fakes": {
        "SND_HeaderCheck": check("header"), "SND_TocCheck": check("toc"), "SND_StartTocRead": start_toc,
    }}


UPDATE_CALLS = {"SND_QueueAdd": "qiiq", "SND_StartHeaderRead": "bqq", "SND_BankLoadError": "q",
                "SND_StartTocRead": "qq", "SND_EnqueueLoadedAssets": "q"}
CASES.append({"symbol": "?SND_BankLoadUpdateState@@YAXPEAUSndBankLoad@@@Z", "ret": "void",
              "observe": UPDATE_CALLS, "fakes": {name: (lambda mu: 0) for name in UPDATE_CALLS},
              "inputs": [update(s, pending, error) for s in range(10) for pending, error in ((0, 0), (1, 0), (0, 1))]
                        + [update(s, gated=True) for s in (0, 5)]
                        + [update(s, gated=True, fail=why) for s in (1, 3) for why in ("header", "start")]
                        + [update(s, gated=True, fail="toc") for s in (2, 4)]})
