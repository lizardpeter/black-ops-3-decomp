"""P0035: Msg_JoinParty::Package never stores a member past members[18] (B0077).

Runs every differential input (tests/differential/test_lobby_hostmsg.py) through the original and the enhanced copy:
- member count 0..18: the enhanced result is the original's, byte for byte (message, LobbyMsg, packet, return);
  where the original fails the message, the enhanced copy fails it too, storing only what the original stored (a
  broken list ends at its first bad marker, P0036);
- any other count: false, the LobbyMsg marked overflowed, no member stored (members[] and everything after the
  message unchanged), and when writing, no member written to the packet;
- the attack itself: counts of 19..1000 with as many elements, keyed and not. The original stores over the
  fields after the list (19, 20) and past the message (21 and up) on these (checked here too, so the test stays an attack); the enhanced copy stores nothing past it.
"""
import random
import struct

import lobbymsg as L
import test_lobby_hostmsg as T

MEMBERS, MEMBERS_END, STRUCT_END = 0x20, 0x260, 0x2B8


def count_of(inp):
    message, lm = inp["args"][0], inp["args"][1]
    if struct.unpack_from("<i", lm, 0x40)[0] == L.WRITE:
        return struct.unpack_from("<i", message, 0x18)[0]
    return None  # read: known after the call


def check(env, inp):
    want = env.call(T.JOIN, inp["args"], "char", inp["setup"], original=True)
    got = env.call(T.JOIN, inp["args"], "char", inp["setup"])
    assert not isinstance(got[0], str), got[0]
    if isinstance(want[0], str):
        return "original faulted"
    package = struct.unpack_from("<i", inp["args"][1], 0x40)[0]
    count = count_of(inp)
    if count is None:
        count = struct.unpack_from("<i", got[1][0], 0x18)[0]  # what the enhanced copy read
    in_range = 0 <= count <= 18
    if package == 0 or (in_range and want[0] == 1):
        assert got[:2] == want[:2], (count, got[0], want[0])
        return "same"
    if in_range:  # the original fails it too; with P0036 a broken list ends sooner: a subset of its stores
        assert got[0] == 0 and struct.unpack_from("<i", got[1][1], 0)[0] == 1
        before = inp["args"][0]
        assert all(g == b or g == w for g, b, w in zip(got[1][0], before, want[1][0]))
        return "same"
    message, lobbymsg, packet = got[1]
    assert got[0] == 0, got[0]
    assert struct.unpack_from("<i", lobbymsg, 0)[0] == 1
    before = inp["args"][0]
    assert message[MEMBERS:MEMBERS_END] == before[MEMBERS:MEMBERS_END]
    assert message[MEMBERS_END:0x264] == before[MEMBERS_END:0x264]  # splitscreen comes after the list
    assert message[STRUCT_END:] == before[STRUCT_END:]
    if package == L.WRITE:
        # it stops at the count, before the list: what it wrote is the start of what the original wrote, and the
        # original went on (the array start at least)
        written = struct.unpack_from("<i", lobbymsg, 0x1C)[0]
        original_written = struct.unpack_from("<i", want[1][1], 0x1C)[0]
        assert packet[:written] == want[1][2][:written] and packet[written:] == bytes(len(packet) - written)
        assert written < original_written or want[1][1][0] == 1, (written, original_written)
    return "rejected"


def test_matches_original_or_rejects(env):
    seen = {"same": 0, "rejected": 0, "original faulted": 0}
    for inp in T.CASES[0]["inputs"]:
        seen[check(env, inp)] += 1
    assert seen["same"] > 200 and seen["rejected"] > 30, seen


def test_oversized_party_stores_nothing_past_members(env):
    r = random.Random(35)
    for count in (19, 20, 32, 64, 100, 1000):
        for keys in (False, True):
            inp = L.read_input(T.MESSAGE, T.join_packet(r, keys, count), 2 if keys else 0)
            want = env.call(T.JOIN, inp["args"], "char", inp["setup"], original=True)
            got = env.call(T.JOIN, inp["args"], "char", inp["setup"])
            # the original's 19th member lands on the fields after the list (playlistid...), later ones past the
            # message: checked so the test stays an attack
            assert want[1][0][0x264:0x280] != got[1][0][0x264:0x280], "the original no longer overflows here"
            assert count < 21 or want[1][0][STRUCT_END:] != inp["args"][0][STRUCT_END:]
            assert got[0] == 0 and got[1][0][MEMBERS:MEMBERS_END] == bytes(MEMBERS_END - MEMBERS)
            assert got[1][0][STRUCT_END:] == bytes(T.MESSAGE - STRUCT_END)


def test_full_party_still_joins(env):
    r = random.Random(18)
    for count in (0, 1, 17, 18):
        inp = L.read_input(T.MESSAGE, T.join_packet(r, False, count))
        got = env.call(T.JOIN, inp["args"], "char", inp["setup"])
        assert got[0] == 1, count
        assert struct.unpack_from("<i", got[1][0], 0x18)[0] == count
        assert got[1][0][MEMBERS + 0x20 * count:MEMBERS_END] == bytes(MEMBERS_END - MEMBERS - 0x20 * count)
