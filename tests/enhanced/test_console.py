"""P0101: the developer console opens without a mod, runs what is typed and completes every known name (docs/console.md)."""
import struct

import syms
import test_cl_console as faithful
from harness import SCRATCH
from console_names import NAMES, dvar_hash

FAKES = {"sub_1413E6130": lambda mu: None, "Cbuf_AddText": faithful.observe("Cbuf_AddText")}


def test_console_toggle(env):
    """As the original with a mod loaded, whether one is or not; and completion is offered every command."""
    commands = [SCRATCH + 0x70000 + 0x40 * i for i in range(4)]

    def with_commands(setup):
        def both(w):
            setup(w)
            w.u64(syms.va("cmd_functions"), commands[0])
            for i, at in enumerate(commands):
                w.m.mu.mem_write(at, struct.pack("<QQQQQQ", commands[i + 1] if i < 3 else 0, 0, 0, 0, 0, i & 1))
            allowed.clear()
        return both

    allowed, shown = [], []
    for _ in range(40):
        modded, plain = faithful.toggle_state(b"usermaps\0"), None
        original = env.machine.call(env.original(faithful.TOGGLE), [], "void", modded,
                                    {va: FAKES["sub_1413E6130"] for va in env.at("sub_1413E6130")})

        def plain(w, modded=modded):
            modded(w)
            w.write(syms.va("byte_158A58664"), b"\0")
        for setup in (modded, plain):
            enhanced = env.call(faithful.TOGGLE, [], "void", with_commands(setup), FAKES)
            filters = syms.va("con_channelFilters")
            shown.append(filters in enhanced[2])
            skip = {syms.va("cmd_functions") + i for i in range(8)} | {syms.va("byte_158A58664")} | \
                {filters + i for i in range(8)}
            # the DLL's own data (that it has been opened) isn't the original's
            skip |= {a for a in enhanced[2] if a >= 0x400000000}
            assert {a: b for a, b in enhanced[2].items() if a not in skip} == \
                {a: b for a, b in original[2].items() if a not in skip}
            assert [env.machine.mu.mem_read(at + 0x28, 1)[0] for at in commands] == [1] * 4
    assert any(shown), "the info channel is not shown"


def test_console_typed_text(env):
    """What is typed goes to the command buffer as it is: no line is held to the list."""
    for text in faithful.TEXTS:
        result = env.call(faithful.RUN, [1, text + b"\0"], "void", None, FAKES)
        (typed, end) = result[3]
        # the harness reads no more than the start of a long string
        assert typed[1] == 1 and typed[2] and text.startswith(typed[2]) and len(typed[2]) >= min(len(text), 200) \
            or typed[2] == text == b"", typed
        assert list(end) == ["Cbuf_AddText", 1, b"\n"], end


def test_console_names(env):
    """Every dvar with a name of its own or a known one, in the pool's order; none as a number."""
    known = list(NAMES.items())
    for i in range(60):
        setup, dvars, mode = faithful.dvar_pool()
        dvars = [(known[(i * 37 + k * 101) % len(known)][0] if k % 2 else h, *rest) for k, (h, *rest) in enumerate(dvars)]

        def with_known(w, setup=setup, dvars=dvars):
            setup(w)
            for k, dvar in enumerate(dvars):
                w.u32(syms.va("s_dvarPool") + 0xA0 * k, dvar[0])
        got = [c[2] for c in env.call(faithful.EACH, [0, faithful.CALLBACK], "void", with_known,
                                      {"Con_ToggleConsole": faithful.observe("callback")})[3]]
        want = [name or NAMES[h].encode() for h, name, flags, kind in dvars
                if not flags & 0x8000 and not (mode & 0xF == 3 and kind == 15) and (name or h in NAMES)]
        assert got == want, (got, want)


def test_console_name_table(env):
    """The table is in the order the search needs, and each name has its hash."""
    hashes = list(NAMES)
    assert hashes == sorted(set(hashes)) and len(hashes) > 2000
    assert all(dvar_hash(name) == h for h, name in NAMES.items())
    assert {NAMES[dvar_hash(n)].lower() for n in ("com_maxfps", "sv_cheats", "r_vulkan")} == {"com_maxfps", "sv_cheats", "r_vulkan"}
