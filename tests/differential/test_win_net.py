"""Hand-written cases for win32/win_net.cpp: Sys_GetPacket.

Winsock is the model in winsock.py (recvfrom scripted per input, logged with its arguments). The packet checksum
(sub_142246240) is faked with a simple sum for both runs, so inputs can carry right and wrong trailers; _LittleShort is
the original's (Swap_Init's pointer to the identity 1423B3990, set in the setup). The other packet source (sub_1414F9E80) is faked per input:
it writes a packet and returns its length, or returns -2, -9 or another code.

The arguments are the address (16 bytes), the msg_t (0x38) and the packet buffer, one after another on pages, so
the msg_t's data pointer is the buffer's known address. Inputs: no socket, recvfrom datagrams (IPv4 and not) of
0..4 bytes, typical, maxsize - 1, maxsize and longer; recvfrom errors and 0; header nibbles 0..15 on both sides;
right and wrong checksums; maxsize 0x10..0x800; splitSize making the read overflow.

Mutation check: see the commit adding this file.
"""
import random
import struct

from harness import HEAP
from winsock import Winsock, sockaddr_in

SYM = "?Sys_GetPacket@@YA_NPEAUnetadr_t@@PEAUmsg_t@@@Z"
IP_SOCKET, LITTLE_SHORT, LITTLE_SHORT_FN = 0x159B81268, 0x159B5A140, 0x1423B3990
MSG_AT, BUF_AT = HEAP + 0x1000, HEAP + 0x2000
BUF = 0x1000


def checksum(body):
    return sum(body) * 7 + len(body) & 0xFFFF


def fake_checksum(mu):
    from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX
    a, n = mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF
    n = n - (1 << 32) if n >> 31 else n
    return checksum(bytes(mu.mem_read(a, n)) if n > 0 else b"")


def packet(r, size, ids=None, good=True):
    """A header byte, size - 3 body bytes and a little-endian checksum (size >= 3)."""
    ids = r.choice([0x00, 0x01, 0x10, 0x44, 0x32]) if ids is None else ids
    body = r.randbytes(max(size - 3, 0))
    c = checksum(body) ^ (0 if good else 0x5A5A)
    return (bytes([ids]) + body + struct.pack("<H", c))[:size]


def fake_other(item):
    def fn(mu):
        from unicorn.x86_const import UC_X86_REG_RDX
        if isinstance(item, int):
            return item & 0xFFFFFFFFFFFFFFFF
        mu.mem_write(mu.reg_read(UC_X86_REG_RDX), item)
        return len(item)
    return fn


def one(maxsize=0x800, socket=0x1F0, recvfrom=(), other=-2, split=0):
    msg = struct.pack("<iiQQiiiii", 0, 0, BUF_AT, 0, maxsize, 0x77, split, 0x55, 3) + struct.pack("<iii", 0, 0, 9)
    state = Winsock(recvfrom=list(recvfrom))

    def setup(w):
        state.copy().install(w.m)
        w.u64(IP_SOCKET, socket)
        w.u64(LITTLE_SHORT, LITTLE_SHORT_FN)
    return {"args": [bytes(16), msg, bytes(BUF)], "setup": setup, "fakes": {"sub_1414F9E80": fake_other(other)}}


SRC = sockaddr_in(b"\x0a\x00\x00\x07", 3074)
SRC6 = struct.pack("<H", 23) + bytes(14)


def inputs():
    r = random.Random(95)
    out = []
    for size in (1, 2, 3, 4, 5, 40, 0x7FF, 0x800, 0x900):
        out.append(one(recvfrom=[(packet(r, size), SRC)]))
    for ids in (0x00, 0x04, 0x40, 0x44, 0x05, 0x50, 0x0F, 0xF0, 0x45, 0x54):
        out.append(one(recvfrom=[(packet(r, 30, ids), SRC)]))
    for good in (True, False):
        for maxsize in (0x10, 0x40, 0x100, 0x800):
            out.append(one(maxsize=maxsize, recvfrom=[(packet(r, r.randrange(3, maxsize + 4), good=good), SRC)]))
    out.append(one(recvfrom=[(packet(r, 30), SRC6)]))
    out.append(one(recvfrom=[0]))
    out.append(one(recvfrom=[-1], other=packet(r, 50)))
    out.append(one(recvfrom=[-1], other=-9))
    out.append(one(recvfrom=[-1], other=-2))
    out.append(one(recvfrom=[-1], other=-1))
    out.append(one(recvfrom=[-5]))
    for other in (packet(r, 60), packet(r, 60, good=False), packet(r, 2), -2, -9, 0, -3, 0x800):
        out.append(one(socket=0, other=other))
    out.append(one(socket=0, other=packet(r, 0x7FF)))
    for split in (-30, -29, -100):
        out.append(one(recvfrom=[(packet(r, 30), SRC)], split=split))
    return out


CASES = [{"symbol": SYM, "ret": "char", "inputs": inputs(), "fakes": {"sub_142246240": fake_checksum}}]
