"""Hand-written cases for lobby/host/lobby_hostmsg.cpp: Msg_JoinParty::Package, reading and writing.

Reading: join requests built the way the original writes them (tests/differential/lobbymsg.py), with and without
keys, with member counts from 0 to 18 and past it (the overflow of B0077: the message buffer is 0x900 bytes, so the
members a count above 18 stores past members[] land in compared memory), element lists shorter and longer than the
count, negative counts, and then truncated at every kind of boundary, with bytes changed, or with a wrong type
byte. Every field the parser stores, the LobbyMsg's read position, overflow flag and encodeFlags, and the return
value are compared. Writing: random messages (member counts again from 0 past 18) into packets of different
capacities, with and without keys, so the overflow paths of every field writer are reached.

Mutation check: see the commit adding this file.
"""
import random
import struct

import lobbymsg as L

JOIN = "?Package@Msg_JoinParty@@QEAA_NPEAULobbyMsg@@@Z"
MESSAGE = 0x900  # Msg_JoinParty is 0x2B8; the rest catches stores past it


def join_packet(r, keys, count, elements=None, end=True):
    """A join request with memberCount `count` and `elements` list elements (default: count)."""
    w = L.Writer(keys)
    for key in ("targetlobby", "sourcelobby", "jointype"):
        w.field(L.INT, key, r.choice([0, 1, -1, r.randrange(-5, 5)]))
    w.field(L.XUID, "probedxuid", r.getrandbits(64))
    for key in ("playlistid", "playlistver", "ffotdver"):
        w.field(L.INT, key, r.randrange(-2**31, 2**31))
    w.field(L.SHORT, "networkmode", r.choice([0, 1, 2, -1]))
    w.field(L.UINT, "netchecksum", r.getrandbits(32))
    for key in ("protocol", "changelist", "pingband"):
        w.field(L.INT, key, r.randrange(-2**31, 2**31))
    w.field(L.UINT, "dlcbits", r.getrandbits(32))
    w.field(L.UINT64, "joinnonce", r.getrandbits(64))
    for _ in range(3):
        w.field(L.UCHAR, "chunk", r.getrandbits(8))
    w.field(L.UCHAR, "isStarterPack", r.choice([0, 1]))
    w.field(L.STRING, "password", bytes(r.randrange(0x21, 0x7F) for _ in range(r.choice([0, 4, 31, 40]))))
    w.field(L.INT, "membercount", count)
    w.array("members")
    for _ in range(count if elements is None else elements):
        w.element()
        w.field(L.XUID, "xuid", r.getrandbits(64))
        w.field(L.UINT64, "lobbyid", r.getrandbits(64))
        w.field(L.FLOAT, "skillrating", r.uniform(-50, 50))
        w.field(L.FLOAT, "skillvariance", r.uniform(0, 10))
        w.field(L.UINT, "pprobation", r.getrandbits(32))
        w.field(L.UINT, "aprobation", r.getrandbits(32))
    if end:
        w.end()
    w.field(L.INT, "splitscreen", r.choice([0, 1, 2]))
    return bytes(w.out)


def read_inputs():
    r = random.Random(53)
    out = []
    counts = [0, 1, 2, 5, 17, 18, 19, 20, 24, 30, 40]
    for count in counts:
        for keys in (False, True):
            enc = 2 if keys else 0
            out.append(L.read_input(MESSAGE, join_packet(r, keys, count), enc))
            # fewer and more elements than the count, and a list with no end marker
            out.append(L.read_input(MESSAGE, join_packet(r, keys, count, max(0, count - r.randrange(1, 4))), enc))
            out.append(L.read_input(MESSAGE, join_packet(r, keys, count, count + r.randrange(1, 4)), enc))
            out.append(L.read_input(MESSAGE, join_packet(r, keys, count, end=False), enc))
    for count in (-1, -2**31, 2**31 - 1):
        out.append(L.read_input(MESSAGE, join_packet(r, False, count, 2), 0))
    # a key the reader doesn't expect, and keys read without bit 1 set (and the reverse)
    out.append(L.read_input(MESSAGE, join_packet(r, True, 3), 0))
    out.append(L.read_input(MESSAGE, join_packet(r, False, 3), 2))
    bad_key = join_packet(r, True, 2).replace(b"membercount\0", b"membercounu\0")
    out.append(L.read_input(MESSAGE, bad_key, 2))
    for _ in range(180):
        keys = r.random() < 0.3
        packet = bytearray(join_packet(r, keys, r.choice(counts)))
        how = r.randrange(4)
        if how == 0:
            packet = packet[:r.randrange(len(packet) + 1)]  # truncated anywhere
        elif how == 1:
            for _ in range(r.randrange(1, 4)):
                packet[r.randrange(len(packet))] = r.getrandbits(8)
        elif how == 2:  # a type byte replaced
            at = [i for i, b in enumerate(packet) if b in (0, 1, 2, 5, 7, 8, 9, 10, 12, 13, 14)]
            packet[r.choice(at)] = r.choice([0, 1, 2, 3, 5, 7, 8, 9, 10, 12, 13, 14, 0x40])
        else:  # a split packet: the read starts partway, or the capacity is smaller than the data
            out.append(L.read_input(MESSAGE, packet, 2 if keys else 0, maxsize=r.randrange(len(packet) + 1)))
            continue
        out.append(L.read_input(MESSAGE, packet, 2 if keys else 0))
    out.append(L.read_input(MESSAGE, b""))
    out.append(L.read_input(MESSAGE, bytes(r.getrandbits(8) for _ in range(300))))
    return out


def random_message(r, count):
    m = bytearray(r.randbytes(MESSAGE))
    struct.pack_into("<i", m, 0x18, count)
    for i in range(0x20, MESSAGE, 0x20):  # sensible floats, so the compare isn't about NaN payloads
        struct.pack_into("<ff", m, i + 0x10, r.uniform(-50, 50), r.uniform(0, 10))
    m[0x291:0x2B1] = bytes(r.randrange(1, 0x7F) for _ in range(31)) + b"\0"
    return bytes(m)


def write_inputs():
    r = random.Random(530)
    out = []
    for count in (0, 1, 3, 18, 19, 25, -1):
        for enc in (0, 2):
            out.append(L.write_input(random_message(r, count), L.PACKET_SIZE, enc))
    for _ in range(60):  # too small a packet: every field writer's overflow path
        out.append(L.write_input(random_message(r, r.randrange(0, 20)), r.randrange(0, 400), r.choice([0, 2, 3])))
    # no package type: nothing is read or written
    none = {"args": [random_message(r, 3), L.lobbymsg(MESSAGE, 0, 0, L.PACKET_SIZE), bytes(L.PACKET_SIZE)],
            "setup": L.setup}
    return out + [none]


CASES = [{"symbol": JOIN, "ret": "char", "inputs": read_inputs() + write_inputs()}]
