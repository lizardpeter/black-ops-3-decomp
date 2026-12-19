"""P0066: the compressed length of a server message must fit in the message (B0097).

CL_ParseServerMessage is run, original and enhanced, on every differential input
(tests/differential/test_cl_parse.py). A compressed length below 1 or above the bytes left after the 16-bit
length is refused with the original's Com_Error_ message and the message marked overflowed, without calling
MSG_ReadBitsCompress or writing cl_serverMessageBuffer; everything else is the original's exactly. The attack
case keeps the original reading past the message buffer (it copies 0xFF heap bytes into the decompressed
buffer and advances readcount past cursize) while the enhanced build stops at the length check.
"""
import struct

import test_cl_parse as T


def run(env, inp, original):
    return env.call(T.SYM, inp["args"], "void", inp["setup"], inp["fakes"], None, original=original)


def compressed_length(inp):
    raw = inp["args"][2]
    msg = inp["args"][1]
    clen = struct.unpack_from("<h", raw, 0)[0]
    cursize = struct.unpack_from("<i", msg, 0x1C)[0]
    return clen, cursize - 2


def is_bad_length(clen, remaining):
    return clen < 1 or clen > remaining


def test_differential_inputs(env):
    refused = same = 0
    for inp in T.inputs():
        clen, remaining = compressed_length(inp)
        want, got = run(env, inp, True), run(env, inp, False)
        if is_bad_length(clen, remaining):
            assert not isinstance(got[0], str), ("enhanced faulted", clen, remaining, got[0])
            msg_buf = got[1][0]
            assert struct.unpack_from("<i", msg_buf, 0)[0] == 1          # overflowed
            assert struct.unpack_from("<i", msg_buf, 0x20)[0] == 0       # splitSize
            assert struct.unpack_from("<i", msg_buf, 0x1C)[0] == 2       # cursize = readcount after short
            assert struct.unpack_from("<i", msg_buf, 0x24)[0] == 2       # readcount
            assert got[1][1:] == want[1][1:]                             # raw and connections untouched
            assert not any(0x15A39B930 <= k < 0x15A39B930 + 0x10000 for k in got[2])
            assert ("Com_Error_", b"", 0, 2, b"Compressed msg overflow in CL_ParseServerMessage") in got[3]
            assert not any(c[0] in ("CL_ParseGamestate", "CL_ParseSnapshot", "sub_141FD17E0") for c in got[3])
            refused += 1
        else:
            assert (got[0], got[1], got[2], got[3]) == (want[0], want[1], want[2], want[3]), (clen, remaining)
            same += 1
    assert refused >= 2 and same >= 150, (refused, same)


def test_overlong_length_cannot_read_past_the_message(env):
    # compressed length 0x100, but only 4 bytes after the short: the original copies 0xFF heap bytes into
    # cl_serverMessageBuffer (an out-of-bounds read) and advances readcount past the message end.
    inp = T.one(0, b"\x0e", comp_len=0x100, cursize=6)
    want = run(env, inp, True)
    assert 0x15A39B930 in want[2], "the original no longer reads past the message"
    msg_buf = want[1][0]
    assert struct.unpack_from("<i", msg_buf, 0x24)[0] == 0x102
    got = run(env, inp, False)
    assert 0x15A39B930 not in got[2]
    assert struct.unpack_from("<i", got[1][0], 0)[0] == 1
    assert struct.unpack_from("<i", got[1][0], 0x1C)[0] == 2
    assert ("Com_Error_", b"", 0, 2, b"Compressed msg overflow in CL_ParseServerMessage") in got[3]


def test_zero_and_negative_lengths_are_refused_cleanly(env):
    for clen in (0, -1, -5, -0x8000):
        inp = T.one(0, b"", comp_len=clen)
        got = run(env, inp, False)
        assert not isinstance(got[0], str), (clen, got[0])
        assert struct.unpack_from("<i", got[1][0], 0)[0] == 1
        assert not any(0x15A39B930 <= k < 0x15A39B930 + 0x10000 for k in got[2])
        assert ("Com_Error_", b"", 0, 2, b"Compressed msg overflow in CL_ParseServerMessage") in got[3]
