"""P0052: no version number in the menus' top right corner unless ui_showBuildNumber is set.

UI_DrawBuildNumber is run, original and enhanced, on every differential input (tests/differential/test_ui_main.py),
with ui_showBuildNumber unregistered (null), registered and false, and registered and true:

- unregistered or false: the enhanced build draws nothing, asks Live_SystemInfo for nothing and writes nothing,
  while the original draws on most of the same inputs (checked, so the test keeps testing a visible change);
- true: the original's calls, arguments and writes exactly, the draw's text, position, alignment, scale and color
  included.

The enhanced Dvar_Init's registration of ui_showBuildNumber (default false, flags 0, last before
Dvar_AddCommands) is checked in tests/enhanced/test_fov.py, with the rest of Dvar_Init.
"""
from unicorn.x86_const import UC_X86_REG_RCX

import test_ui_main as T

SHOW = 0x3333_0000


def run(env, inp, original, show):
    fakes = dict(inp["fakes"])
    hidden = inp["hidden"]
    fakes[T.GET_BOOL] = lambda mu: {T.HIDE: int(hidden), SHOW: int(bool(show))}.get(mu.reg_read(UC_X86_REG_RCX), 0x5A)

    def setup(w):
        inp["setup"](w)
        w.u64(env.data("ui_showBuildNumber"), SHOW if show is not None else 0)
    return env.call(T.SYM, inp["args"], "void", setup, fakes, T.OBSERVE, original=original)


def test_no_version_by_default(env):
    draw = env.original(T.DRAW)
    drawn = 0
    for inp in T.inputs():
        want = run(env, inp, True, None)
        drawn += any(c[0] == draw for c in want[3])
        for show in (None, False):
            got = run(env, inp, False, show)
            assert got[3] == [] and got[2] == {}, (inp["args"], show, got[3], got[2])
    assert drawn >= 60, drawn


def test_shown_when_asked(env):
    draw = env.original(T.DRAW)
    same = 0
    for inp in T.inputs():
        want, got = run(env, inp, True, None), run(env, inp, False, True)
        assert (got[3], got[2]) == (want[3], want[2]), inp["args"]
        same += any(c[0] == draw for c in got[3])
    assert same >= 60, same
