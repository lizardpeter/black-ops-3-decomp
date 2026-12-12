"""Hand-written cases for lobby/msg/lobby_msg.cpp: LobbyMsg_HandleIM (an instant message's lobby message).

The message is written as the original writes one (tests/differential/lobbymsg.py, no keys: PrepReadMsg clears
encodeFlags): msgtype (UCHAR) and msgname (STRING), then an info request (nonce) or an info response (nonce,
uiscreen, nattype and a two-element "lobbies" array of InfoResponseLobby, written as tests/differential/
test_lobby_host.py writes them). Each input sets s_infoProbe (active, nonce, probedXuid, actionId) and msgInit.

Faked and observed: MSG_Init (that it is called), va (formats %Ix), LobbyDebug_MsgRecv (controller, sender text, type,
"IM"), sub_141FE0A80 (the reply to a request: controller, sender, nonce), LobbyJoin_JoinFailure (action, reason) and
LobbyJoinSource_IMInfoResponse (its action id; the lobbies pointer is on the stack, so the result is compared
instead: the probe's result fields are exe globals and every write to them is compared).

Inputs: requests with and without a nonce, responses with the probe active or not, the nonce right, off by one or
random, either lobby valid or neither, the sender the probed player or not, truncated and corrupted packets, lengths
shorter and longer than the packet, other message types and broken headers.

Mutation check: see the commit adding this file.
"""
import random
import struct

import lobbymsg as L
import test_lobby_host as H

SYM = "?LobbyMsg_HandleIM@@YA_NH_KPEAEH@Z"
PROBE, MSG_INIT = 0x14BFD5D10, 0x1590B0990
VA_OUT = 0x5F0000
PACKET = 0x2000


def fake_va(mu):
    from unicorn.x86_const import UC_X86_REG_RDX
    mu.mem_write(VA_OUT, b"%x\0" % mu.reg_read(UC_X86_REG_RDX))
    return VA_OUT


FAKES = {"va": fake_va, "MSG_Init": lambda mu: None, "LobbyDebug_MsgRecv": lambda mu: None,
         "sub_141FE0A80": lambda mu: None, "LobbyJoin_JoinFailure": lambda mu: None,
         "LobbyJoinSource_IMInfoResponse": lambda mu: None}
OBSERVE = {"MSG_Init": "", "LobbyDebug_MsgRecv": "isis", "sub_141FE0A80": "iqi", "LobbyJoin_JoinFailure": "ii",
           "LobbyJoinSource_IMInfoResponse": "i"}


def header(w, msgtype, name=b"msg"):
    w.field(L.UCHAR, None, msgtype)
    w.field(L.STRING, None, name)


def request(nonce=None, msgtype=0):
    w = H._W(False)
    header(w, msgtype, b"infoRequest")
    if nonce is not None:
        w.field(L.UINT, None, nonce)
    return bytes(w.out)


def response(r, nonce, valid=(True, True), msgtype=1):
    w = H._W(False)
    header(w, msgtype, b"infoResponse")
    w.field(L.UINT, None, nonce)
    w.field(L.INT, None, r.choice([0, 1, 5, -1]))
    w.field(L.UCHAR, None, r.choice([0, 1, 2, 3]))
    w.array(None)
    for v in valid:
        w.element()
        H.write_info_lobby(w, r, v)
    w.end()
    return bytes(w.out)


def make_setup(active, nonce, probed, action=7, msg_init=1):
    def setup(w):
        L.setup(w)
        w.write(PROBE, bytes([1 if active else 0]) + bytes(3))
        w.u32(PROBE + 4, nonce & 0xFFFFFFFF)
        w.u64(PROBE + 8, probed)
        w.u32(PROBE + 0x10, action)
        w.u32(MSG_INIT, msg_init)
    return setup


def one(packet, length=None, controller=0, sender=0x1100001DEADBEEF, active=True, nonce=3, probed=0x1100001DEADBEEF,
        msg_init=1):
    data = bytes(packet)[:PACKET]
    return {"args": [controller, sender, data + bytes(PACKET - len(data)), len(data) if length is None else length],
            "setup": make_setup(active, nonce, probed, msg_init=msg_init)}


def inputs():
    r = random.Random(89)
    out = []
    probed, other = 0x1100001DEADBEEF, 0x1100001CAFEF00D
    for nonce in (0, 1, 0xFFFFFFFF, r.getrandbits(32)):
        out.append(one(request(nonce), controller=r.choice([0, 1, 3])))
    out.append(one(request(None)))
    out.append(one(request(5), msg_init=0))
    for active in (True, False):
        for probe_nonce, resp_nonce in ((3, 3), (3, 4), (0, 0), (9, r.getrandbits(32))):
            for valid in ((True, True), (True, False), (False, True), (False, False)):
                for sender in (probed, other):
                    out.append(one(response(r, resp_nonce, valid), sender=sender, active=active, nonce=probe_nonce,
                                   probed=probed))
    for _ in range(40):
        pkt = bytearray(response(r, 3, (r.random() < 0.7, r.random() < 0.7)))
        cut = r.randrange(1, len(pkt))
        if r.random() < 0.5:
            pkt = pkt[:cut]
        else:
            pkt[cut] = r.getrandbits(8)
        out.append(one(pkt, sender=r.choice([probed, other])))
    for length in (0, 1, 2, 5):
        out.append(one(response(r, 3), length=length))
    out.append(one(response(r, 3), length=PACKET))
    for t in (2, 3, 0x7F, 0xFF):
        out.append(one(response(r, 3, msgtype=t)))
    out.append(one(bytes([L.UINT]) + bytes(8)))
    out.append(one(bytes([L.UCHAR, 1, L.INT]) + bytes(8)))
    return out


CASES = [{"symbol": SYM, "ret": "char", "inputs": inputs(), "fakes": FAKES, "observe": OBSERVE}]
