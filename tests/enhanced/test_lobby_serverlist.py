"""P0063: LAN server-list info responses are accepted only during an active local refresh (B0094).

LobbyServerList_Insert is run, original and enhanced, on every differential input
(tests/differential/test_lobby_serverlist.py). Responses while the refresh deadline is active (deadline != -1
and Sys_Milliseconds() <= deadline) behave exactly as the original; outside that window (deadline -1, or past)
the enhanced build drops the response before parsing: no entry is written, the list count and deadline are
unchanged and no rejection message is produced. The original still inserts unsolicited/expired responses and
sets deadline 0 when it was -1.
"""
import test_lobby_serverlist as T

COUNT = 0x14C5A8C60
TABLE = 0x14C5A8C68
DEADLINE = 0x14C5CD468
ENTRY = 0x490


def run(env, inp, original):
    return env.call(T.SYM, inp["args"], "void", inp["setup"], inp["fakes"], None, original=original)


def deadline_of(inp):
    return inp["deadline"]


def filter_static(env, writes):
    base = env.data("cl_serverListSources")
    return {k: v for k, v in writes.items() if not (base <= k < base + 0x80 * 16)}


def test_differential_inputs(env):
    refused = same = 0
    for inp in T.inputs():
        want, got = run(env, inp, True), run(env, inp, False)
        dl = deadline_of(inp)
        # only inputs that reached the active-window check can differ: dvar/running on and count < 128
        if dl == -1 or dl < 256:
            c = inp["flags"]
            if not (c["dvar"] and c["running"] and c["count"] < 128):
                assert (got[0], got[1], filter_static(env, got[2]), got[3]) == (want[0], want[1], want[2], want[3]), dl
                same += 1
                continue
            # enhanced dropped before parsing: no table/count/deadline change, no rejection message
            assert not any(TABLE <= k < TABLE + 128 * ENTRY for k in got[2]), dl
            assert COUNT not in got[2] and DEADLINE not in got[2], dl
            assert not any(call[0] == "va" for call in got[3]), dl
            refused += 1
        else:
            assert (got[0], got[1], filter_static(env, got[2]), got[3]) == (want[0], want[1], want[2], want[3]), dl
            same += 1
    assert refused >= 4 and same >= 80, (refused, same)


def test_unsolicited_response_is_dropped(env):
    inp = T.make_input(T.response_packet(platform=0, mainmode=1, xuid=0x4242), deadline=-1)
    want = run(env, inp, True)
    got = run(env, inp, False)
    # original grades it into entry 0, increments the count and sets the deadline to 0
    assert want[2].get(COUNT) == b"\x01"
    assert want[2].get(DEADLINE) == b"\x00"
    assert any(TABLE <= k < TABLE + ENTRY for k in want[2])
    # enhanced writes none of those
    assert COUNT not in got[2] and DEADLINE not in got[2]
    assert not any(TABLE <= k < TABLE + ENTRY for k in got[2])


def test_expired_refresh_response_is_dropped(env):
    inp = T.make_input(T.response_packet(platform=0, xuid=0x4242), deadline=100)
    want = run(env, inp, True)
    got = run(env, inp, False)
    assert want[2].get(COUNT) == b"\x01"
    assert COUNT not in got[2] and not any(TABLE <= k < TABLE + ENTRY for k in got[2])


def test_active_refresh_response_is_unchanged(env):
    inp = T.make_input(T.response_packet(platform=0, mainmode=1, xuid=0x4242), deadline=300)
    want = run(env, inp, True)
    got = run(env, inp, False)
    assert (got[0], got[1], filter_static(env, got[2]), got[3]) == (want[0], want[1], want[2], want[3])


def test_second_response_from_the_same_sender_is_dropped(env):
    static = env.data("cl_serverListSources")
    inp = T.make_input(T.response_packet(platform=0, xuid=0x7777), count=1, deadline=300)
    sender = inp["args"][1]

    def setup(w):
        inp["setup"](w)
        w.write(static, sender)  # entry 0 was inserted from this sender

    seeded = dict(inp, setup=setup)
    want = run(env, seeded, True)
    got = run(env, seeded, False)
    assert want[2].get(COUNT) == b"\x02", "original accepted a second response from the same sender"
    assert COUNT not in got[2], "enhanced accepted a second response from the same sender"
    # and a different sender is still accepted
    other = dict(inp, setup=setup)
    other["args"] = list(inp["args"])
    other["args"][1] = bytes([192, 168, 1, 21]) + bytes(12)
    got2 = run(env, other, False)
    assert got2[2].get(COUNT) == b"\x02"
