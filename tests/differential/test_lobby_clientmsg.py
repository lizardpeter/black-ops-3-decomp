"""Hand-written cases for lobby/client/lobby_clientmsg.cpp: Msg_LobbyHostHeartbeat::Package, reading and writing.

Reading: heartbeats as the original writes them (tests/differential/lobbymsg.py), keyed and not, with 0 to 18
nominees and more (B0079: the message buffer is 0x300 bytes, so nominees past the 18th land in compared memory),
then truncated, with bytes changed, or a type byte replaced. A list that loses its end marker never ends in the
original (B0078): those inputs run out of instructions in the original and are skipped, so the cases keep the end
marker or cut the packet before the list. Writing: nominee lists with empty XUIDs at every position and past 18
filled entries, into packets with and without room.

Mutation check: see the commit adding this file.
"""
import random
import struct

import lobbymsg as L

HEARTBEAT = "?Package@Msg_LobbyHostHeartbeat@@QEAA_NPEAULobbyMsg@@@Z"
MESSAGE = 0x300  # Msg_LobbyHostHeartbeat is 0xA0; the rest catches stores past it


def heartbeat_fields(r, keys):
    w = L.Writer(keys)
    w.field(L.INT, "heartbeatnum", r.randrange(-2**31, 2**31))
    w.field(L.INT, "lobbytype", r.choice([0, 1, -1]))
    w.field(L.INT, "lasthosttimems", r.randrange(-2**31, 2**31))
    return w


def heartbeat_packet(r, keys, nominees, end=True):
    w = heartbeat_fields(r, keys)
    w.array("nomineelist")
    for _ in range(nominees):
        w.element()
        w.field(L.XUID, "xuid", r.getrandbits(64) | 1)
    if end:
        w.end()
    return bytes(w.out)


def read_inputs():
    r = random.Random(79)
    out = []
    for nominees in (0, 1, 2, 9, 17, 18, 19, 20, 24, 40, 70):
        for keys in (False, True):
            out.append(L.read_input(MESSAGE, heartbeat_packet(r, keys, nominees), 2 if keys else 0))
    for _ in range(150):
        keys = r.random() < 0.3
        packet = bytearray(heartbeat_packet(r, keys, r.choice([0, 3, 18, 19, 30])))
        how = r.randrange(3)
        list_at = packet.index(L.ARRAY)
        if how == 0:  # cut before the list (a cut inside it is the B0078 hang)
            packet = packet[:r.randrange(list_at + 1)]
        elif how == 1:  # a byte changed before the list
            packet[r.randrange(list_at)] = r.getrandbits(8)
        else:  # a nominee's type byte replaced: the read fails, the list still ends
            at = [i for i in range(list_at, len(packet) - 1) if packet[i] == L.XUID and packet[i - 1] == L.ELEMENT]
            if at:
                packet[r.choice(at)] = r.choice([0, 1, 5, 7, 8])
        out.append(L.read_input(MESSAGE, packet, 2 if keys else 0))
    return out


def write_inputs():
    r = random.Random(790)
    out = []
    for _ in range(80):
        m = bytearray(r.randbytes(MESSAGE))
        for i in range(0x10, MESSAGE, 8):
            if r.random() < 0.08:
                struct.pack_into("<Q", m, i, 0)
        out.append(L.write_input(bytes(m), r.choice([L.PACKET_SIZE, L.PACKET_SIZE, r.randrange(0, 200)]),
                                 r.choice([0, 2, 3])))
    return out


CASES = [{"symbol": HEARTBEAT, "ret": "char", "inputs": read_inputs() + write_inputs()}]
