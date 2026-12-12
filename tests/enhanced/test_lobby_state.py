"""P0039: Msg_LobbyState::Package stores at most 18 clients (B0080) and 18 nominees (B0081).

Every differential input (tests/differential/test_lobby_state.py) gives the original's result when the client count
is 0..18 and the original succeeds; a count outside that range fails with nothing stored past client[18] (the
original stores past it, checked here so the test stays an attack). Plus explicit lobby states with 19..27 clients.
"""
import random
import struct

import lobbymsg as L
import test_lobby_state as T

CLIENT_END = 0x5288  # client[18] ends here (migrateBits follows)


def test_matches_or_bounds(env):
    same = bounded = 0
    for inp in T.CASES[0]["inputs"]:
        want = env.call(T.STATE, inp["args"], "char", inp["setup"], original=True)
        got = env.call(T.STATE, inp["args"], "char", inp["setup"])
        assert not isinstance(got[0], str), got[0]
        if isinstance(want[0], str):
            # the original hangs on this packet (B0078); the enhanced build (P0036 PackageElement) must not
            assert got[0] in (0, 1)
            continue
        package = struct.unpack_from("<i", inp["args"][1], 0x40)[0]
        count = (struct.unpack_from("<i", inp["args"][0], 0x60)[0] if package == L.WRITE
                 else struct.unpack_from("<i", got[1][0], 0x60)[0])
        if (package == 0 or 0 <= count <= 18) and want[0] == 1:
            assert got[:2] == want[:2], (count, got[0], want[0])
            same += 1
        elif package == 0 or 0 <= count <= 18:
            # the original failed (a malformed packet); with P0036 the enhanced build may end a broken list cleanly
            # and succeed, or fail too. Either way the invariant is no overflow past client[18] (sentinel untouched).
            assert got[1][0][0x53C8:] == inp["args"][0][0x53C8:]
            same += 1
        else:
            assert got[0] == 0 and struct.unpack_from("<i", got[1][1], 0)[0] == 1
            assert got[1][0][0x53C8:] == inp["args"][0][0x53C8:]  # sentinel region untouched
            bounded += 1
    assert same > 60 and bounded > 3, (same, bounded)


def test_oversized_client_list(env):
    r = random.Random(80)
    for count in (19, 20, 24, 27):
        pkt = T.write_packet(T.make_struct(r, count, 0))
        assert pkt is not None
        inp = T.read_input(pkt)
        want = env.call(T.STATE, inp["args"], "char", inp["setup"], original=True)
        if isinstance(want[0], str):
            continue
        assert want[1][0][0x53C8:] != inp["args"][0][0x53C8:], ("the original no longer overflows", count)
        got = env.call(T.STATE, inp["args"], "char", inp["setup"])
        assert got[0] == 0 and got[1][0][0x53C8:] == inp["args"][0][0x53C8:]


def test_full_list_still_reads(env):
    r = random.Random(18)
    for count in (0, 1, 17, 18):
        pkt = T.write_packet(T.make_struct(r, count, min(count, 4)))
        inp = T.read_input(pkt)
        got = env.call(T.STATE, inp["args"], "char", inp["setup"])
        assert got[0] == 1, count
        assert struct.unpack_from("<i", got[1][0], 0x60)[0] == count
