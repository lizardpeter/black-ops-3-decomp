"""P0058: a completed stats transfer whose block count does not fit the 0x25800-byte buffer is refused (B0090).

SV_ReceiveTransferData is run, original and enhanced, on every differential input
(tests/differential/test_sv_client.py). When a completed transfer's count * 0x4C0 would exceed 0x25800 (the only
reachable case is count 127: 127 * 0x4C0 = 0x25B40), the enhanced build does not call sub_14234F850 and takes
the same bad-stats path as a failed unpack (EXE_BAD_STATS drop); everything else is the original's exactly.
The attack case keeps the original calling the unpacker with count 127, and the count-126 case still calls it.
"""
import test_sv_client as T


def run(env, inp, original):
    return env.call(T.SYM, inp["args"], "void", inp["setup"], inp["fakes"], None, original=original)


def has_call(result, name):
    return any(c[0] == name for c in result[3])


def test_differential_inputs(env):
    refused = same = 0
    for inp in T.inputs():
        c = inp["case"]
        want, got = run(env, inp, True), run(env, inp, False)
        if not isinstance(want[0], str) and has_call(want, "sub_14234F850"):
            count = next(x[3] for x in want[3] if x[0] == "sub_14234F850")
            if count * 0x4C0 > 0x25800:
                assert not has_call(got, "sub_14234F850"), ("enhanced still calls the unpacker", count)
                assert has_call(got, "SV_DropClient"), count
                assert any(x[0] == "SV_DropClient" and x[2] == b"EXE_BAD_STATS" for x in got[3])
                # +0xE0B78 is 0 unless the fake drop set it; bits are reset unless it continued processing
                assert got[0] is None
                refused += 1
                continue
        assert (got[0], got[1], got[2], got[3]) == (want[0], want[1], want[2], want[3]), (
            c.get("accepted"), c.get("drop_flag"), c.get("state"))
        same += 1
    assert refused >= 4 and same >= 350, (refused, same)


def test_count_127_is_refused_before_the_unpacker(env):
    # 126 blocks fit (126 * 0x4C0 = 0x25680); the last block is complete after index 125.
    good = T.one(T.pkt(0x11, 0x7D, 0x7E, b"x" * 8), bits0=(1 << 64) - 1, bits1=(1 << 61) - 1)
    want = run(env, good, True)
    got = run(env, good, False)
    assert has_call(want, "sub_14234F850") and has_call(got, "sub_14234F850")
    assert next(x[3] for x in got[3] if x[0] == "sub_14234F850") == 0x7E

    # 127 blocks do not fit in 0x25800: the original decompresses 0x25B40 bytes from its 0x25800 copy.
    attack = T.one(T.pkt(0x12, 0x7E, 0x7F, b"y" * 8), bits0=(1 << 64) - 1, bits1=(1 << 62) - 1)
    want = run(env, attack, True)
    assert has_call(want, "sub_14234F850")
    assert next(x[3] for x in want[3] if x[0] == "sub_14234F850") == 0x7F
    got = run(env, attack, False)
    assert not has_call(got, "sub_14234F850")
    assert any(x[0] == "SV_DropClient" and x[2] == b"EXE_BAD_STATS" for x in got[3])
    assert any(x[0] == "NET_OutOfBandPrint" for x in got[3])  # the drop resets and answers 0 0
    client = got[1][3]
    assert bytes(client[0xE0B68:0xE0B70]) == b"\xff" * 8


def test_drop_that_continues_still_skips_the_unpacker(env):
    # The fake drop sets +0xE0B78 = 1, the original's continue-processing branch after a failed unpack.
    attack = T.one(T.pkt(0x13, 0x7E, 0x7F, b"z" * 8), bits0=(1 << 64) - 1, bits1=(1 << 62) - 1, drop_flag=1)
    want = run(env, attack, True)
    got = run(env, attack, False)
    assert has_call(want, "sub_14234F850")
    assert not has_call(got, "sub_14234F850")
    assert any(x[0] == "SV_DropClient" and x[2] == b"EXE_BAD_STATS" for x in got[3])
    assert any(x[0] == "sub_14277C6B0" for x in got[3])
