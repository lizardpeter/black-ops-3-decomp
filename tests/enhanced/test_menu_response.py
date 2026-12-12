"""P0042 and P0043: match-ending menu responses only from the host's own players (B0086); precached menu responses
can't index past the server's name caches (B0087).

Both handlers run, original and enhanced, with the script calls, Cbuf_AddText and SpawnSystem_Cmd_User_BadSpawn faked
and observed (tests/differential/test_g_cmds.py). What a handler hands on is its list of observed calls.

- Every differential input: the sender there is not a client slot (so not the host's), and the session is not a
  campaign. A response that ends or restarts the match ('killserverpc', 'endgame', 'endround', 'restart_level_zm',
  any case; for the precached form, the cached name) is dropped: no script thread, no ban, nothing. Every other input
  is handed on exactly as the original.
- The attack, explicitly: a remote player (client 1, a network address) sending each of them, plain and precached,
  while this machine hosts the lobby. The original starts the script's menuresponse thread (so the test stays an
  attack); the enhanced build does nothing.
- What must keep working: the host's own player (client 0, loopback) ending the match, plain and precached, and the
  plain form's original ban when this machine isn't hosting; 'endgame'/'endround' from a remote player in a campaign.
- Precached indexes past the caches (menu > 0x40, response > 0x100, negative, huge): dropped; the original hands on a
  pointer past the cache, or crashes reading it.
"""
import test_g_cmds as T

END_MATCH = ("killserverpc", "endgame", "endround", "restart_level_zm")


def run(env, symbol, inp, original):
    out = env.call(symbol, inp["args"], "void", inp["setup"], T.FAKES, T.OBSERVE, original=original)
    return out


def calls(result):
    return [o[1:] for o in result[3]]


def precached_response(args):
    """The precached input's response as the handler resolves it (index 0 means the text)."""
    events = {1: "endround", 2: "endgame", 3: "killserverpc", 4: "changeclass", 0x100: "ev_cap"}
    try:
        i = int(args[3])
    except (ValueError, TypeError, IndexError):
        return args[3] if len(args) > 3 else "bad"
    return events.get(i, "") if i else args[3]


def test_differential_inputs(env):
    dropped = same = 0
    for symbol, case in ((T.MR, T.CASES[0]), (T.MRP, T.CASES[1])):
        for inp in case["inputs"]:
            want = run(env, symbol, inp, True)
            got = run(env, symbol, inp, False)
            assert not isinstance(got[0], str), got[0]
            if isinstance(want[0], str):
                continue
            # every string the original handed on: the response (to the script), the menu name, a ban command
            texts = [v.decode(errors="replace").lower() for c in calls(want) for v in c if isinstance(v, bytes)]
            end_match = any(t in END_MATCH for t in texts) or any("banclient" in t for t in texts)
            if end_match:
                assert calls(got) == [], (symbol, calls(got))
                dropped += 1
            else:
                assert calls(got) == calls(want)
                same += 1
    assert dropped > 30 and same > 100, (dropped, same)


def mr(args, **kw):
    return {"args": [T.entity(kw.pop("number", 1))], "setup": T.make_setup(args, **kw)}


MENUS = {3: "popup_leavegame", 1: "popup_leavegame", 0x40: "menu_cap"}
EVENTS = {1: "endround", 2: "endgame", 3: "killserverpc", 4: "restart_level_zm", 5: "changeclass", 0x100: "ev_cap"}


def test_remote_player_cannot_end_the_match(env):
    for word, index in (("endround", "1"), ("endgame", "2"), ("killserverpc", "3"), ("restart_level_zm", "4"),
                        ("EndRound", None)):
        cases = [(T.MR, mr(["mr", "7", "3", word], clients={1: 4}, mode=1, menus=MENUS))]
        if index:
            cases.append((T.MRP, mr(["mr", "7", "1", index], clients={1: 4}, mode=1, menus=MENUS, events=EVENTS)))
        for symbol, inp in cases:
            want, got = run(env, symbol, inp, True), run(env, symbol, inp, False)
            assert any(c[0] == 0 and len(c) >= 3 for c in calls(want)), ("the original no longer runs it", symbol, word)
            assert calls(got) == [], (symbol, word, calls(got))


def test_host_and_campaign_still_work(env):
    host = [(T.MR, mr(["mr", "7", "3", w], number=0, clients={0: 2}, mode=1, menus=MENUS)) for w in END_MATCH]
    host += [(T.MRP, mr(["mr", "7", "1", i], number=0, clients={0: 2}, mode=1, menus=MENUS, events=EVENTS))
             for i in ("1", "2", "3", "4")]
    # the plain form's own ban when this machine isn't hosting, for the host's player too
    host += [(T.MR, mr(["mr", "7", "3", "endround"], number=0, clients={0: 2}, mode=1, host=(0, 0), menus=MENUS))]
    campaign = [(T.MR, mr(["mr", "7", "3", w], clients={1: 4}, mode=2, menus=MENUS)) for w in ("endgame", "endround")]
    campaign += [(T.MRP, mr(["mr", "7", "1", i], clients={1: 4}, mode=2, menus=MENUS, events=EVENTS)) for i in ("1", "2")]
    ordinary = [(T.MR, mr(["mr", "7", "3", "changeclass"], clients={1: 4}, mode=1, menus=MENUS)),
                (T.MRP, mr(["mr", "7", "1", "5"], clients={1: 4}, mode=1, menus=MENUS, events=EVENTS))]
    for symbol, inp in host + campaign + ordinary:
        want, got = run(env, symbol, inp, True), run(env, symbol, inp, False)
        assert calls(want), symbol
        if any(b"banClient" in v for c in calls(want) for v in c if isinstance(v, bytes)):
            # the plain form's own ban: the original numbers the client from an entity-array pointer the emulator
            # never sets (tests/differential/test_g_cmds.py), the enhanced build by the entity's number
            assert calls(got) == [(calls(want)[0][0], b"banClient 0\n")], calls(got)
            continue
        assert calls(got) == calls(want), (symbol, calls(got), calls(want))


def test_precached_indexes_stay_in_the_caches(env):
    for menu, response in (("65", "1"), ("1", "257"), ("-1", "1"), ("1", "-1"), ("99999999", "5"), ("1", "2147483647"),
                           ("64", "256")):
        inp = mr(["mr", "7", menu, response], number=0, clients={0: 2}, mode=1, menus=MENUS, events=EVENTS)
        got = run(env, T.MRP, inp, False)
        assert not isinstance(got[0], str), got[0]
        if (menu, response) == ("64", "256"):
            assert calls(got), "the last entries of both caches must still work"
        else:
            assert calls(got) == [], (menu, response, calls(got))
