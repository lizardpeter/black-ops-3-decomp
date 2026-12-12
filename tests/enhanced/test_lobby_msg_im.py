"""P0045: an info response completes the probe only when it comes from the probed player (B0091).

LobbyMsg_HandleIM is run, original and enhanced, on every differential input (tests/differential/test_lobby_msg.py).
Where the original completes or fails the probe (LobbyJoinSource_IMInfoResponse or LobbyJoin_JoinFailure) for a
response from someone other than s_infoProbe.probedXuid, the enhanced build does neither and leaves the probe alone;
everything else, the return value, the calls and every global write, is the original's.
"""
import random

import test_lobby_msg as T

JOIN_SOURCE, JOIN_FAILURE = 0x141FE65C0, 0x141FE4040
PROBED, OTHER = 0x1100001DEADBEEF, 0x1100001CAFEF00D


def run(env, inp, original):
    return env.call(T.SYM, inp["args"], "char", inp["setup"], T.FAKES, T.OBSERVE, original=original)


def completes(result):
    return any(o[0] in (JOIN_SOURCE, JOIN_FAILURE) for o in result[3])


def probe_writes(result):
    return {a: v for a, v in dict(result[2]).items() if T.PROBE <= a < T.PROBE + 0xA8}


def test_differential_inputs(env):
    dropped = same = 0
    for inp in T.inputs():
        want, got = run(env, inp, True), run(env, inp, False)
        sender = inp["args"][1]
        if sender != PROBED and completes(want):
            assert not completes(got), "a response from another player completed the probe"
            assert probe_writes(got) == {}, probe_writes(got)
            assert got[0] == want[0]
            dropped += 1
        else:
            assert (got[0], got[3], got[2]) == (want[0], want[3], want[2])
            same += 1
    assert dropped >= 8 and same > 80, (dropped, same)


def test_someone_else_cannot_answer_the_probe(env):
    r = random.Random(91)
    spoof = T.one(T.response(r, 3, (True, False)), sender=OTHER, nonce=3, probed=PROBED)
    assert completes(run(env, spoof, True)), "the original no longer takes another player's answer"
    got = run(env, spoof, False)
    assert not completes(got) and probe_writes(got) == {}


def test_probed_player_still_answers(env):
    r = random.Random(92)
    real = T.one(T.response(r, 3, (True, True)), sender=PROBED, nonce=3, probed=PROBED)
    want, got = run(env, real, True), run(env, real, False)
    assert completes(want)
    assert (got[0], got[3], got[2]) == (want[0], want[3], want[2])
