"""Hand-written cases for server/sv_client.cpp: SV_ReceiveTransferData (1423155E0).

Four buffers go on the heap in this order: the 16-byte sender address, the msg_t (0x38), the packet, and the
client record (0xE5040 bytes, big enough for every offset the function touches). The msg_t's data points at the
packet; the per-client block bits, the object pointer at +0x5590 (+0x250 -> a second object) and +0x55C8 are
filled in per input. sv_playerStateTable points at the client record so its +0x16CA0 store is compared.

Faked for both runs (recording the arguments and client-relative offsets):
- sub_142324340 (find client): records the address copy and qport; returns the client record or null.
- sub_14234F850 (stats unpacker): records session mode, buffer offset, block count and the two stack output
  offsets; returns accepted or failed (per input). The output buffers are left as the client record had them.
- SV_DropClient: records client offset, reason bytes and the two flags; optionally sets +0xE0B78 (dropFlag=1)
  so both sides of the check after the call are exercised.
- sub_14277C6B0, Dvar_GetBool (returns dvar; records the dvar pointer), sub_14277DA30, sub_141FB1B80 (returns
  modeValue), sub_14277DC20, sub_1416A5160, sub_141FD8C60, va (records format and the two numbers; returns a
  readable mapped pointer) and NET_OutOfBandPrint (records netsrc, the 16-byte address and the text bytes).
MSG_ReadShort and MSG_ReadData are the original's; lobbymsg.setup sets the byte-order function pointers.

Inputs: packet lengths 0..8 and longer, zero block count, every block-index boundary (0x3E, 0x3F, 0x40, 0x7D,
0x7E, 0x7F, 0x80, 0xFF), counts 1..0x41 and 0x7F/0x80/0xFF, all-bits-set early return, partial masks before the
block and before the response (both <0x40 and >=0x40), complete transfers accepted, failed and followed by
dropFlag 0 or 1, the object and no-object(+0x5590 null, +0x250 null, entnum 0 and 1), and message readcount /
cursize / split fields.

Mutation check: see the commit adding this file.
"""
import random
import struct

import lobbymsg
import syms
from harness import HEAP, SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RSP

SYM = "?SV_ReceiveTransferData@@YAXPEBUnetadr_t@@PEAUmsg_t@@@Z"
FROM_AT = HEAP
MSG_AT = HEAP + 0x1000
PACKET_AT = HEAP + 0x2000
CLIENT_LEN = 0xE5040
OFF_BITS0, OFF_BITS1 = 0xE0B68, 0xE0B70
OBJ_OFF, SUB_OFF = 0x100, 0x800

SERVERS = (
    "sub_142324340", "sub_14234F850", "SV_DropClient", "sub_14277C6B0", "Dvar_GetBool", "sub_14277DA30",
    "sub_141FB1B80", "sub_14277DC20", "sub_1416A5160", "sub_141FD8C60", "va", "NET_OutOfBandPrint",
)


def arg(mu, i):
    if i < 4:
        return mu.reg_read((UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)[i])
    return struct.unpack("<Q", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RSP) + 8 + 8 * i, 8)))[0]


def rec(mu, item):
    m = _MACHINES[id(mu)]
    m.observed.append(item)
    return m


