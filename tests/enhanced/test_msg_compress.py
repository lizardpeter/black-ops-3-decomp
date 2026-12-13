"""P0050: MSG_ReadBitsCompress refuses a size below 1 (B0096).

Every differential input (tests/differential/test_msg_compress.py) is run, original and enhanced: for a size below
1 the enhanced build returns -1 without reading or writing anything; everything else is the original's. Then the
attack: in copy mode a size of 0 or -5 makes the original copy (size_t)-1 or more bytes (it faults or the copy model
rejects the length, checked, so the
test stays an attack) while the enhanced build returns -1.
"""
import test_msg_compress as T


def run(env, inp, original):
    return env.call(T.SYM, inp["args"], "int", inp["setup"], T.FAKES, T.OBSERVE, original=original, limit=20_000_000)


def test_differential_inputs(env):
    refused = same = 0
    for inp in T.inputs():
        want, got = run(env, inp, True), run(env, inp, False)
        if inp["args"][1] < 1:
            assert got[0] == -1 and got[1][1] == bytes(T.TO) and got[3] == [], inp["args"][1]
            refused += 1
        else:
            assert (got[0], got[1], got[3], got[2]) == (want[0], want[1], want[3], want[2])
            same += 1
    assert refused >= 5 and same >= 25, (refused, same)


def test_empty_copy_cannot_overrun(env):
    for size in (0, -5):
        inp = T.one(0, bytes(16), size=size)
        try:
            want = run(env, inp, True)
            overran = isinstance(want[0], str)
        except OverflowError:  # the harness's model of the copy can't even take that length
            overran = True
        assert overran, "the original no longer runs the copy past the buffer"
        got = run(env, inp, False)
        assert got[0] == -1 and got[1][1] == bytes(T.TO)
