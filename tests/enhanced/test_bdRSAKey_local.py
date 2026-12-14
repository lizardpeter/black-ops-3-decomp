"""P0054: bdRSAKey::verifySignatureSHA256 accepts only replies the local Demonware service produced.

The enhanced method looks up T7LocalDemonwareVerifyReply in winhttp.dll (GetModuleHandleA, GetProcAddress, both faked)
and returns what it says for (signature, key size, body, body size). Checked: no winhttp.dll, or one without the
export, refuses without asking anything; with the service, the answer is the service's, and the service sees the
caller's signature and body pointers, the key's size (this + 0x50) and the body size; a key of size 0 is refused
without asking. Nothing the method is given is written.
"""
import struct

from test_bdHTTPWorkerWinHTTP import arg

VERIFY = "?verifySignatureSHA256@bdRSAKey@@QEAA_NPEBE0I@Z"
MODULE = "kernel32.dll!GetModuleHandleA"
PROC = "kernel32.dll!GetProcAddress"
WINHTTP = 0x7FFA_0000_0000
SERVICE = 0x142D0C9B0  # any hookable address stands in for the service's export


def key(size):
    return bytes(0x50) + struct.pack("<i", size) + bytes(12)


def run(env, found, export, answer, size=256):
    seen = []

    def get_module(mu):
        name = bytes(mu.mem_read(arg(mu, 0), 16)).split(b"\0")[0]
        return WINHTTP if found and name.lower() == b"winhttp.dll" else 0

    def get_proc(mu):
        name = bytes(mu.mem_read(arg(mu, 1), 40)).split(b"\0")[0]
        return SERVICE if export and arg(mu, 0) == WINHTTP and name == b"T7LocalDemonwareVerifyReply" else 0

    def service(mu):
        seen.append((bytes(mu.mem_read(arg(mu, 0), 4)), arg(mu, 1) & 0xFFFFFFFF,
                     bytes(mu.mem_read(arg(mu, 2), 4)), arg(mu, 3) & 0xFFFFFFFF))
        return answer

    signature, body = b"SIGN" + bytes(252), b"{}\0\0"
    value, buffers, writes, _ = env.call(VERIFY, [key(size), signature, body, 2], ret="char",
                                         fakes={MODULE: get_module, PROC: get_proc, SERVICE: service})
    assert buffers == [key(size), signature, body] and not writes, (buffers, writes)
    return value, seen


def test_only_the_local_service_decides(env):
    assert run(env, False, False, 1) == (0, [])
    assert run(env, True, False, 1) == (0, [])
    assert run(env, True, True, 1) == (1, [(b"SIGN", 256, b"{}\0\0", 2)])
    assert run(env, True, True, 0) == (0, [(b"SIGN", 256, b"{}\0\0", 2)])
    assert run(env, True, True, 1, size=0) == (0, [])
