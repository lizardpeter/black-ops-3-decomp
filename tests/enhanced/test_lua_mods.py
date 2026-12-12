"""P0047: Mods_SetMod refuses a name that isn't a folder name (B0093).

Lua_CoD_LuaCall_Mods_SetMod is run, original and enhanced, on every differential input (tests/differential/
test_lua_mods.py). For a name with "..", a separator, a drive, a control or non-ASCII character, or a leading or
trailing dot or space, the original sets fs_game to it (checked, so the test stays an attack) and the enhanced
build sets nothing; every other input, including the empty name, gives the original's calls and writes.
"""
import test_lua_mods as T

SET_STRING = 0x1423AAC80


def folder_name(name):
    if name == b"":
        return True
    if any(c < 0x20 or c > 0x7E or chr(c) in '/\\:*?"<>|' for c in name):
        return False
    return name[:1] not in (b".", b" ") and name[-1:] not in (b".", b" ")


def run(env, inp, original):
    fakes = {**T.FAKES, **inp["fakes"]}
    return env.call(T.SYM, inp["args"], "int", inp["setup"], fakes, T.OBSERVE, original=original)


def sets(result):
    return [o for o in result[3] if o[0] == SET_STRING]


def test_differential_inputs(env):
    refused = same = 0
    for inp in T.inputs():
        name = inp["name"]
        want, got = run(env, inp, True), run(env, inp, False)
        if name is not None and not folder_name(name):
            assert sets(want), ("the original no longer sets fs_game to", name)
            assert sets(got) == [], name
            refused += 1
        else:
            assert (got[0], got[3], got[2]) == (want[0], want[3], want[2]), name
            same += 1
    assert refused >= 10 and same >= 15, (refused, same)
