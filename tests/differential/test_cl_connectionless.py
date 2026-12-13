"""Hand-written cases for client/cl_main.cpp: CL_ConnectionlessPacket (1413F8DD0).

The arguments are the local client, the sender (16 bytes), the msg_t (0x38) and the packet, one after another on
pages, so the msg_t's data pointer is the packet's known address. The byte-order pointers are set as Swap_Init sets them. t_tlsData (TLS offset 0x2E8) points at a TLSData in the
packet buffer's tail whose CmdArgs (compared after the call) starts empty (nesting -1) with a used argv pool per input; the original's tokenizer runs.
CL_DispatchConnectionlessPacket is faked for both runs: it records the local client, the sender, the msg_t's read
position and every token it sees in the packet buffer's tail (compared with the buffers), and answers per input.
Inputs: the client commands (requeststats, statresponse with arguments, print, error, ...), an empty line, lines
ending in a newline or running to the end of the packet, 1023/1024/1100 characters, 0x92 and '%', a line split
across data and splitData, full argv pools, and a sender on another port. clientConnections points at two
connections in scratch (local client 0's server is the sender; 1's isn't); the original doesn't read it here.

Mutation check: see the commit adding this file.
"""
import random
import struct

import lobbymsg
from harness import HEAP, SCRATCH, TLS_BLOCK
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8

SYM = "?CL_ConnectionlessPacket@@YA_NHUnetadr_t@@PEAUmsg_t@@@Z"
FROM_AT, MSG_AT, DATA_AT = HEAP, HEAP + 0x1000, HEAP + 0x2000
DATA = 0x6000
TAIL = DATA_AT + 0x1800
CONNECTIONS, CONNECTIONS_AT, CONNECTION = 0x1440A9288, SCRATCH, 0x25378  # clientConnections: the server at +0x10
# inside the packet buffer, so the command-argument stack after the call is compared too
TLS_DATA, CMD_ARGS = DATA_AT + 0x1F00, DATA_AT + 0x2000


def _cstr(mu, a, limit=0x800):
    out = b""
    while len(out) < limit:
        c = bytes(mu.mem_read(a + len(out), 1))
        if c == b"\0":
            break
        out += c
    return out


def fake_dispatch(answer):
    def fn(mu):
        lc, frm, msg = mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_RDX), mu.reg_read(UC_X86_REG_R8)
        args = CMD_ARGS
        n, = struct.unpack("<i", bytes(mu.mem_read(args, 4)))
        rec = struct.pack("<Ii", lc, n) + bytes(mu.mem_read(frm, 16)) + bytes(mu.mem_read(msg + 0x24, 4))
        if 0 <= n < 8:
            argc, = struct.unpack("<i", bytes(mu.mem_read(args + 0x64 + 4 * n, 4)))
            argv, = struct.unpack("<Q", bytes(mu.mem_read(args + 0x88 + 8 * n, 8)))
            rec += struct.pack("<i", argc)
            for i in range(max(0, min(argc, 16))):
                p, = struct.unpack("<Q", bytes(mu.mem_read(argv + 8 * i, 8)))
                rec += _cstr(mu, p) + b"\0"
        mu.mem_write(TAIL, rec)
        return answer
    return fn


def one(line, lc=0, answer=1, used=0, cursize=None, split=None, prefix=b"\xff\xff\xff\xff", sender_port=3074):
    data = prefix + line
    size = len(data) if cursize is None else cursize
    split_at, split_size = (0, 0) if split is None else (DATA_AT + 0x1000, len(split))
    msg = struct.pack("<iiQQiiiii", 0, 1, DATA_AT, split_at, 0x1000, size, split_size, 0x33, 2) + bytes(12)
    buf = bytearray(DATA)
    buf[:len(data)] = data
    if split is not None:
        buf[0x1000:0x1000 + len(split)] = split
    # the TLSData and its CmdArgs live in the buffer (the buffer is copied in after the setup runs)
    struct.pack_into("<Q", buf, TLS_DATA - DATA_AT + 0x18, CMD_ARGS)
    struct.pack_into("<i", buf, CMD_ARGS - DATA_AT, -1)
    struct.pack_into("<i", buf, CMD_ARGS - DATA_AT + 0x30E8, used)
    frm = bytes([10, 0, 0, 7]) + struct.pack("<HHii", sender_port, 0, 3, 0)
    servers = [bytes([10, 0, 0, 7]) + struct.pack("<HHii", 3074, 0, 3, 0),   # local client 0: the sender's server
               bytes([10, 0, 0, 8]) + struct.pack("<HHii", 3074, 0, 3, 0)]   # local client 1: another one

    def setup(w):
        lobbymsg.setup(w)  # the byte-order pointers Swap_Init sets (MSG_ReadLong calls through them)
        w.u64(TLS_BLOCK + 0x2E8, TLS_DATA)
        w.u64(CONNECTIONS, CONNECTIONS_AT)
        for i, server in enumerate(servers):
            w.write(CONNECTIONS_AT + i * CONNECTION + 0x10, server)
    return {"args": [lc, frm, msg, bytes(buf)], "setup": setup, "line": line,
            "from_server": lc == 0 and sender_port == 3074,
            "fakes": {"CL_DispatchConnectionlessPacket": fake_dispatch(answer)}}


def inputs():
    r = random.Random(97)
    out = []
    for line in (b"requeststats\0", b"statresponse 12 34\0", b"statresponse\n", b"print hello there\0",
                 b"error EXE_BAD\0", b"disconnect\0", b"loadingnewmap mp_x gametype\0", b"fastrestart\0",
                 b"echo \"quoted words\" x\0", b"\0", b"\n", b"connectResponse 5\0", b"RA 12\0"):
        for lc in (0, 1):
            out.append(one(line, lc=lc, answer=r.choice([0, 1])))
    out.append(one(b"say it\x92s 50% done\0"))
    out.append(one(b"no terminator at all"))
    for n in (1022, 1023, 1024, 1100):
        out.append(one(b"print " + b"x" * (n - 6) + b"\0"))
    out.append(one(b"requeststats", cursize=4 + 6, split=b"tats\0"))
    out.append(one(b"", cursize=4, split=b"statresponse 1 2\n"))
    out.append(one(b"print a\0", cursize=2))
    for line in (b"requeststats\0", b"STATRESPONSE 1 2\0", b"print x\0"):
        out.append(one(line, sender_port=3075))
    for used in (0, 0x100, 0x1FF, 0x200):
        out.append(one(b"statresponse 1 2 3 4 5\0", used=used))
    return out


CASES = [{"symbol": SYM, "ret": "char", "inputs": inputs()}]