def make_fakes(c):
    client_at = c["client_at"]

    def finder(mu):
        m = _MACHINES[id(mu)]
        qport = mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF
        addr = bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RCX), 16))
        m.observed.append(("sub_142324340", addr, qport))
        return client_at if c["found"] else 0

    def unpacker(mu):
        session = mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF
        buf = mu.reg_read(UC_X86_REG_RDX) - client_at
        count = mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF
        out1 = arg(mu, 4) - client_at
        out2 = arg(mu, 5) - client_at
        rec(mu, ("sub_14234F850", session, buf, count, out1, out2))
        return 1 if c["accepted"] else 0

    def drop(mu):
        m = _MACHINES[id(mu)]
        client = mu.reg_read(UC_X86_REG_RCX)
        reason = m.read_cstr(mu.reg_read(UC_X86_REG_RDX))
        a3 = mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF
        a4 = mu.reg_read(UC_X86_REG_R9) & 0xFFFFFFFF
        rec(mu, ("SV_DropClient", client - client_at, reason, a3, a4))
        if c["drop_flag"]:
            mu.mem_write(client + 0xE0B78, struct.pack("<i", c["drop_flag"]))

    def dvar(mu):
        rec(mu, ("Dvar_GetBool", mu.reg_read(UC_X86_REG_RCX)))
        return c["dvar"]

    def w6b0(mu):
        rec(mu, ("sub_14277C6B0", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                 mu.reg_read(UC_X86_REG_RDX) - client_at))

    def wda30(mu):
        rec(mu, ("sub_14277DA30", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                 mu.reg_read(UC_X86_REG_RDX) - client_at, mu.reg_read(UC_X86_REG_R8) - client_at))

    def b1b80(mu):
        rec(mu, ("sub_141FB1B80", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                 mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF))
        return c["mode_value"]

    def dc20(mu):
        rec(mu, ("sub_14277DC20", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                 mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_R8) - client_at,
                 mu.reg_read(UC_X86_REG_R9) - client_at, arg(mu, 4) - client_at))

    def a5160(mu):
        rec(mu, ("sub_1416A5160", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                 mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_R8) - client_at))

    def d8c60(mu):
        rec(mu, ("sub_141FD8C60", mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) - client_at))

    def va(mu):
        m = _MACHINES[id(mu)]
        rec(mu, ("va", m.read_cstr(mu.reg_read(UC_X86_REG_RCX)), mu.reg_read(UC_X86_REG_RDX),
                 mu.reg_read(UC_X86_REG_R8)))
        return 0x142F66988  # the format string itself: mapped and readable in both runs

    def oob(mu):
        m = _MACHINES[id(mu)]
        rec(mu, ("NET_OutOfBandPrint", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                 bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 16)),
                 m.read_cstr(mu.reg_read(UC_X86_REG_R8))))

    return {
        "sub_142324340": finder, "sub_14234F850": unpacker, "SV_DropClient": drop, "sub_14277C6B0": w6b0,
        "Dvar_GetBool": dvar, "sub_14277DA30": wda30, "sub_141FB1B80": b1b80, "sub_14277DC20": dc20,
        "sub_1416A5160": a5160, "sub_141FD8C60": d8c60, "va": va, "NET_OutOfBandPrint": oob,
    }


def one(packet, *, found=True, accepted=True, drop_flag=0, dvar=1, state=0, bits0=0, bits1=0, mode_value=2,
        object_kind="none", entnum=0, qport=0x1234, readcount=0, cursize=None, split_size=0, split_data=None,
        transfer_time=0x12345678, dvar_ptr=0x5A5A5A5A, msg_overflow=0, old_55e0=0):
    if cursize is None:
        cursize = len(packet)
    raw = packet
    client_len = CLIENT_LEN
    client_at = PACKET_AT + lobbymsg.page(len(raw) + 16)
    client = bytearray(client_len)
    struct.pack_into("<Q", client, OFF_BITS0, bits0 & 0xFFFFFFFFFFFFFFFF)
    struct.pack_into("<Q", client, OFF_BITS1, bits1 & 0xFFFFFFFFFFFFFFFF)
    struct.pack_into("<i", client, 0x55E0, old_55e0)
    struct.pack_into("<Q", client, 0x55C8, 0x1111222233334444)
    if object_kind != "none":
        struct.pack_into("<i", client, OBJ_OFF, entnum)
        if object_kind in ("full", "sub"):
            struct.pack_into("<Q", client, OBJ_OFF + 0x250, client_at + SUB_OFF)
        if object_kind == "full":
            struct.pack_into("<Q", client, SUB_OFF + 0x2B0, 0x8877665544332211)
            client[SUB_OFF + 0x2A8:SUB_OFF + 0x2B0] = b"ABCDEFGH"
    msg = struct.pack("<iiQQ8i", msg_overflow, 1, PACKET_AT, 0, len(raw), cursize, split_size, readcount,
                      0, 0, 0, 0)
    sender = bytes([10, 20, 30, 40]) + struct.pack("<HHii", 3074, 0, 4, 3)

    def setup(w):
        lobbymsg.setup(w)
        w.u32(syms.va("com_sessionModeState"), state)
        w.u32(syms.va("sv_transferTime"), transfer_time)
        w.u64(syms.va("sv_transferDvar"), dvar_ptr)
        w.u64(syms.va("sv_playerStateTable"), client_at)

    inp = {"args": [sender, msg, raw, bytes(client)], "setup": setup, "fakes": make_fakes(
        {"client_at": client_at, "found": found, "accepted": accepted, "drop_flag": drop_flag, "dvar": dvar,
         "mode_value": mode_value})}
    inp["case"] = locals()
    return inp


