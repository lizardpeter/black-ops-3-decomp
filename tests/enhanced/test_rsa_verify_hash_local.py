"""P0056: rsa_verify_hash takes a signature the local Demonware service issued; every other is checked as before.

The faithful callees are faked as in tests/differential/test_rsa_verify_hash.py; winhttp.dll and its
T7LocalSignatureIssued export are faked (GetModuleHandleA, GetProcAddress) at a stand-in address. Checked:
- the service says yes: CRYPT_OK, stat 1, with the signature, its length, the data and its length passed to it as
  given, after hash_is_valid and before any RSA math (none is done);
- the service says no, or there is no service (no module, or no export): only a signature made with the key verifies
  (the check itself is libtomcrypt 1.18.2's, tests/enhanced/test_crypto.py);
- an invalid hash is refused before the service is asked.
"""
import struct

import test_crypto as crypto
import test_rsa_verify_hash as faithful
from cryptography.hazmat.primitives.asymmetric import rsa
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


def test_everything_else_needs_a_signature(env):
    key = rsa.generate_private_key(65537, 2048)
    digest = b"0123456789abcdefghij"
    sig = crypto.pss(key, digest, b"saltsalt")
    for extra in (lambda seen: service(0, seen), lambda seen: service(1, seen, present=False), lambda seen: service(1, seen, exported=False)):
        seen, answers = [], []
        s = crypto.Script(env, True)
        s.fakes = extra(seen)
        s.call(crypto.REGISTER_HASH, crypto.DESC["sha256"])
        at = s.data(bytes(72))
        s.call("rsa_import", s.data(crypto.public(key)), len(crypto.public(key)), at)
        for data in (sig, bytes(20) + sig[20:]):
            stat = s.data(b"\xFF" * 4)
            answers.append(stat)
            s.call("rsa_verify_hash", s.data(data), 256, s.data(digest), 20, 0, 8, stat, at)
        s.call("rsa_free", at)
        s.run()
        assert [s.read(a, 4)[0] for a in answers] == [1, 0]
        assert not seen or len(seen) == 2


def test_invalid_hash_never_asks(env):
    for inp in faithful.inputs()[::8][:24]:  # hash_is_valid answers an error for these
        seen = []
        value, _, _, observed = run(env, inp, service(1, seen))
        assert value != 0 and not seen and [o[0] for o in observed] == ["hash_is_valid"], (value, seen, observed)
