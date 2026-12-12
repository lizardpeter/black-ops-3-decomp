"""Hand-written cases for lobby/host/lobby_host.cpp: InfoResponseLobby::Package and
Msg_InfoResponseLobbyServer::Package, reading and writing.

Both are built the way the original writes them (tests/differential/lobbymsg.py). InfoResponseLobby reads a
two-element "lobbies" sub-array into one 0xA0 lobby; a valid=0 lobby reads nothing more. The server response reads
platform, two lobbies, its own fields, then a "clientlist" whose length is the packet's clientcount (B0084: the
message buffer is larger than the struct, so clients past the 18th land in compared memory). Inputs sweep client
counts 0..18 and past it, truncate and corrupt packets, and change the valid flag. Package types 0..3.

Mutation check: see the commit adding this file.
"""
import random
import struct

import lobbymsg as L

LOBBY = "?Package@InfoResponseLobby@@QEAA_NPEAULobbyMsg@@@Z"
SERVER = "?Package@Msg_InfoResponseLobbyServer@@QEAA_NPEAULobbyMsg@@@Z"
LOBBY_MSG = 0x120   # InfoResponseLobby is 0xA0
SERVER_MSG = 0x900  # struct ends at 0x490; a count up to 40 writes to 0x800, inside this buffer, so overflow is compared
STRUCT_END = 0x490


class _W(L.Writer):
    def glob(self, key, data):
        self._key(0x0B, key)
        self.out += struct.pack("<H", len(data)) + bytes(data)  # glob length is little-endian on the wire


def _lobby_body(w, r, valid):
    # one element of a lobby's internal "lobbies" sub-array: valid (PackageBool -> type 5), then, if valid, fields
    w._key(5, "valid")
    w.out += bytes([1 if valid else 0])
    if valid:
        w.field(L.XUID, "hostxuid", r.getrandbits(64))
        w.field(L.STRING, "hostname", bytes(r.randrange(0x41, 0x5A) for _ in range(r.choice([0, 8, 31, 40]))))
        w.field(L.INT, "networkmode", r.choice([0, 1, 2]))
        w.field(L.INT, "mainmode", r.choice([0, 1, 2]))
        w.glob("secid", r.randbytes(8))
        w.glob("seckey", r.randbytes(16))
        w.glob("addrbuff", r.randbytes(0x25))
        w.field(L.STRING, "ugcName", bytes(r.randrange(0x41, 0x5A) for _ in range(r.choice([0, 8]))))
        w.field(L.UINT, "ugcVersion", r.getrandbits(32))


def write_info_lobby(w, r, valid):
    # InfoResponseLobby::Package: its own "lobbies" array of two elements, both the same lobby. Once any array has
    # started, encodeFlags keeps keys off, so w.array() leaving w.keys False matches the original writer.
    w.array("lobbies")
    for _ in range(2):
        w.element(); _lobby_body(w, r, valid)
    w.end()


def lobby_packet(r, keys, valid=True, two=True):
    w = _W(keys)
    w.array("lobbies")
    w.element(); _lobby_body(w, r, valid)
    if two:
        w.element(); _lobby_body(w, r, valid)
    w.end()
    return bytes(w.out)


def server_packet(r, keys, clientcount, elements=None, valid=True):
    w = _W(keys)
    w.field(L.UCHAR, "platform", r.choice([0, 1, 2]))
    w.array("lobbies")
    for li in range(2):
        w.element(); write_info_lobby(w, r, valid and (li == 0 or r.random() < 0.7))
    w.end()
    w.field(L.XUID, "xuid", r.getrandbits(64))
    w.field(L.STRING, "gamertag", bytes(r.randrange(0x41, 0x5A) for _ in range(r.choice([8, 24, 31, 40]))))
    w.field(L.INT, "sessionmode", r.choice([0, 1, 2]))
    w.field(L.STRING, "mapname", bytes(r.randrange(0x61, 0x7A) for _ in range(r.choice([8, 24, 31, 40]))))
    w.field(L.STRING, "gametype", bytes(r.randrange(0x61, 0x7A) for _ in range(r.choice([8, 24, 31, 40]))))
    w._key(5, "ingame"); w.out += bytes([r.choice([0, 1])])
    w.field(L.UINT, "maxclients", r.choice([8, 12, 18]))
    w.field(L.UINT, "clientcount", clientcount & 0xFFFFFFFF)
    w.array("clientlist")
    for _ in range(clientcount if elements is None else elements):
        w.element()
        w.field(L.XUID, "xuid", r.getrandbits(64))
        w.field(L.STRING, "gamertag", bytes(r.randrange(0x41, 0x5A) for _ in range(r.choice([0, 8, 31]))))
    w.end()
    return bytes(w.out)


def lobby_inputs():
    r = random.Random(85)
    out = []
    for keys in (False, True):
        for valid in (True, False):
            for two in (True, False):
                out.append(L.read_input(LOBBY_MSG, lobby_packet(r, keys, valid, two), 2 if keys else 0))
    for _ in range(60):
        p = bytearray(lobby_packet(r, r.random() < 0.3, r.random() < 0.7))
        p = p[:r.randrange(len(p) + 1)] if r.random() < 0.5 else p
        if p and r.random() < 0.5:
            p[r.randrange(len(p))] = r.getrandbits(8)
        out.append(L.read_input(LOBBY_MSG, p))
    # write round-trips
    for _ in range(20):
        m = bytearray(r.randbytes(LOBBY_MSG)); m[0] = r.choice([0, 1])
        out.append(L.write_input(bytes(m[:0xA0]), r.choice([L.PACKET_SIZE, r.randrange(0, 200)]), r.choice([0, 2])))
    return out


def server_inputs():
    r = random.Random(84)
    out = []
    counts = [0, 1, 2, 9, 17, 18, 19, 20, 24, 40]
    for count in counts:
        for keys in (False, True):
            out.append(L.read_input(SERVER_MSG, server_packet(r, keys, count), 2 if keys else 0))
            out.append(L.read_input(SERVER_MSG, server_packet(r, keys, count, elements=max(0, count - 1)), 2 if keys else 0))
    for count in (-1, 2**31 - 1):
        out.append(L.read_input(SERVER_MSG, server_packet(r, False, count, elements=2)))
    for _ in range(140):
        keys = r.random() < 0.3
        p = bytearray(server_packet(r, keys, r.choice(counts)))
        how = r.randrange(3)
        if how == 0:
            p = p[:r.randrange(len(p) + 1)]
        elif how == 1:
            for _ in range(r.randrange(1, 4)):
                p[r.randrange(len(p))] = r.getrandbits(8)
        out.append(L.read_input(SERVER_MSG, p, 2 if keys else 0))
    for _ in range(30):
        m = bytearray(r.randbytes(SERVER_MSG))
        struct.pack_into("<i", m, 0x1BC, r.choice([0, 1, 5, 18, 25]))
        out.append(L.write_input(bytes(m), r.choice([L.PACKET_SIZE, r.randrange(0, 300)]), r.choice([0, 2])))
    return out


CASES = [{"symbol": LOBBY, "ret": "char", "inputs": lobby_inputs()},
         {"symbol": SERVER, "ret": "char", "inputs": server_inputs()}]
