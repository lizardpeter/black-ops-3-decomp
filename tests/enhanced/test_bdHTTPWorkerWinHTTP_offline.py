"""P0006: Demonware's HTTP worker opens a WinHTTP session only on the local Demonware service.

Without the service (GetModuleHandleA finds no winhttp.dll, or one without the T7LocalDemonwareService export),
initializeWinHTTP runs on the faithful test's inputs with WinHTTP, GetLastError, the GDK feature query and the log
forbidden: it must return false and change nothing.
With the service, it must do exactly what the original does on the same inputs.
"""
import test_bdHTTPWorkerWinHTTP as faithful
from test_bdPlatformSocket_offline import forbid

FORBIDDEN = [faithful.FEATURE, faithful.OPEN, faithful.OPTION, faithful.CALLBACK, faithful.CLOSE, faithful.LAST_ERROR,
             "?bdLogMessage@@YAXW4bdLogMessageType@@QEBD111I1ZZ"]
MODULE = "kernel32.dll!GetModuleHandleA"
PROC = "kernel32.dll!GetProcAddress"
WINHTTP = 0x7FFA_0000_0000


def module(found, export):
    def get_module(mu):
        name = bytes(mu.mem_read(faithful.arg(mu, 0), 16)).split(b"\0")[0]
        return WINHTTP if found and name.lower() == b"winhttp.dll" else 0

    def get_proc(mu):
        name = bytes(mu.mem_read(faithful.arg(mu, 1), 32)).split(b"\0")[0]
        return 0x7FFA_0000_1000 if export and faithful.arg(mu, 0) == WINHTTP and name == b"T7LocalDemonwareService" else 0

    return {MODULE: get_module, PROC: get_proc}


def test_without_the_service_no_session(env):
    for found, export in ((False, False), (True, False)):
        for inp in faithful.inputs():
            value, buffers, writes, observed = env.call(
                faithful.INIT, inp["args"], ret="char", setup=inp["setup"],
                fakes={**{name: forbid for name in FORBIDDEN}, **module(found, export)})
            assert value == 0 and not writes and not observed, (value, writes, observed)
            assert buffers == inp["args"]


def test_with_the_service_as_faithful(env):
    for inp in faithful.inputs():
        runs = []
        for original in (True, False):
            fakes = dict(inp["fakes"])
            if not original:
                fakes.update(module(True, True))
            runs.append(env.call(faithful.INIT, inp["args"], ret="char", setup=inp["setup"], fakes=fakes,
                                 original=original))
        assert normal(runs[0]) == normal(runs[1]), runs


def normal(run):
    """The status callback passed to WinHttpSetStatusCallback is the original's 142D136B0 or the enhanced DLL's thunk
    to it: the same function either way."""
    value, buffers, writes, observed = run
    return value, buffers, writes, [o[:2] + ("callback",) + o[3:] if o[0] == "WinHttpSetStatusCallback" else o
                                    for o in observed]
