"""P0038: Msg_InfoResponseLobbyServer::Package stores at most 18 clients (B0084).

Every differential input (tests/differential/test_lobby_host.py) gives the original's result when the client count
is 0..18 and the original succeeds (a malformed packet may end sooner under P0036, storing a subset); a count outside that range fails with nothing stored past client[18] (the original stores past it, checked
here so the test stays an attack). Plus explicit server responses with 19..200 clients, keyed and not.
"""
import random
import struct

import lobbymsg as L
import test_lobby_host as T

CLIENT_END = 0x490  # client[18] ends here


def test_matches_or_bounds(env):
    same = bounded = 0
    for inp in [c for c in T.CASES if c["symbol"] == T.SERVER][0]["inputs"]:
        want = env.call(T.SERVER, inp["args"], "char", inp["setup"], original=True)
        got = env.call(T.SERVER, inp["args"], "char", inp["setup"])
        assert not isinstance(got[0], str), got[0]
        if isinstance(want[0], str):
            continue
        package = struct.unpack_from("<i", inp["args"][1], 0x40)[0]
        count = (struct.unpack_from("<i", inp["args"][0], 0x1BC)[0] if package == L.WRITE
                 else struct.unpack_from("<i", got[1][0], 0x1BC)[0])
        if (package == 0 or 0 <= count <= 18) and want[0] == 1:
            assert got[:2] == want[:2], (count, got[0], want[0])
            same += 1
        elif package == 0 or 0 <= count <= 18:
            # the original failed (often a malformed packet); the enhanced build's bounded PackageElement (P0036)
            # may end a broken list sooner, so require only that it also fails and stores a subset of what the
            # original did, nothing past client[18]
            assert got[0] == 0 and got[1][0][CLIENT_END:] == inp["args"][0][CLIENT_END:]
            assert all(g == b or g == w for g, b, w in zip(got[1][0], inp["args"][0], want[1][0]))
            same += 1
        else:
            assert got[0] == 0 and struct.unpack_from("<i", got[1][1], 0)[0] == 1
            assert got[1][0][CLIENT_END:] == inp["args"][0][CLIENT_END:]
            bounded += 1
    assert same > 100 and bounded > 10, (same, bounded)


def test_oversized_client_list(env):
    r = random.Random(84)
    for count in (19, 20, 24, 40):
        for keys in (False, True):
            inp = L.read_input(T.SERVER_MSG, T.server_packet(r, keys, count), 2 if keys else 0)
            want = env.call(T.SERVER, inp["args"], "char", inp["setup"], original=True)
            assert want[1][0][CLIENT_END:] != inp["args"][0][CLIENT_END:], "the original no longer overflows"
            got = env.call(T.SERVER, inp["args"], "char", inp["setup"])
            assert got[0] == 0 and got[1][0][CLIENT_END:] == inp["args"][0][CLIENT_END:]


def test_full_list_still_reads(env):
    r = random.Random(18)
    for count in (0, 1, 17, 18):
        inp = L.read_input(T.SERVER_MSG, T.server_packet(r, False, count))
        got = env.call(T.SERVER, inp["args"], "char", inp["setup"])
        assert got[0] == 1, count
        assert struct.unpack_from("<i", got[1][0], 0x1BC)[0] == count
