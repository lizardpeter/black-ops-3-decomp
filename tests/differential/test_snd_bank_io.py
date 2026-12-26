"""Asynchronous sound bank requests, completion and cleanup."""
import struct

from harness import SCRATCH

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
