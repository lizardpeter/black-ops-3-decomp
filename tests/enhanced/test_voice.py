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


# ---- P0058: winvoice_mic_mute mutes the voice the game sends (B0101) ----------------------------------------------
# sub_141EE98E0 on the faithful test's frame models (GameChat2 frames, queues in every state). The call log in the
# model is left out of the comparisons: the enhanced build asks Dvar_GetBool for winvoice_mic_mute too.

def without_log(buffer):
    return buffer[:faithful.F_LOG] + buffer[faithful.F_ARRAY:]


def frames_run(env, case, original, fakes=None, quiet=False):
    def setup(w):
        case["setup"](w)
        if quiet:  # nobody talking: +talk released, winvoice_open_mic off
            w.write(faithful.TALK_ACTIVE, b"\0")
    value, buffers, writes, observed = env.call(faithful.FRAMES_SYM, case["args"], setup=setup,
                                                fakes=fakes or case["fakes"], original=original)
    assert not (isinstance(value, str) and value.startswith("fault")), value
    return without_log(buffers[0]), writes


def send_queue_size(writes):
    size = faithful.SEND_QUEUE + 0x20
    return bytes(writes.get(size + i, b"\0")[0] for i in range(8)) if size in writes else None


def test_unmuted_is_the_original(env):
    for case in faithful.frames_inputs():
        assert frames_run(env, case, original=False) == frames_run(env, case, original=True)


def test_muted_sends_no_voice(env):
    rng = faithful.rng
    changed = 0
    for case in faithful.frames_inputs():
        talk, open_mic = rng.choice([(1, 0), (0, 1), (1, 1)])
        def setup(w, case=case, talk=talk):
            case["setup"](w)
            w.write(faithful.TALK_ACTIVE, bytes([talk]))
        muted = dict(case, setup=setup, fakes=faithful.frames_fakes(open_mic, mute=1))
        got = frames_run(env, muted, original=False)
        # what the original does with nobody talking: every guaranteed packet queued, no audio
        want = frames_run(env, case, original=True, fakes=faithful.frames_fakes(0, mute=0), quiet=True)
        assert got == want
        # and the original would have sent audio in some of these: the mute is what stopped it
        loud = frames_run(env, muted, original=True, fakes=faithful.frames_fakes(open_mic, mute=1))
        changed += loud != got
    assert changed >= 10, changed


def test_mute_keeps_reliable_packets(env):
    # one reliable packet and one audio packet, talking and muted: the reliable one is still queued
    case = faithful.frames_case([(0, [3], 10, True), (1, [], 10, True)], talk=1, mute=1)
    buffer, writes = frames_run(env, case, original=False)
    endpoint_size = faithful.ENDPOINTS + 0x38 * 3 + 0x10 + 0x20
    assert writes.get(endpoint_size) == b"\1", "the reliable packet wasn't queued"
    assert send_queue_size(writes) is None, "audio was queued while muted"
