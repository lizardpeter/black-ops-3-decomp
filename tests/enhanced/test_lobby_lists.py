"""P0036 and P0037: lobby message lists end on a broken packet (B0078), and a host heartbeat stores at most 18
nominees (B0079).

P0036, LobbyMsgRW_PackageElement: every differential input (tests/differential/test_lobby_msgrw.py) gives the
original's result, except reading a byte that is neither 0x0D nor 0x0E (or reading at the end of the packet): there
the original says another element follows, and the enhanced copy returns false with the same overflowed LobbyMsg.

P0037, Msg_LobbyHostHeartbeat::Package: heartbeats with 0..18 nominees, and every write, are the original's; 19 and
more fail with nothing stored past the message (the original stores them past it, checked here so the test stays an
attack). Where the original fails a heartbeat, so does the enhanced copy, storing only what the original stored (a
broken list ends at its first bad marker). And the heartbeats the original never finishes on: cut at every byte of the list, the end marker replaced
by each other byte, junk after the fields. The enhanced copy returns false on each, well within the instruction
budget, and stores nothing past the message.
"""
import random
import struct

import lobbymsg as L
import test_lobby_clientmsg as H
import test_lobby_msgrw as E

END_OF_MESSAGE = 0xA0


def test_element_marker(env):
    changed = 0
    for inp in E.CASES[0]["inputs"]:
        want = env.call(E.ELEMENT, inp["args"], "char", inp["setup"], original=True)
        got = env.call(E.ELEMENT, inp["args"], "char", inp["setup"])
        if isinstance(want[0], str):
            continue
        lm = inp["args"][0]
        package, cursize, readcount = (struct.unpack_from("<i", lm, o)[0] for o in (0x40, 0x1C, 0x24))
        packet = inp["args"][2]
        marker = packet[readcount] if 0 <= readcount < cursize else None
        ended = want[0] == 1 and got[0] == 0 and got[1] == want[1] and struct.unpack_from("<i", got[1][0], 0)[0] == 1
        if package == L.READ and marker not in (L.ELEMENT, L.END, 0x0F):
            assert ended, (marker, want[0], got[0])
            changed += 1
        elif package == L.READ and marker == 0x0F:  # a debug block: the marker after it decides
            assert got[:2] == want[:2] or ended
        else:
            assert got[:2] == want[:2], (package, marker)
    assert changed > 100, changed


def check_heartbeat(env, inp, nominees=None):
    want = env.call(H.HEARTBEAT, inp["args"], "char", inp["setup"], original=True)
    got = env.call(H.HEARTBEAT, inp["args"], "char", inp["setup"])
    assert not isinstance(got[0], str), got[0]
    if nominees is not None and nominees <= 18:
        assert got[:2] == want[:2]
        return want
    assert got[0] == 0 and struct.unpack_from("<i", got[1][1], 0)[0] == 1
    assert got[1][0][END_OF_MESSAGE:] == inp["args"][0][END_OF_MESSAGE:]
    return want


def test_heartbeat_differential_inputs(env):
    for inp in H.CASES[0]["inputs"]:
        want = env.call(H.HEARTBEAT, inp["args"], "char", inp["setup"], original=True)
        got = env.call(H.HEARTBEAT, inp["args"], "char", inp["setup"])
        assert not isinstance(got[0], str), got[0]
        if isinstance(want[0], str):  # the B0078 hang: the enhanced copy fails it
            assert got[0] == 0 and got[1][0][END_OF_MESSAGE:] == inp["args"][0][END_OF_MESSAGE:]
        elif want[1][0][END_OF_MESSAGE:] != inp["args"][0][END_OF_MESSAGE:]:  # B0079
            assert got[0] == 0 and got[1][0][END_OF_MESSAGE:] == inp["args"][0][END_OF_MESSAGE:]
        elif want[0] == 1:
            assert got[:2] == want[:2]
        else:  # the original fails it too; a broken list ends sooner: a subset of its stores
            assert got[0] == 0 and struct.unpack_from("<i", got[1][1], 0)[0] == 1
            assert all(g == b or g == w for g, b, w in zip(got[1][0], inp["args"][0], want[1][0]))


def test_heartbeat_nominee_overflow(env):
    r = random.Random(37)
    for nominees in (0, 1, 17, 18, 19, 20, 23, 30, 60, 200):
        for keys in (False, True):
            inp = L.read_input(H.MESSAGE, H.heartbeat_packet(r, keys, nominees), 2 if keys else 0)
            want = check_heartbeat(env, inp, nominees)
            if nominees > 18:
                assert want[1][0][END_OF_MESSAGE:] != inp["args"][0][END_OF_MESSAGE:], "the original no longer overflows"
            else:
                assert want[0] == 1


def test_heartbeat_never_hangs(env):
    r = random.Random(36)
    hung = 0
    for nominees in (0, 2, 18, 25):
        packet = H.heartbeat_packet(r, False, nominees)
        start = packet.index(L.ARRAY)
        for cut in range(start, len(packet)):  # cut at every byte from the array start (the end marker included)
            inp = L.read_input(H.MESSAGE, packet[:cut])
            want = check_heartbeat(env, inp)
            hung += isinstance(want[0], str)
        for byte in (0x00, 0x05, 0x09, 0x0C, 0x0F, 0x10, 0x40, 0xFF):  # the end marker replaced
            inp = L.read_input(H.MESSAGE, packet[:-1] + bytes([byte]))
            check_heartbeat(env, inp)
    for _ in range(40):
        inp = L.read_input(H.MESSAGE, H.heartbeat_fields(r, False).out + bytes(r.choice([1, 2, 3, 4, 6, 9]) for _ in range(9)))
        check_heartbeat(env, inp)
    assert hung > 20, hung  # the original's hang is still there to be fixed
