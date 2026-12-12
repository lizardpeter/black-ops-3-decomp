"""Hand-written cases for demonware/dw_instant.cpp: dwInstantDispatchMessage (1414F6710).

The message is the only buffer argument, so it is at HEAP; its page tail (TAIL) is where the fakes record what
they were given, so the record is compared with the buffers. Faked for both runs:

- LiveInvites_JoinMessageAction ('f'): records the msg_t's readcount, cursize and overflowed; returns 1.
- LobbyMsg_HandleIM ('h'): records the length it is given and the first min(length, 0x800) bytes of its buffer.
- the relay setup ('m'): sub_1414F6630 returns a fixed relay; parsePeerAddr fills its result from the data;
  bdAddr's copy constructor copies; dwMessageRelaySendTo records the peer it is given, its string and its size;
  the bdString/bdDataReader/bdInetAddr constructors and destructor do nothing and are observed.
- Cmd_ExecuteSingleCommandInternal ('e') is observed with its text; MSG_ReadString and MSG_ReadData are the
  original's. MSG_Init is observed (msgInit is set or not per input).

Inputs: every type byte 'c'..'x' and a few others, with and without the '1' mark, sizes 0..3; controllers 0..3 and
-1; sender 0 and not for 'e', with clientGameStates mapping the controller to client 0, 1 or nothing; 'h' bodies
of 0, 1, 0x7FF, 0x800, 0x801 and 0xC00 bytes (past 0x800 the handler is given the whole length: B0092); 'm' bodies
of 0x73, 0x74 and 0x75 bytes.

Mutation check: see the commit adding this file.
"""
import random
import struct

from harness import HEAP
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RAX

SYM = "?dwInstantDispatchMessage@@YA_N_KIPEAXI@Z"
HANDLE_IM = "?LobbyMsg_HandleIM@@YA_NH_KPEAEH@Z"
BUF = 0x2000
TAIL = HEAP + 0x1400
RELAY = 0x5E0000
GAME_STATES, MSG_INIT = 0x148DEE250, 0x1590B0990


def _rec(mu, off, data):
    mu.mem_write(TAIL + off, bytes(data))


def fake_join(mu):
    m = mu.reg_read(UC_X86_REG_R8)
    # cursize, readcount, overflowed
    _rec(mu, 0x000, bytes(mu.mem_read(m + 0x1C, 4)) + bytes(mu.mem_read(m + 0x24, 4)) + bytes(mu.mem_read(m, 4)))
    return 1


def fake_handle_im(mu):
    buf, n = mu.reg_read(UC_X86_REG_R8), mu.reg_read(UC_X86_REG_R9) & 0xFFFFFFFF
    k = min(n if n < 0x80000000 else 0, 0x800)
    _rec(mu, 0x010, struct.pack("<I", n) + bytes(mu.mem_read(buf, k)))
    return 1


def fake_parse_peer(mu):
    out, data, n = mu.reg_read(UC_X86_REG_RDX), mu.reg_read(UC_X86_REG_R8), mu.reg_read(UC_X86_REG_R9) & 0xFFFFFFFF
    body = bytes(mu.mem_read(data, n))
    mu.mem_write(out, (body + bytes(0xA8))[:0xA8])
    return out


def fake_addr_copy(mu):
    dst, src = mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX)
    mu.mem_write(dst, bytes(mu.mem_read(src, 0x88)))
    return dst


def fake_send_to(mu):
    peer, text, n = mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX), mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF
    _rec(mu, 0x900, bytes(mu.mem_read(peer, 0xA8)) + bytes(mu.mem_read(text, 17)) + struct.pack("<I", n))


FAKES = {"LiveInvites_JoinMessageAction": fake_join, HANDLE_IM: fake_handle_im, "sub_1414F6630": lambda mu: RELAY,
         "?parsePeerAddr@bdMessageRelayImpl@@QEAA?AUbdMessageRelayPeer@@PEBXI@Z": fake_parse_peer,
         "??0bdAddr@@QEAA@AEBV0@@Z": fake_addr_copy, "dwMessageRelaySendTo": fake_send_to,
         "??0bdString@@QEAA@XZ": lambda mu: None, "??1bdString@@QEAA@XZ": lambda mu: None,
         "??0bdDataReader@@QEAA@PEBXI@Z": lambda mu: None, "??1bdInetAddr@@QEAA@XZ": lambda mu: None,
         "Cmd_ExecuteSingleCommandInternal": lambda mu: None, "MSG_Init": lambda mu: None}
OBSERVE = {"MSG_Init": "", "Cmd_ExecuteSingleCommandInternal": "iisib", "LiveInvites_JoinMessageAction": "qi",
           HANDLE_IM: "iq", "sub_1414F6630": "", "??0bdString@@QEAA@XZ": "", "??1bdString@@QEAA@XZ": "",
           "??0bdDataReader@@QEAA@PEBXI@Z": "", "??1bdInetAddr@@QEAA@XZ": "", "dwMessageRelaySendTo": ""}


def make_setup(states=((0, 0), (1, 1)), msg_init=1):
    def setup(w):
        for i, (client, controller) in enumerate(states):
            w.u32(GAME_STATES + i * 0x24 + 4, client & 0xFFFFFFFF)
            w.u32(GAME_STATES + i * 0x24 + 8, controller & 0xFFFFFFFF)
        w.u32(MSG_INIT, msg_init)
    return setup


def one(message, sender=0x1100001DEADBEEF, controller=0, size=None, states=((0, 0), (1, 1)), msg_init=1):
    data = bytes(message)[:0x1400]
    return {"args": [sender, controller, data + bytes(BUF - len(data)), len(data) if size is None else size],
            "setup": make_setup(states, msg_init)}


def inputs():
    r = random.Random(92)
    out = []
    for t in list(range(0x63, 0x79)) + [0x00, 0x31, 0x45, 0xFF]:
        out.append(one(b"1" + bytes([t]) + r.randbytes(16)))
        out.append(one(b"0" + bytes([t]) + r.randbytes(16)))
    for body in (b"", b"1", b"1h", b"2"):
        out.append(one(body))
    out.append(one(b"1t", size=1))  # a type byte just past the message is not read
    out.append(one(b"1h" + bytes(8), size=1))
    for controller in (0, 1, 2, 3, 0xFFFFFFFF):
        out.append(one(b"1t", controller=controller))
        out.append(one(b"1h" + r.randbytes(20), controller=controller))
    out.append(one(b"1t", msg_init=0))
    for sender in (0, 1, 0x1100001DEADBEEF):
        for states in (((0, 0), (1, 1)), ((5, 2), (6, 0)), ((3, 9), (4, 9))):
            for controller in (0, 1, 2):
                out.append(one(b"1equit\0", sender=sender, controller=controller, states=states))
    out.append(one(b"1e" + b"x" * 300 + b"\0", sender=0))
    out.append(one(b"1e", sender=0))
    for n in (0, 1, 0x7FF, 0x800, 0x801, 0xC00):
        out.append(one(b"1h" + r.randbytes(n), sender=r.getrandbits(64)))
    out.append(one(b"1h" + r.randbytes(0x100), size=0x40))
    for n in (0x73, 0x74, 0x75):
        out.append(one(b"1m" + r.randbytes(n)))
    out.append(one(b"1f" + r.randbytes(100), sender=r.getrandbits(64), controller=1))
    out.append(one(b"1f"))
    return out


CASES = [{"symbol": SYM, "ret": "char", "inputs": inputs(), "fakes": FAKES, "observe": OBSERVE}]
