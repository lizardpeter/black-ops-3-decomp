"""P0059: the gamestate item list is bounded to its 32-entry per-client table and 64-value entries (B0098).

CL_ParseGamestate is run, original and enhanced, on every differential input
(tests/differential/test_cl_parse_gamestate.py). In-range lists are identical; an entry index at or past 32 for
that local client, or a value count above 64, fails the message (overflowed, nothing written past the table or
entry, no later gamestate setup calls). The attack cases keep the original writing past the table / entry.
"""
import test_cl_parse_gamestate as T

TABLE = 0x149375CF0
ENTRY = 0x84
PER_CLIENT = 0x20 * ENTRY
LIST_COUNT = 0x14933D0B0


def run(env, inp, original):
    return env.call(T.SYM, inp["args"], "void", inp["setup"], inp["fakes"], None, original=original)


def test_differential_inputs(env):
    refused = same = 0
    for inp in T.inputs():
        lc = inp["args"][0]
        want, got = run(env, inp, True), run(env, inp, False)
        if isinstance(want[0], str) or len(want[1]) < 4:
            continue
        if isinstance(got[0], str) or len(got[1]) < 4:
            raise AssertionError(("enhanced faulted", got[0]))
        if (got[0], got[1], got[2], got[3]) == (want[0], want[1], want[2], want[3]):
            same += 1
            continue
        assert got[0] is None, got[0]
        msg = got[1][0]
        assert bytes(msg[0:4]) == b"\x01\x00\x00\x00"       # overflowed
        assert bytes(msg[0x20:0x24]) == b"\x00\x00\x00\x00"  # splitSize = 0
        base = TABLE + lc * PER_CLIENT
        # nothing is written at or past this client's table (the original writes past it on these inputs)
        assert not any(base + PER_CLIENT <= k < base + PER_CLIENT + 0x4000 for k in got[2]), lc
        assert any(k >= base + PER_CLIENT or k < base for k in want[2]) or any(
            k in want[2] for k in range(base, base + PER_CLIENT)), "original did not overflow"
        # no setup call after the list is reached
        names = [c[0] for c in got[3]]
        assert "R_BeginRemoteScreenUpdate" not in names and "sub_142224900" not in names
        refused += 1
    assert refused >= 5 and same >= 300, (refused, same)


def test_value_count_65_writes_into_the_next_entry(env):
    vals = tuple(range(65))
    inp = T.one(T.default_packet(list=[(0x1234, 65, vals), (0x3FF, 0, ())]))
    want = run(env, inp, True)
    got = run(env, inp, False)
    # the original stores value 64 at table+0x84, the next entry's first bytes
    assert TABLE + ENTRY in want[2]
    # the enhanced build rejects before writing the entry or touching the table
    assert not any(TABLE <= k < TABLE + PER_CLIENT for k in got[2])
    assert bytes(got[1][0][0:4]) == b"\x01\x00\x00\x00"
    names = [c[0] for c in got[3]]
    assert "R_BeginRemoteScreenUpdate" not in names and "Dvar_SetInt" not in names


def test_33rd_entry_writes_past_the_table(env):
    lst = [(0x100 + i, 0, ()) for i in range(33)] + [(0x3FF, 0, ())]
    inp = T.one(T.default_packet(list=lst), lc=0)
    want = run(env, inp, True)
    got = run(env, inp, False)
    assert any(TABLE + PER_CLIENT <= k < TABLE + PER_CLIENT + 0x4000 for k in want[2])
    assert not any(TABLE + PER_CLIENT <= k < TABLE + PER_CLIENT + 0x4000 for k in got[2])
    wk = {k: v for k, v in want[2].items() if TABLE <= k < TABLE + PER_CLIENT}
    gk = {k: v for k, v in got[2].items() if TABLE <= k < TABLE + PER_CLIENT}
    assert wk == gk and len(gk) > 0
    # list count stops at 32 in the enhanced build, 33 in the original
    assert got[2].get(LIST_COUNT) == b"\x20" and want[2].get(LIST_COUNT) == b"\x21"


def test_in_range_32_entries_and_64_values_are_unchanged(env):
    lst = [(0x100 + i, 0, ()) for i in range(31)]
    lst.append((0x120, 64, tuple(range(64))))
    lst.append((0x3FF, 0, ()))
    inp = T.one(T.default_packet(list=lst))
    want = run(env, inp, True)
    got = run(env, inp, False)
    assert (got[0], got[1], got[2], got[3]) == (want[0], want[1], want[2], want[3])
