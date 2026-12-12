"""Hand-written cases for demonware/dw_instant.cpp: dwLobbyEventHandler::onGlobalInstantMessage.

The dispatcher it hands messages to (dwInstantDispatchMessage, 1414F6710) is faked for both runs: the fake records
what it was given (sender id, controller, message pointer, size) into a buffer the test compares, so the cases check
exactly what reaches it. Messages of every type the dispatcher knows ('e', 'f', 'h', 'm', 't') and others, with and
without the leading '1', sizes 0..3 and large, sender ids 0 and not, controllers 0..3.

Mutation check: see the commit adding this file.
"""
import random
import struct

from harness import HEAP
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9

SYM = "?onGlobalInstantMessage@dwLobbyEventHandler@@QEAAX_KPEADPEAXI@Z"
DISPATCH = "?dwInstantDispatchMessage@@YA_N_KIPEAXI@Z"
RECORD = 0x1000  # the record buffer is the first argument's page tail: this (0x10 bytes) then room


def record_dispatch(mu):
    """Fake dwInstantDispatchMessage: append (sender, controller, message, size) after the handler object."""
    at = HEAP + 0x10
    n = struct.unpack("<I", mu.mem_read(at, 4))[0]
    vals = [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]
    mu.mem_write(at + 8 + n * 32, struct.pack("<QQQQ", vals[0], vals[1] & 0xFFFFFFFF, vals[2], vals[3] & 0xFFFFFFFF))
    mu.mem_write(at, struct.pack("<I", n + 1))
    return 1


def handler(controller):
    b = bytearray(0x100)  # vtable (unused), controller at +8, then the record area
    struct.pack_into("<QI", b, 0, 0, controller)
    return bytes(b)


def inputs():
    r = random.Random(85)
    out = []
    bodies = [b"", b"1", b"1e", b"1equit", b"1ebind f quit\0", b"1f" + bytes(40), b"1h" + bytes(30), b"1m" + bytes(0x74),
              b"1t", b"0e", b"e", b"1E", b"1g", b"\x31\x65" + bytes(200)]
    for body in bodies:
        for sender in (0, 0x1100001234567):
            for size in sorted({len(body), max(0, len(body) - 1), 2, 1, 0}):
                out.append({"args": [handler(r.randrange(0, 4)), sender, b"name\0", body + bytes(8), size]})
    for _ in range(60):
        body = bytes([r.choice([0x31, 0x30, r.getrandbits(8)]), r.choice([0x65, 0x66, 0x68, 0x6D, 0x74, r.getrandbits(8)])])
        body += r.randbytes(r.randrange(0, 40))
        out.append({"args": [handler(r.randrange(0, 4)), r.choice([0, r.getrandbits(64)]), b"n\0", body,
                             r.choice([len(body), r.randrange(0, len(body) + 1), 0xFFFFFFFF])]})
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs(), "fakes": {DISPATCH: record_dispatch}}]
