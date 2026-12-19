"""Hand-written cases for lobby/lobby_serverlist.cpp: LobbyServerList_Insert (141FDF980).

Builds Msg_InfoResponseLobbyServer packets the way the original writes them (tests/differential/lobbymsg.py) and
hands them to LobbyServerList_Insert(controller, from, arg3, LobbyMsg*). The sender (from) is a 16-byte buffer
(first arg buffer, for the enhanced request-window check); the LobbyMsg and packet follow on the heap.
Faked for both runs: Dvar_GetBool (per-dvar answer) and va (records its format string and first vararg string).
Inputs: ui_level_sv/s_runningUILevel off, count 0/1/127/128, platform 0/1/2, main modes 0/1/2, filter -1..2,
duplicate xuid, truncated/corrupted packets, deadline -1/0/100/300/256 (with Sys_Milliseconds 256 through
sys_timeGetTime=0 and sys_timeBase=-256), encode flags 0/1 and controller 0..2.

Mutation check: see the commit adding this file.
"""
import random
import struct

import lobbymsg as L
import syms
from harness import HEAP, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

SYM = "?LobbyServerList_Insert@@YAXHPEBUnetadr_t@@PEAXPEAULobbyMsg@@@Z"
PACKET_AT = HEAP + 0x2000
ENTRY = 0x490
XUID_OFF = 0xB0
MAINMODE_OFF = 0x11C


class _W(L.Writer):
    def glob(self, key, data):
        self._key(0x0B, key)
        self.out += struct.pack("<H", len(data)) + bytes(data)


def response_packet(platform=0, mainmode=0, xuid=0x1234, keys=False, clientcount=0):
    w = _W(keys)
    w.field(L.UCHAR, "platform", platform)
    w.array("lobbies")
    for _ in range(2):
        w.element()
        w.array("lobbies")
        for _ in range(2):
            w.element()
            w.field(5, "valid", 1)
            w.field(L.XUID, "hostxuid", xuid)
            w.field(L.STRING, "hostname", b"host")
            w.field(L.INT, "networkmode", 0)
            w.field(L.INT, "mainmode", mainmode)
            w.glob("secid", bytes(8))
            w.glob("seckey", bytes(16))
            w.glob("addrbuff", bytes(0x25))
            w.field(L.STRING, "ugcName", b"")
            w.field(L.UINT, "ugcVersion", 0)
        w.end()
    w.end()
    w.field(L.XUID, "xuid", xuid)
    w.field(L.STRING, "gamertag", b"server")
    w.field(L.INT, "sessionmode", 0)
    w.field(L.STRING, "mapname", b"mp_x")
    w.field(L.STRING, "gametype", b"tdm")
    w._key(5, "ingame"); w.out += b"\x00"
    w.field(L.UINT, "maxclients", 18)
    w.field(L.UINT, "clientcount", clientcount & 0xFFFFFFFF)
    w.array("clientlist")
    w.end()
    return bytes(w.out)


def make_input(packet, *, dvar=1, running=1, count=0, deadline=300, mode_filter=-1, existing_xuid=None,
               encode_flags=0, controller=0, packet_len=None):
    raw = packet if packet_len is None else packet[:packet_len]
    size = len(raw)
    lobby_msg = bytearray(0x48)
    struct.pack_into("<iiQQiiii", lobby_msg, 0, 0, 1, PACKET_AT, 0, L.PACKET_SIZE, size, 0, 0)
    lobby_msg[0x3C] = encode_flags
    struct.pack_into("<i", lobby_msg, 0x40, L.READ)

    def setup(w):
        L.setup(w)
        w.u64(syms.va("ui_level_sv"), 0x6101)
        w.write(syms.va("s_runningUILevel"), bytes([running]))
        w.u32(syms.va("cl_serverListCount"), count)
        w.u32(syms.va("cl_serverListDeadline"), deadline)
        w.u32(syms.va("cl_serverListMainModeFilter"), mode_filter)
        w.u32(syms.va("sys_timeInitialized"), 1)
        w.u32(syms.va("sys_timeBase"), -256)  # Sys_Milliseconds() = 0 - (-256) = 256
        if existing_xuid is not None:
            w.u64(syms.va("cl_serverListEntries") + XUID_OFF, existing_xuid)

    sender = bytes([192, 168, 1, 20]) + struct.pack("<HHii", 3074, 0, 4, 0)
    fakes = {
        "Dvar_GetBool": lambda mu: ( _record(mu, ("Dvar_GetBool", mu.reg_read(UC_X86_REG_RCX))), dvar)[1],
        "va": _va_fake,
    }
    return {"args": [controller, sender, 0, bytes(lobby_msg), raw + bytes(L.PACKET_SIZE - len(raw))],
            "setup": setup, "fakes": fakes, "deadline": deadline,
            "flags": {"dvar": dvar, "running": running, "count": count}}


def _record(mu, item):
    _MACHINES[id(mu)].observed.append(item)


def _va_fake(mu):
    m = _MACHINES[id(mu)]
    fmt = m.read_cstr(mu.reg_read(UC_X86_REG_RCX))
    arg = m.read_cstr(mu.reg_read(UC_X86_REG_RDX)) if b"%" in fmt else b""
    _MACHINES[id(mu)].observed.append(("va", fmt, arg))
    return 0


def inputs():
    r = random.Random(93)
    out = []
    # gating conditions
    for dvar in (0, 1):
        for running in (0, 1):
            for count in (0, 1, 127, 128, 200):
                out.append(make_input(response_packet(), dvar=dvar, running=running, count=count))
    # platform / mainmode / filter combinations
    for platform in (0, 1, 2):
        for mainmode in (0, 1, 2, 3):
            for mode_filter in (-1, 0, 1, 2):
                out.append(make_input(response_packet(platform=platform, mainmode=mainmode),
                                      mode_filter=mode_filter, count=r.choice([0, 1, 5])))
    # duplicates
    for count in (1, 2, 5):
        for existing in (0x1234, 0x9999):
            out.append(make_input(response_packet(xuid=0x1234), count=count, existing_xuid=existing))
    # deadlines: -1 (no refresh), 0 (expired), 100 (expired), 256 (now), 300 (active)
    for deadline in (-1, 0, 100, 256, 300):
        for platform in (0, 1):
            out.append(make_input(response_packet(platform=platform), deadline=deadline))
    # truncated/corrupted packets: Package fails, count unchanged, entry cleared
    good = response_packet()
    for cut in (0, 1, 3, 7, len(good) // 2, len(good) - 1):
        out.append(make_input(good, packet_len=cut))
    for _ in range(20):
        p = bytearray(good)
        p[r.randrange(len(p))] ^= 1 << r.randrange(8)
        out.append(make_input(bytes(p), encode_flags=r.choice([0, 1]), controller=r.choice([0, 1, 2])))
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs()}]
