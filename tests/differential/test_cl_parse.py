"""Hand-written cases for client/cl_parse.cpp: CL_ParseServerMessage (141415E70).

The message is a msg_t over a raw buffer at HEAP+0x1000 (raw bytes passed as an argument), followed by the
clientConnections record buffer (the global pointer is pointed at it; CL_ParseServerMessage writes configstrings
into it). The local decompressed message lives in the original's cl_serverMessageBuffer (0x15A39B930).

Faked for both runs (observed with their arguments and the message state they are handed):
- MSG_Init (msgInit is set or not per input),
- Dvar_GetBool (returns 0 or 1 per input; its argument pointer is recorded),
- CL_ParseGamestate (command 1), CL_ParseSnapshot (0x0C), sub_141FD17E0 (trailing block when >=0x10 raw bytes
  remain), which record the local/top-level msg_t fields and return,
- Com_Error_ (records file, line, code and the format string; the two string literals compare as strings).
The message read helpers (MSG_ReadShort, MSG_ReadLong, MSG_ReadBitsCompress, sub_142224AA0) are the original's.

Inputs: empty/end-only messages, gamestate and snapshot commands separated by zero bytes, configstrings with
indices below/above the previous maximum and with short, 1024-byte, longer, escaped (0x92, %) and empty strings,
local clients 0 and 1, trailing blocks from 15 to 16 bytes, compressed lengths of 0, 1, shorter and longer than the
bytes provided, an over-0x10000 remaining length (Com_Error_), ui_level_sv / s_runningUILevel / Sys_Milliseconds
initialization combinations, unknown commands, and messages ending inside a zero run or mid-command.

Mutation check: see the commit adding this file.
"""
import random
import struct

import lobbymsg
import syms
from harness import HEAP, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9

SYM = "?CL_ParseServerMessage@@YAXHPEAUmsg_t@@@Z"
RAW_AT = HEAP + 0x1000
CONNECTION = 0x25378
MAX_FIELD = 0x4544
DATA_FIELD = 0x454C


def msg_state(mu, p):
    b = bytes(mu.mem_read(p, 0x38))
    overflowed, read_only = struct.unpack_from("<ii", b, 0)
    data, split_data = struct.unpack_from("<QQ", b, 8)
    rest = struct.unpack_from("<8i", b, 0x18)
    return (overflowed, read_only, data, split_data) + rest


def rec(mu, item):
    _MACHINES[id(mu)].observed.append(item)


def make_fakes(dvar_value):
    def dvar(mu):
        rec(mu, ("Dvar_GetBool", mu.reg_read(UC_X86_REG_RCX)))
        return dvar_value

    def com_error(mu):
        m = _MACHINES[id(mu)]
        file_ = m.read_cstr(mu.reg_read(UC_X86_REG_RCX))
        line = mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF
        code = mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF
        fmt = m.read_cstr(mu.reg_read(UC_X86_REG_R9))
        rec(mu, ("Com_Error_", file_, line, code, fmt))

    def gamestate(mu):
        rec(mu, ("CL_ParseGamestate", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                 msg_state(mu, mu.reg_read(UC_X86_REG_RDX))))

    def snapshot(mu):
        rec(mu, ("CL_ParseSnapshot", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                 msg_state(mu, mu.reg_read(UC_X86_REG_RDX))))

    def tail(mu):
        rec(mu, ("sub_141FD17E0", msg_state(mu, mu.reg_read(UC_X86_REG_RCX))))
        return 0

    return {
        "MSG_Init": lambda mu: rec(mu, ("MSG_Init",)),
        "Dvar_GetBool": dvar,
        "Com_Error_": com_error,
        "?CL_ParseGamestate@@YAXHPEAUmsg_t@@@Z": gamestate,
        "CL_ParseSnapshot": snapshot,
        "sub_141FD17E0": tail,
    }


def configstring(index, text, c=syms):
    return b"\x0a" + struct.pack("<I", index) + text + b"\x0e"


