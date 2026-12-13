"""P0049: the stats commands are taken only from the client's server (B0089).

CL_ConnectionlessPacket is run, original and enhanced, on every differential input
(tests/differential/test_cl_connectionless.py, whose faked dispatcher records what it was handed). For
'requeststats' or 'statresponse' (any case) from anyone but the client's server, the original hands it to the
dispatcher (checked, so the test stays an attack) and the enhanced build doesn't, answering false and leaving the
command-argument stack as the original does; everything else is the original's.
"""
import test_cl_connectionless as T

TAIL = T.TAIL - T.DATA_AT


def run(env, inp, original):
    return env.call(T.SYM, inp["args"], "char", inp["setup"], inp["fakes"], None, original=original)


def stats_command(line):
    word = line.split(b"\0")[0].split(b"\n")[0].strip().split(b" ")[0].lower()
    return word in (b"requeststats", b"statresponse")


def dispatched(result):
    return result[1][2][TAIL:TAIL + 0x20] != bytes(0x20)  # the record holds the sender, never all zero


def test_differential_inputs(env):
    dropped = same = 0
    for inp in T.inputs():
        want, got = run(env, inp, True), run(env, inp, False)
        if stats_command(inp["line"]) and not inp["from_server"] and dispatched(want):
            assert not dispatched(got), inp["line"]
            assert got[0] == 0
            wb, gb = bytearray(want[1][2]), bytearray(got[1][2])
            wb[TAIL:TAIL + 0x400] = gb[TAIL:TAIL + 0x400] = bytes(0x400)
            assert gb == wb
            dropped += 1
        else:
            assert (got[0], got[1], got[3], got[2]) == (want[0], want[1], want[3], want[2]), inp["line"]
            same += 1
    assert dropped >= 5 and same >= 20, (dropped, same)


def test_dispatcher_address_aligned(env):
    """The sender is handed to the game's dispatcher as Win64 passes a 16-byte struct: by reference to a copy that is
    16-byte aligned. The dispatcher's MSVC code loads it with movaps (1413F8BDA), so a copy aligned only to 8 faulted
    in the game (Wine run: access violation, then a stack overflow in the exception handlers)."""
    from unicorn.x86_const import UC_X86_REG_RDX
    seen = []
    n = 0
    for inp in T.inputs():
        if stats_command(inp["line"]) and not inp["from_server"]:
            continue
        inner = inp["fakes"]["CL_DispatchConnectionlessPacket"]

        def fake(mu, inner=inner):
            seen.append(mu.reg_read(UC_X86_REG_RDX))
            return inner(mu)
        fakes = dict(inp["fakes"], CL_DispatchConnectionlessPacket=fake)
        env.call(T.SYM, inp["args"], "char", inp["setup"], fakes, None, original=False)
        n += 1
    assert seen and n >= 20, (len(seen), n)
    assert all(p % 16 == 0 for p in seen), [hex(p) for p in seen if p % 16]
