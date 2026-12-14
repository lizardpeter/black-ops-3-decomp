"""P0056: rsa_verify_hash takes a signature the local Demonware service issued; every other is checked as before.

The faithful callees are faked as in tests/differential/test_rsa_verify_hash.py; winhttp.dll and its
T7LocalSignatureIssued export are faked (GetModuleHandleA, GetProcAddress) at a stand-in address. Checked:
- the service says yes: CRYPT_OK, stat 1, with the signature, its length, the data and its length passed to it as
  given, after hash_is_valid and before any RSA math (none is done);
- the service says no, or there is no service (no module, or no export): the result, the stat, every callee's
  arguments and the globals written are the original function's, on every differential input;
- an invalid hash is refused before the service is asked.
"""
import struct

import test_rsa_verify_hash as faithful
from test_bdHTTPWorkerWinHTTP import arg

MODULE = "kernel32.dll!GetModuleHandleA"
PROC = "kernel32.dll!GetProcAddress"
WINHTTP = 0x7FFA_0000_0000
STAND_IN = 0x142D0C0C0  # an original function nothing here calls, hooked by the fake


def service(answer, seen, present=True, exported=True):
    def get_module(mu):
        name = bytes(mu.mem_read(arg(mu, 0), 16)).split(b"\0")[0]
        return WINHTTP if present and name.lower() == b"winhttp.dll" else 0

    def get_proc(mu):
        name = bytes(mu.mem_read(arg(mu, 1), 32)).split(b"\0")[0]
        return STAND_IN if exported and arg(mu, 0) == WINHTTP and name == b"T7LocalSignatureIssued" else 0

    def issued(mu):
        a = [arg(mu, i) for i in range(4)]
        seen.append((bytes(mu.mem_read(a[0], 8)), a[1] & 0xFFFFFFFF, bytes(mu.mem_read(a[2], 8)), a[3] & 0xFFFFFFFF))
        return answer

    return {MODULE: get_module, PROC: get_proc, STAND_IN: issued}


def run(env, inp, extra, original=False):
    return env.call(faithful.VERIFY, inp["args"], ret="int", setup=inp["setup"], fakes={**inp["fakes"], **extra},
                    original=original)


def test_issued_signature_verifies(env):
    for inp in faithful.inputs()[1:8]:  # hash_is_valid answers 0 for these
        seen = []
        value, buffers, _, observed = run(env, inp, service(1, seen))
        sig, siglen, hash_, hashlen = inp["args"][:4]
        assert value == 0 and struct.unpack("<i", buffers[2])[0] == 1, (value, buffers[2])
        assert seen == [((sig + bytes(8))[:8], siglen & 0xFFFFFFFF, (hash_ + bytes(8))[:8], hashlen & 0xFFFFFFFF)], seen
        assert [o[0] for o in observed] == ["hash_is_valid"], observed


def test_everything_else_is_the_original(env):
    for k, inp in enumerate(faithful.inputs()[:96]):
        for extra in (service(0, []), service(1, [], present=False), service(1, [], exported=False)):
            want = run(env, inp, extra, original=True)
            got = run(env, inp, extra)
            assert got[0] == want[0] and got[1] == want[1] and got[3] == want[3], (k, got[0], want[0])
            assert got[2] == want[2], (k, "globals written differ")


def test_invalid_hash_never_asks(env):
    for inp in faithful.inputs()[::8][:24]:  # hash_is_valid answers an error for these
        seen = []
        value, _, _, observed = run(env, inp, service(1, seen))
        assert value != 0 and not seen and [o[0] for o in observed] == ["hash_is_valid"], (value, seen, observed)
