"""Hand-written cases for libs/DemonWareGDK/external/libtomcrypt/src/pk/rsa/rsa_verify_hash.c.

rsa_verify_hash's callees are faked for both runs and record their arguments: hash_is_valid (any result),
libTomCryptMalloc (a buffer or none) and libTomCryptFree, pkcs_1_pss_decode (any result; it writes the stat), and the
three math-descriptor entries it calls through ltc_mp (count_bits, unsigned_size, rsa_me: each pointed at a fake).
rsa_me writes a decrypted block and a length smaller than the signature, so pkcs_1_pss_decode must get that length.
Inputs cover: an invalid hash, a key whose size isn't the signature's (including sizes equal in the low 32 bits
only), no memory, rsa_me failing, and pss_decode answering valid, invalid or an error, with odd hash lengths and
salt lengths, and junk in the upper halves of the 32-bit arguments (only the low halves count). The stat and the
fakes' arguments (the pointers included: the heap is laid out the same for both runs) are compared.

Mutation check: see the commit adding this file.
"""
import random
import struct

from harness import SCRATCH, _MACHINES, program_write
from test_bdHTTPWorkerWinHTTP import arg

VERIFY = "rsa_verify_hash"
LTC_MP = 0x15A407840
FAKES = SCRATCH + 0xFF000  # fake code addresses for the descriptor entries (hooked, never run)
COUNT_BITS, UNSIGNED_SIZE, RSA_ME = FAKES, FAKES + 0x10, FAKES + 0x20
BUFFER = SCRATCH + 0xF0000
N = 0x5A5A5A5A12345678


def record(mu, *what):
    _MACHINES[id(mu)].observed.append(what)


def inputs():
    r = random.Random(331)
    out = []
    for i in range(240):
        siglen = r.choice([0x100, 0x80, 0x200, 1, 0, 0x80000100])
        k = i % 8
        valid = 0 if k else r.choice([11, 1, -1])
        size = siglen if k != 1 else r.choice([siglen + 1, siglen - 1, siglen + (1 << 32), 0])
        malloc = 0 if k == 2 else BUFFER
        me = 0 if k != 3 else r.choice([16, 1, -1, 7])
        pss = r.choice([0, 0, 0, 7, 16, 21])
        stat = r.choice([0, 1, 2])
        x = r.randint(1, max(1, min(siglen, 0x200)))
        bits = r.choice([2048, 2047, 1024, 0])
        sig = r.randbytes(max(min(siglen, 0x200), 1))
        hashlen = r.choice([16000, 32, 20, 0, 7])
        hash_ = r.randbytes(max(hashlen, 1))
        hash_idx = r.choice([5, 0, 31, 32, -1])
        saltlen = r.choice([8, 0, 32, 0x7FFFFFFF])
        junk = r.getrandbits(32) << 32
        stat_buf = struct.pack("<i", r.choice([0x7EADBEEF, 1, -1]))
        key = struct.pack("<i", r.randint(0, 3)) + bytes(4) + struct.pack("<8Q", *[N + j for j in range(8)])
        out.append({
            "args": [sig, siglen | junk, hash_, hashlen | junk, hash_idx & 0xFFFFFFFF | junk, saltlen | junk, stat_buf,
                     key],
            "setup": lambda w: (w.u64(LTC_MP + 0x68, COUNT_BITS), w.u64(LTC_MP + 0x88, UNSIGNED_SIZE),
                                w.u64(LTC_MP + 0x160, RSA_ME)),
            "fakes": fakes(valid, bits, size, malloc, me, x, pss, stat),
        })
    return out


def fakes(valid, bits, size, malloc, me, x, pss, stat):
    def hash_is_valid(mu):
        record(mu, "hash_is_valid", arg(mu, 0) & 0xFFFFFFFF)
        return valid

    def count_bits(mu):
        record(mu, "count_bits", arg(mu, 0))
        return bits

    def unsigned_size(mu):
        record(mu, "unsigned_size", arg(mu, 0))
        return size

    def libtom_malloc(mu):
        record(mu, "malloc", arg(mu, 0))
        return malloc

    def libtom_free(mu):
        record(mu, "free", arg(mu, 0))

    def rsa_me(mu):
        args = [arg(mu, i) for i in range(6)]
        outlen = struct.unpack("<I", bytes(mu.mem_read(args[3], 4)))[0]
        record(mu, "rsa_me", args[0], args[1] & 0xFFFFFFFF, args[2], outlen, args[4] & 0xFFFFFFFF, args[5])
        if me == 0:
            mu.mem_write(args[2], bytes(range(256))[:16])
            program_write(mu, args[3], struct.pack("<I", x))
        return me

    def pss_decode(mu):
        args = [arg(mu, i) for i in range(8)]
        record(mu, "pss", args[0], args[1] & 0xFFFFFFFF, args[2], args[3] & 0xFFFFFFFF, args[4] & 0xFFFFFFFF,
               args[5] & 0xFFFFFFFF, args[6] & 0xFFFFFFFF, args[7], bytes(mu.mem_read(args[2], 16)))
        mu.mem_write(args[7], struct.pack("<i", stat))
        return pss

    return {"hash_is_valid": hash_is_valid, "libTomCryptMalloc": libtom_malloc, "libTomCryptFree": libtom_free,
            "pkcs_1_pss_decode": pss_decode, COUNT_BITS: count_bits, UNSIGNED_SIZE: unsigned_size, RSA_ME: rsa_me}


CASES = [{"symbol": VERIFY, "ret": "int", "inputs": inputs()}]
