"""Hand-written cases for lobby/msg/lobby_msgrw.cpp: LobbyMsgRW_PackageElement.

The LobbyMsg is the first buffer and the packet the second (passed as a third argument the function ignores, so it
lands at a known address and is compared after the call). Writing: with and without an element to add, with the
packet full, nearly full and empty, and the overflow flag already set. Reading: each marker byte (0x0D, 0x0E), other
type bytes and arbitrary ones, the end of the packet (readcount at cursize), reads that continue into splitData's
absence, and a debug block (0x0F ... 0x10) before the marker. Package types 0..3 and -1, overflowed or not. The return value, the
LobbyMsg (overflow flag, sizes, read position, encodeFlags) and the packet are compared.

Mutation check: see the commit adding this file.
"""
import random

import lobbymsg as L

ELEMENT = "?LobbyMsgRW_PackageElement@@YA_NPEAULobbyMsg@@_N@Z"


def inp(lobbymsg, add, packet):
    return {"args": [lobbymsg, add, bytes(packet) + bytes(L.PACKET_SIZE - len(packet))], "setup": L.setup}


def inputs():
    r = random.Random(78)
    out = []
    for package in (0, 1, 2, 3, -1):
        for add in (0, 1):
            for overflowed in (0, 1):
                out.append(inp(L.lobbymsg(None, package, 4, 16, 2, 0, overflowed), add, b"\x0d\x0e\x00\x07"))
    # writing: room, exactly full, over full, already overflowed
    for _ in range(120):
        maxsize = r.choice([0, 1, 2, 8, 64])
        cursize = r.choice([0, maxsize - 1, maxsize, maxsize + 1, r.randrange(0, 65)])
        out.append(inp(L.lobbymsg(None, L.WRITE, cursize, maxsize, r.getrandbits(8), 0, r.choice([0, 0, 1])),
                       r.choice([0, 1, 1]), r.randbytes(r.randrange(0, 70))))
    # reading: the marker and what isn't one
    for marker in list(range(0, 0x12)) + [0x40, 0x80, 0xFF]:
        if marker == 0x0F:
            continue
        for at in (0, 3):
            packet = bytes([marker if i == at else r.getrandbits(8) for i in range(8)])
            out.append(inp(L.lobbymsg(None, L.READ, 8, 8, r.getrandbits(8), at, r.choice([0, 1])), r.choice([0, 1]),
                           packet))
    for _ in range(150):
        n = r.randrange(0, 12)
        packet = bytes(r.choice([0x0D, 0x0D, 0x0E, 0x00, 0x09, r.getrandbits(8)]) for _ in range(n))
        readcount = r.choice([0, n, max(0, n - 1), n + 1, r.randrange(0, n + 2)])
        out.append(inp(L.lobbymsg(None, L.READ, n, n, r.getrandbits(8), readcount, r.choice([0, 0, 1])),
                       r.choice([0, 1]), packet))
    # a debug block before the marker: 0x0F, typed fields, 0x10
    for marker in (0x0D, 0x0E, 0x05):
        for body in (b"", b"\x00\x01\x00\x00\x00", b"\x05\x07"):
            packet = b"\x0f" + body + b"\x10" + bytes([marker])
            out.append(inp(L.lobbymsg(None, L.READ, len(packet), len(packet), 0), 1, packet))
    return out


CASES = [{"symbol": ELEMENT, "ret": "char", "inputs": inputs()}]
