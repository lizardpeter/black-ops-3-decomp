"""P0055: LiveStorage_VerifyPublisherFile accepts only content the local Demonware service made.

winhttp.dll's T7LocalPublisherFileOwned is faked at a stand-in address (GetModuleHandleA, GetProcAddress faked).
Checked: when the service owns the bytes, the text after the first line is returned, the service saw exactly the
caller's pointer and size, and nothing is logged; when it doesn't, or there is no service, or the size is 0, the
original's failure: Com_Error_("", 0, 2, "Failed to verify file type %i", type) and nullptr. The file is never
written.
"""
from test_bdHTTPWorkerWinHTTP import arg

VERIFY = "?LiveStorage_VerifyPublisherFile@@YAPEADHPEADH@Z"
MODULE = "kernel32.dll!GetModuleHandleA"
PROC = "kernel32.dll!GetProcAddress"
WINHTTP = 0x7FFA_0000_0000
OWNED = 0x142D0C0C0  # stand-in: an original function nothing here calls
FILE = b"T7LOCLtoken\nversion 1\n\0"


def run(env, owns, present=True, size=len(FILE), file_type=0):
    seen = []

    def get_module(mu):
        name = bytes(mu.mem_read(arg(mu, 0), 16)).split(b"\0")[0]
        return WINHTTP if present and name.lower() == b"winhttp.dll" else 0

    def get_proc(mu):
        name = bytes(mu.mem_read(arg(mu, 1), 40)).split(b"\0")[0]
        return OWNED if arg(mu, 0) == WINHTTP and name == b"T7LocalPublisherFileOwned" else 0

    def owned(mu):
        seen.append(("owned", arg(mu, 0), arg(mu, 1) & 0xFFFFFFFF))
        return int(owns)

    def com_error(mu):
        fmt = bytes(mu.mem_read(arg(mu, 3), 64)).split(b"\0")[0]
        seen.append(("Com_Error_", arg(mu, 1) & 0xFFFFFFFF, arg(mu, 2) & 0xFFFFFFFF, fmt, arg(mu, 4) & 0xFFFFFFFF))

    value, buffers, _, _ = env.call(VERIFY, [file_type, FILE, size], ret="int64",
                                    fakes={MODULE: get_module, PROC: get_proc, OWNED: owned, "Com_Error_": com_error})
    assert buffers == [FILE], buffers
    return value, seen


def test_local_content_is_accepted(env):
    value, seen = run(env, owns=True)
    assert len(seen) == 1 and seen[0][0] == "owned" and seen[0][2] == len(FILE), seen
    assert value == seen[0][1] + FILE.index(b"\n") + 1, (hex(value), seen)


def test_anything_else_fails_as_the_original(env):
    failure = ("Com_Error_", 0, 2, b"Failed to verify file type %i", 3)
    for owns, present, size in ((False, True, len(FILE)), (True, False, len(FILE)), (True, True, 0)):
        value, seen = run(env, owns, present, size, file_type=3)
        assert value == 0 and seen[-1] == failure, (owns, present, size, value, seen)
