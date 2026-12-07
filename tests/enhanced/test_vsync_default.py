"""P0033: r_vsync is registered off by default.

The enhanced R_RegisterDvars3 must make every registration exactly as the original does (same calls, same order, same
arguments, same globals stored), except that r_vsync's default is false instead of true.
"""
import test_r_dvars as regs

R_VSYNC = 0x168D7283


def test_vsync_default_off(env):
    for inp in regs.inputs():
        hooks = {va: fn for s, fn in inp["fakes"].items() for va in env.at(s)}
        original = env.machine.call(env.original(regs.SYM_91AF0), [], "void", None, hooks)
        enhanced = env.call(regs.SYM_91AF0, [], "void", None, inp["fakes"])
        want = [list(c) for c in original[3]]
        vsync = [c for c in want if c[0] == "Dvar_RegisterBool" and c[1] == R_VSYNC]
        assert len(vsync) == 1 and vsync[0][3] == 1, vsync
        vsync[0][3] = 0
        assert [list(c) for c in enhanced[3]] == want
        assert enhanced[2] == original[2]
