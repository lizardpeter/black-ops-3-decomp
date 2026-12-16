"""P0057: voice chat leaves the Windows recording devices alone (B0099, B0100).

The enhanced Mixer_InitWaveInLineInfo runs on the same model mixers as the faithful test
(tests/differential/test_win_voice.py): it must make no winmm call at all and leave the table empty, stale lines
cleared, ten devices included (where the original writes past the table). With no line saved, Voice_Init's level
and mute loops, the voice frame's level re-apply and Voice_Shutdown's restore (each walks s_waveInLineInfo,
1548F7460 to 1548F7500) change nothing. That those loops read nothing else is checked here on the original too:
with the original Mixer_InitWaveInLineInfo the same models do change devices' saved lines, so the model is live.
"""
import struct

import test_win_voice as faithful

TABLE, SIZE = faithful.TABLE, 8 * 20


def forbid(name):
    def fail(mu):
        raise AssertionError(f"the enhanced build called {name}")
    return fail


def test_no_mixer_call_no_line_saved(env):
    forbidden = {name: forbid(name) for name in faithful.FAKES}
    for case in faithful.inputs():
        value, buffers, writes, observed = env.call(faithful.SYM, case["args"], setup=case["setup"], fakes=forbidden)
        assert not (isinstance(value, str) and value.startswith("fault")), value
        assert not any(TABLE + SIZE <= a < TABLE + SIZE + 0x40 for a in writes), "wrote past the table"
        stale = case["setup"] is not None
        for a in range(TABLE, TABLE + SIZE):
            if a in writes:
                assert writes[a] == b"\0", f"table byte {a:X} = {writes[a]!r}"
            else:
                assert not stale or a >= TABLE + 3 * 20, f"stale table byte {a:X} kept"
        assert buffers[0] == case["args"][0], "a mixer in the model changed"


def test_original_saves_lines(env):
    # the same models through the original: lines are saved (and with ten devices, past the table), so the enhanced
    # test above isn't passing on a model the function never reads
    saved = past = 0
    for case in faithful.inputs():
        value, buffers, writes, observed = env.call(faithful.SYM, case["args"], setup=case["setup"],
                                                    fakes=faithful.FAKES, original=True)
        valid = [writes.get(TABLE + 20 * i, b"\0") != b"\0" for i in range(8)]
        saved += any(valid)
        past += any(TABLE + SIZE <= a < TABLE + SIZE + 0x40 for a in writes)
    assert saved > 30 and past >= 1, (saved, past)
