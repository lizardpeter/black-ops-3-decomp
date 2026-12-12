"""P0040: Msg_LobbyStateGame::Package bounds the vote list to 216 (B0082) and the settings size to 0x5C00 (B0083).

Every differential input (tests/differential/test_lobby_stategame.py) gives the original's result when the vote count
is <=216 and settings size <=0x5C00 and the original succeeds; otherwise the enhanced build rejects it with nothing
written past the struct (the original overflows past it, checked here). Plus explicit over-limit vote counts and
settings sizes.
"""
import random
import struct

import lobbymsg as L
import test_lobby_stategame as T

END = T.STRUCT_END  # 0xCEDC


def over_limit(inp, got):
    package = struct.unpack_from("<i", inp["args"][1], 0x40)[0]
    p = inp["args"][0] if package == L.WRITE else got[1][0]
    mode = struct.unpack_from("<i", p, 0x14)[0]
    vc = struct.unpack_from("<I", p, 0x5454)[0]
    ss = struct.unpack_from("<i", p, 0x72D8)[0]
    return (mode in (1, 3) and vc > 216) or (mode == 1 and ss > 0x5C00)


def test_matches_or_bounds(env):
    same = bounded = 0
    for inp in T.CASES[0]["inputs"]:
        want = env.call(T.GAME, inp["args"], "char", inp["setup"], original=True)
        got = env.call(T.GAME, inp["args"], "char", inp["setup"])
        assert not isinstance(got[0], str), got[0]
        if isinstance(want[0], str):
            continue
        if not over_limit(inp, got):
            if want[0] == 1:
                assert got[:2] == want[:2]
            else:
                assert got[1][0][END:] == inp["args"][0][END:]  # no overflow past the struct
            same += 1
        else:
            assert got[0] == 0 and struct.unpack_from("<i", got[1][1], 0)[0] == 1
            assert got[1][0][END:] == inp["args"][0][END:]  # sentinel past struct untouched
            bounded += 1
    assert same > 40 and bounded > 3, (same, bounded)


def test_oversized_votes_and_settings(env):
    r = random.Random(82)
    cases = [("votes1", T.make_struct(r, 1, 1, votecount=1000)),
             ("votes3", T.make_struct(r, 3, 1, votecount=1000)),
             ("settings", T.make_struct(r, 1, 1, votecount=1, settingssize=0x6000))]
    for name, s in cases:
        pkt = T.write_packet(s)
        inp = T.read_input(pkt)
        want = env.call(T.GAME, inp["args"], "char", inp["setup"], original=True)
        assert want[1][0][END:] != inp["args"][0][END:], ("original no longer overflows", name)
        got = env.call(T.GAME, inp["args"], "char", inp["setup"])
        assert got[0] == 0 and got[1][0][END:] == inp["args"][0][END:], name


def test_in_range_still_reads(env):
    r = random.Random(7)
    for mode in (1, 3):
        pkt = T.write_packet(T.make_struct(r, mode, 1, votecount=216, settingssize=(0x5C00 if mode == 1 else 0)))
        inp = T.read_input(pkt)
        got = env.call(T.GAME, inp["args"], "char", inp["setup"])
        assert got[0] == 1, mode
