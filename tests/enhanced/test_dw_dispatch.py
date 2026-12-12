"""P0046: a lobby instant message is handed on with the length that was copied (B0092).

dwInstantDispatchMessage is run, original and enhanced, on every differential input
(tests/differential/test_dw_dispatch.py, whose fakes record what each case hands on). For a lobby message ('h') of
more than 0x800 bytes, the original gives LobbyMsg_HandleIM the whole length while it copied only 0x800 (checked, so
the test stays an attack); the enhanced build gives it 0x800, with the same bytes. Everything else, the return
value, every call, every recorded argument and every global write, is the original's.
"""
import struct

import test_dw_dispatch as T

HANDLED = 0x1400 + 0x10  # where fake_handle_im records its length and bytes, in the message buffer


def run(env, inp, original):
    value, bufs, written, observed = env.call(T.SYM, inp["args"], "char", inp["setup"], T.FAKES, T.OBSERVE,
                                              original=original)
    # the enhanced dispatcher calls the DLL's copy of LobbyMsg_HandleIM: record calls by the original's address
    dll = {env.dll.exports[s]: env.original(s) for s in (T.HANDLE_IM,) if s in env.dll.exports}
    return value, bufs, written, [(dll.get(o[0], o[0]),) + tuple(o[1:]) for o in observed]


def handled(result):
    buf = result[1][0]
    n, = struct.unpack_from("<I", buf, HANDLED)
    return n, buf[HANDLED + 4:HANDLED + 4 + 0x800]


def test_differential_inputs(env):
    clipped = same = 0
    for inp in T.inputs():
        want, got = run(env, inp, True), run(env, inp, False)
        message, size = inp["args"][2], inp["args"][3]
        long_lobby = message[:2] == b"1h" and size - 2 > 0x800
        if long_lobby:
            assert handled(want)[0] == size - 2, "the original no longer hands on the whole length"
            assert handled(got) == (0x800, handled(want)[1])
            assert (got[0], got[3], got[2]) == (want[0], want[3], want[2])
            rest_want = bytearray(want[1][0]); rest_got = bytearray(got[1][0])
            rest_want[HANDLED:HANDLED + 4] = rest_got[HANDLED:HANDLED + 4] = bytes(4)
            assert rest_got == rest_want
            clipped += 1
        else:
            assert (got[0], got[1], got[3], got[2]) == (want[0], want[1], want[3], want[2])
            same += 1
    assert clipped >= 2 and same > 90, (clipped, same)