def pkt(qport, index, count, body=b"", pad=0):
    return struct.pack("<h", qport) + bytes([index, count]) + bytes(body) + bytes(pad)


def inputs():
    r = random.Random(95)
    out = []
    # message shorter than qport / index / count
    for n in range(0, 9):
        out.append(one(bytes(range(n)), bits0=r.getrandbits(64), state=r.randrange(0, 0x40000)))
    # found/not found
    out.append(one(pkt(7, 0, 1, b"abc"), found=False))
    out.append(one(pkt(-3, 0, 1, b"abc"), qport=-3))
    out.append(one(b"", found=False))
    # zero count
    for idx in (0, 0x3F, 0x7E, 0x7F):
        out.append(one(pkt(5, idx, 0, b"x")))
    # all bits set -> early return
    for count, bits0, bits1, idx in ((1, 1, 0, 0), (8, 0xFF, 0, 0x7E), (0x40, (1 << 64) - 1, 0, 0),
                                     (0x41, (1 << 64) - 1, 1, 0), (0x80, (1 << 64) - 1, (1 << 64) - 1, 0)):
        out.append(one(pkt(1, idx, count, b"", 0), bits0=bits0, bits1=bits1))
    # index boundaries, missing bit 0
    for idx in (0, 1, 0x3E, 0x3F, 0x40, 0x7D, 0x7E, 0x7F, 0x80, 0xFF):
        out.append(one(pkt(0x7FFF, idx, 0x7F, bytes(range(16)), pad=64), bits0=(1 << 64) - 1, bits1=0))
        out.append(one(pkt(2, idx, 1, b"hello", pad=8)))
    # partial masks and responses
    for count in (1, 2, 3, 7, 0x3F, 0x40, 0x41):
        for bits0, bits1 in ((0, 0), (1, 0), (0x8000000000000000, 0), (0x5555555555555555, 0),
                             ((1 << 64) - 1, 0x5555555555555555), ((1 << 64) - 1, 3)):
            out.append(one(pkt(9, 0x40, count, b"data", pad=32), bits0=bits0, bits1=bits1))
    # complete transfers: accepted, failed, dropFlag 0/1; objects present, partial and absent
    for count, bits0, bits1, idx in ((1, 0, 0, 0), (2, 1, 0, 1), (0x40, (1 << 64) - 2, 0, 0),
                                     (0x41, (1 << 64) - 1, 0, 0x40), (0x7F, (1 << 64) - 1, (1 << 62) - 1, 0x7E),
                                     (0x7E, (1 << 64) - 1, (1 << 61) - 1, 0x7D),
                                     (0x7F, (1 << 64) - 1, (1 << 62) - 1, 0x7D)):
        for accepted, drop_flag in ((True, 0), (False, 0), (False, 1), (False, 7)):
            for state in (0, 1, 2, 3, 7, 0x4000, 0x12345, 0xFFFFFFFF):
                c = one(pkt(0x55, idx, count, bytes([idx]) * 24, pad=0x500), bits0=bits0, bits1=bits1,
                        accepted=accepted, drop_flag=drop_flag, state=state, dvar=r.choice([0, 1]),
                        mode_value=r.choice([0, 2, 0x77]))
                out.append(c)
        for object_kind in ("none", "obj", "sub", "full"):
            for entnum in (0, 1, 3):
                out.append(one(pkt(0x66, idx, count, b"z" * 8), bits0=bits0, bits1=bits1,
                                object_kind=object_kind, entnum=entnum))
    # short bodies that MSG_ReadData fills with 0xFF; long body clamps at the buffer end; readcount/split fields
    out.append(one(pkt(1, 0x7E, 0x7F, b"", 0), bits0=(1 << 64) - 1, bits1=(1 << 63) - 1, cursize=4))
    out.append(one(pkt(1, 0, 1, b"", 0x1000), readcount=0))
    out.append(one(pkt(1, 0, 1, b"", 0), readcount=4))
    out.append(one(pkt(1, 0, 1, b"", 0), readcount=10))
    out.append(one(pkt(1, 0, 1, b"ab"), msg_overflow=1))
    out.append(one(pkt(1, 0, 1, b"ab", 0x200), old_55e0=-1, transfer_time=-2))
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs()}]
