"""P0048: Sys_GetPacket keeps data + maxsize at the end of the buffer (B0095).

Every differential input (tests/differential/test_win_net.py) is run, original and enhanced: everything is the
original's except the msg_t's maxsize, one less wherever the data pointer moved past the first byte. Then the burst
1414916E0 reads, one msg_t reused for every packet: the original's recvfrom buffers end further and further past
the real buffer (checked, so the test stays an attack); the enhanced build's never do.
"""
import random
import struct

import test_win_net as T

BUF_END = T.BUF_AT + 0x800


def run(env, inp, original):
    fakes = {**{"sub_142246240": T.fake_checksum}, **inp["fakes"]}
    return env.call(T.SYM, inp["args"], "char", inp["setup"], fakes, None, original=original)


def msg_fields(result):
    data, maxsize = struct.unpack_from("<Q", result[1][1], 8)[0], struct.unpack_from("<i", result[1][1], 0x18)[0]
    return data, maxsize


def test_differential_inputs(env):
    moved = 0
    for inp in T.inputs():
        want, got = run(env, inp, True), run(env, inp, False)
        (wd, wm), (gd, gm) = msg_fields(want), msg_fields(got)
        assert gd == wd
        if wd == T.BUF_AT + 1:
            assert gm == wm - 1
            moved += 1
        else:
            assert gm == wm
        w1, g1 = bytearray(want[1][1]), bytearray(got[1][1])
        w1[0x18:0x1C] = g1[0x18:0x1C] = bytes(4)
        assert (got[0], got[1][0], bytes(g1), got[1][2], got[3], got[2]) == \
               (want[0], want[1][0], bytes(w1), want[1][2], want[3], want[2])
    assert moved >= 20, moved


def burst(env, original, count=12):
    """Packets read one after another through one msg_t, as 1414916E0 does; the furthest end handed to recvfrom."""
    r = random.Random(96)
    inp = T.one()
    furthest = 0
    for _ in range(count):
        data, maxsize = struct.unpack_from("<Q", inp["args"][1], 8)[0], struct.unpack_from("<i", inp["args"][1], 0x18)[0]
        furthest = max(furthest, data + maxsize)
        nxt = T.one(recvfrom=[(T.packet(r, maxsize - 1), T.SRC)])
        nxt["args"][1] = inp["args"][1]
        result = run(env, nxt, original)
        assert result[0] == 1
        inp = {**nxt, "args": [nxt["args"][0], result[1][1], nxt["args"][2]]}
    return furthest


def test_burst_stays_in_the_buffer(env):
    assert burst(env, True) > BUF_END, "the original no longer runs past its buffer"
    assert burst(env, False) <= BUF_END
