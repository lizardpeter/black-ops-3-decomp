"""P0041, P0044: instant messages from the network no longer run console commands (B0085) or join sessions (B0088).

dwLobbyEventHandler::onGlobalInstantMessage is run, original and enhanced, on every differential input with the
dispatcher faked (tests/differential/test_dw_instant.py records what reaches it). A remote-command or join message ('1',
'e' or 'f', size >= 2) never reaches the dispatcher in the enhanced build, whatever its sender; the original passes it on (checked,
so the test stays an attack). Every other message reaches it exactly as in the original.
"""
import struct

import test_dw_instant as T


def dispatched(result):
    buf = result[1][0]
    n = struct.unpack_from("<I", buf, 0x10)[0]
    return [struct.unpack_from("<QQQQ", buf, 0x18 + i * 32) for i in range(n)]


def test_remote_commands_dropped_rest_unchanged(env):
    dropped = passed = 0
    fakes = {"dwInstantDispatchMessage": T.record_dispatch}
    for inp in T.CASES[0]["inputs"]:
        args = inp["args"]
        want = env.call(T.SYM, args, "void", None, fakes, original=True)
        got = env.call(T.SYM, args, "void", None, fakes)
        body, size = args[3], args[4]
        unsafe = (size & 0xFFFFFFFF) < 0x80000000 and size >= 2 and body[0] == 0x31 and body[1] in (0x65, 0x66)
        if unsafe:
            assert len(dispatched(want)) == 1, "the original no longer passes these on"
            assert dispatched(got) == [], (body[:8], size)
            dropped += 1
        else:
            assert dispatched(got) == dispatched(want)
            passed += 1
    assert dropped > 20 and passed > 100, (dropped, passed)