def one(lc, expanded, extra=b"", cursize=None, maxsize=None, msg_init=1, dvar=0, running=0, time_init=1,
        time_base=0x100, old_max=0, comp_len=None, readcount=0, raw_override=None):
    compressed_len = (1 + len(expanded)) if comp_len is None else comp_len
    if raw_override is not None:
        raw = raw_override
    else:
        raw = struct.pack("<h", compressed_len) + b"\x00" + expanded + extra
    size = len(raw) if cursize is None else cursize
    conns_len = CONNECTION * (lc + 1)
    conns = bytearray(conns_len)
    struct.pack_into("<i", conns, lc * CONNECTION + MAX_FIELD, old_max)
    conns_at = RAW_AT + lobbymsg.page(len(raw) + 16)
    msg = struct.pack("<iiQQ8i", 0, 1, RAW_AT, 0, len(raw) if maxsize is None else maxsize, size, 0, readcount,
                      0, 0, 0, 0)

    def setup(w):
        lobbymsg.setup(w)
        w.u64(syms.va("clientConnections"), conns_at)
        w.u64(syms.va("ui_level_sv"), 0)
        w.write(syms.va("s_runningUILevel"), bytes([running]))
        w.u32(syms.va("sys_timeInitialized"), time_init)
        w.u32(syms.va("sys_timeBase"), time_base)
        w.u32(syms.va("msgInit"), msg_init)

    inp = {"args": [lc, msg, raw, bytes(conns)], "setup": setup, "fakes": make_fakes(dvar)}
    inp["conns_at"] = conns_at
    inp["lc"] = lc
    return inp


def inputs():
    r = random.Random(96)
    out = []
    for lc in (0, 1):
        out.append(one(lc, b"\x0e", dvar=r.choice([0, 1]), running=r.choice([0, 1]), time_init=r.choice([0, 1])))
        out.append(one(lc, b"\x01\x0e", extra=bytes(15), dvar=1, running=1))
        out.append(one(lc, b"\x0c\x0e", extra=bytes(16), dvar=0, running=0, time_init=0))
        out.append(one(lc, b"\x01\x00\x0c\x00\x00\x0e"))
        out.append(one(lc, b"\x00\x00\x00\x01\x0c\x0e"))
        out.append(one(lc, b"\x7f\x0e"))  # unknown command ends as overflow
        out.append(one(lc, b"\x01\x00\x00\x00\x00\x0e"))
        out.append(one(lc, b"\x00\x00\x00"))  # no end marker
        # configstrings: short, empty, escaped, 1023/1024/1025-char content, indices below and above the maximum
        for old_max, index in ((0, 0), (0, 1), (0, 0x7f), (0, 0x80), (5, 5), (5, 6), (0, 0xFFFFFFFF), (0x7f, 0x80)):
            for text in (b"", b"hello", b"it\x92s 50%", b"x" * 31, b"y" * 1023, b"z" * 1024, b"w" * 1025):
                out.append(one(lc, configstring(index, text), old_max=old_max))
        for idx in (0, 1, 126, 127, 128, 200):
            out.append(one(lc, configstring(idx, b"name%d" % idx) + configstring(idx, b"second")))
        # configstring missing its terminator, then end: the bounded read consumes the 0x0e as data
        out.append(one(lc, b"\x0a" + struct.pack("<I", 1) + b"abc" + b"\x00"))
        # compressed length shorter and longer than the bytes provided (B0097: longer reads past the buffer)
        out.append(one(0, b"", comp_len=1))
        out.append(one(0, b"\x0e", comp_len=1))
        out.append(one(0, b"\x0e", comp_len=2))
        out.append(one(0, b"\x0e", comp_len=20, cursize=6))
        out.append(one(0, b"\x0e", comp_len=0x100, cursize=6))
        out.append(one(0, b"", comp_len=1, cursize=4))
        # remaining bytes after the compressed block: 15 no call, 16 call
        for n in (0, 1, 15, 16, 17):
            out.append(one(0, b"\x0e", extra=bytes(n)))
            out.append(one(0, b"\x01\x0e", extra=bytes(n)))
        # more than 0x10000 remaining: Com_Error_ "Compressed msg overflow"
        for cursize in (0x10003, 0x10004, 0x20000):
            out.append(one(0, b"\x0e", cursize=cursize))
        # split fields of the local message do not exist here; top-level msg already overflowed/read at start
        out.append(one(0, b"\x0e", readcount=0))
        out.append(one(0, b"\x0e", msg_init=0))
        # 0x0e inside a run of zeros, and only a zero byte
        out.append(one(0, b"\x00\x00\x0e\x00"))
        out.append(one(0, b"\x00"))
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs()}]
