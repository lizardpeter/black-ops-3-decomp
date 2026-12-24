"""P0098 (B0149): the game's and DemonWare's cryptography is libtomcrypt 1.18.2's on libtommath 1.3.0.

The exe's own callers and functions run around both versions: a small driver makes a list of calls in one run, and for the
enhanced the exe's functions go on in the DLL's. Python (hashlib, and the arithmetic below) says what is right.
- hashes in pieces, hash_memory by the index the exe's table gives, and the machine id's HMAC;
- AES-CTR in pieces, as fastfiles are read;
- RSA: a key read, its bits counted by the exe's own libtommath (142D0C800 does), signatures good and damaged; what is
  encrypted for a key opens with its private half; everything allocated is freed;
- players' sessions, through DemonWare's own class (bdECCKey): the right public keys and secrets, the same in both
  directions between the original and the enhanced; damaged, off the curve, out of range and private keys are refused;
  a key takes the room the game has for one;
- the publisher's files' signatures on P-192, with the four keys in the exe.
"""
import hashlib
import hmac
import random
import struct

import unicorn.x86_const as X
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

import x64_driver
from exe_callers import MEMCMP, STRCMP, Heap, memcmp, redirects, strcmp
from harness import SCRATCH

LIBRARY = ("md5_init", "md5_process", "md5_done", "sha1_init", "sha1_process", "sha1_done", "hash_memory", "hmac_init", "hmac_process",
           "hmac_done", "ctr_start", "ctr_encrypt", "rsa_import", "rsa_free", "rsa_encrypt_key", "rsa_verify_hash", "yarrow_start",
           "yarrow_add_entropy", "yarrow_ready", "ecc_make_key", "ecc_export", "ecc_import", "ecc_free", "ecc_shared_secret", "ecc_verify_hash",
           "error_to_string")
REGISTER_HASH, FIND_HASH, REGISTER_CIPHER, FIND_CIPHER = 0x1429F6290, 0x1429F7BF0, 0x1429F7B00, 0x1429F3630
REGISTER_PRNG, FIND_PRNG, CTR_JUMP = 0x1429F8E50, 0x1429F8AC0, 0x1429F7C40
DESC = {"sha1": 0x142DECA20, "sha256": 0x142DE82E0, "tiger": 0x142DECAA0, "aes": 0x142DE8490, "sprng": 0x142DEC9D0}
LTM_DESC, LTC_MP, COUNT_BITS = 0x142DE8150, 0x15A407840, 0x1429F3850
KEY_INIT, KEY_EXPORT, KEY_SECRET, KEY_FREE, LOG = 0x142D0E5A0, 0x142D0E230, 0x142D0E340, 0x142D0E200, 0x1429C3A20
DEMONWARE_ALLOCATOR, TRULY_RANDOM, TRULY_RANDOM_READ = 0x1435A55F8, 0x15A123908, 0x14297C580

DRIVER = r"""
typedef unsigned long long u64;
typedef struct { u64 (*fn)(u64, u64, u64, u64, u64, u64, u64, u64, u64, u64); u64 a[10], result; } Call;
int Run(Call *c, int n) { for (int i = 0; i < n; i++, c++)
    c->result = c->fn(c->a[0], c->a[1], c->a[2], c->a[3], c->a[4], c->a[5], c->a[6], c->a[7], c->a[8], c->a[9]); return n; }
"""
AREA, AREA_SIZE = 0x74000000, 0x1000000  # not rolled back after a call
CALLS, DATA, HEAP = AREA, AREA + 0x10000, AREA + 0x400000


class Script:
    """Calls to functions of the exe in one run, and the memory they share."""
    def __init__(self, env, enhanced):
        self.env, self.enhanced, self.calls, self.at, self.blocks = env, enhanced, [], DATA, []
        self.heap, self.drawn, self.logged, self.fakes = Heap(HEAP, AREA + AREA_SIZE - HEAP), [], [], {}
        mu = env.machine.mu
        if not any(low <= AREA <= high for low, high, _ in mu.mem_regions()):
            mu.mem_map(AREA, AREA_SIZE)

    def data(self, content):
        """Memory with this in it, and 0xCC after it."""
        at, self.at = self.at, self.at + len(content) + 47 & ~15
        self.blocks.append((at, bytes(content)))
        return at

    def call(self, fn, *args):
        self.calls.append((self.env.original(fn) if isinstance(fn, str) else fn, [a & (1 << 64) - 1 for a in args]))
        return len(self.calls) - 1

    def read(self, at, n):
        return bytes(self.env.machine.mu.mem_read(at, n))

    def run(self, seed=0):
        env, mu, m = self.env, self.env.machine.mu, self.env.machine
        entered = []

        def draw(n):
            self.drawn.append(hashlib.shake_128(f"{seed} {len(self.drawn)}".encode()).digest(n))
            return self.drawn[-1]

        def random_bytes(size):
            return lambda mu: (m._emulated_write(mu.reg_read(X.UC_X86_REG_RDX), draw(mu.reg_read(size) & 0xFFFFFFFF)), 0)[1]
        fakes = {at: fn for name, fn in {**self.heap.fakes(), "bcrypt.dll!BCryptGenRandom": random_bytes(X.UC_X86_REG_R8),
                                         TRULY_RANDOM_READ: random_bytes(X.UC_X86_REG_R8), MEMCMP: memcmp, STRCMP: strcmp,
                                         LOG: lambda mu: self.logged.append(1) or 0}.items() for at in env.at(name)}

        def sha256(mu):  # bdHashSHA256::hash is Windows' own
            read = [mu.reg_read(r) for r in (X.UC_X86_REG_RDX, X.UC_X86_REG_R8, X.UC_X86_REG_R9)]
            m._emulated_write(read[2], hashlib.sha256(self.read(read[0], read[1] & 0xFFFFFFFF)).digest())
            return 1
        fakes[0x142D0F670] = sha256
        fakes.update({at: fn for name, fn in self.fakes.items() for at in env.at(name)})
        code, entry = x64_driver.build(DRIVER, "Run")

        def setup(w):
            w.write(SCRATCH, code)
            w.write(LTC_MP, bytes(mu.mem_read(LTM_DESC, 0x168)))  # the game does this in many places
            stubs = [m.import_stub(f"api-ms-win-crt-heap-l1-1-0.dll!{n}") for n in ("malloc", "free", "realloc")]
            w.write(DEMONWARE_ALLOCATOR, struct.pack("<3Q", *stubs))
            w.write(TRULY_RANDOM, struct.pack("<Q", AREA))
            mu.mem_write(DATA, b"\xCC" * (self.at - DATA + 64))
            for at, content in self.blocks:
                mu.mem_write(at, content)
            for i, (fn, args) in enumerate(self.calls):
                mu.mem_write(CALLS + 96 * i, struct.pack("<12Q", fn, *(args + [0] * 10)[:10], 0))
        mu.ctl_flush_tb()
        at = redirects(env, LIBRARY) if self.enhanced else {}
        for name in LIBRARY:
            at[env.dll.exports[name]] = lambda mu: entered.append(1)
        assert len(self.calls) * 96 <= DATA - CALLS
        got = m.call(SCRATCH + entry, [CALLS, len(self.calls)], "int", setup, fakes, at=at, limit=0)
        assert got[0] == len(self.calls), got[0]
        assert bool(entered) == self.enhanced, "the wrong library ran"
        self.results = [struct.unpack("<i", self.read(CALLS + 96 * i + 88, 4))[0] for i in range(len(self.calls))]
        for at, content in self.blocks:
            end = at + len(content)
            assert self.read(end, 16) == b"\xCC" * 16, f"wrote past the end of a block of {len(content)} bytes"
        return self.results


def both(env, build, seed=0):
    out = []
    for enhanced in (False, True):
        s = Script(env, enhanced)
        check = build(s)
        s.run(seed)
        out.append(check())
        assert not s.heap.live, "memory kept"
    return out


# ---- hashes -------------------------------------------------------------------------------------------------------------
def md5_desc(env):
    if not hasattr(md5_desc, "at"):
        exe = bytes(env.machine.mu.mem_read(0x142DE8000, 0x8000))
        md5_desc.at = 0x142DE8000 + next(i for i in range(0, len(exe) - 0x80, 8) if exe[i:i + 8] == struct.pack("<Q", 0x142DEC9C0))
    return md5_desc.at


def hashes(env, s, inputs):
    checks, small = [], []
    for name in ("tiger", "sha1", "md5", "sha256"):
        s.call(REGISTER_HASH, md5_desc(env) if name == "md5" else DESC[name])
        s.call(FIND_HASH, s.data(name.encode() + b"\0"))
    for data in inputs:
        at = s.data(data)
        for kind, size in (("md5", 16), ("sha1", 20)):
            state, out = s.data(bytes(0xD0)), s.data(bytes(size))
            s.call(kind + "_init", state)
            for k in range(0, len(data), 37):
                s.call(kind + "_process", state, at + k, min(37, len(data) - k))
            s.call(kind + "_done", state, out)
            checks.append((kind, data, out, size))
        for index, (kind, size) in enumerate((("tiger", 24), ("sha1", 20), ("md5", 16), ("sha256", 32))):
            out = s.data(bytes(size))
            s.call("hash_memory", index, at, len(data), out, s.data(struct.pack("<I", 64)))
            checks.append((kind, data, out, size))
            small.append(s.call("hash_memory", index, at, len(data), out, s.data(struct.pack("<I", size - 1))))
    small.append(s.call("hash_memory", 9, s.data(b"x"), 1, s.data(bytes(64)), s.data(struct.pack("<I", 64))))

    def check():
        assert s.results[:8:2] == [0, 1, 2, 3] == s.results[1:8:2]
        assert [s.results[i] for i in small] == [6] * (len(small) - 1) + [11]
        made = [(kind, data, s.read(out, size)) for kind, data, out, size in checks]
        for kind, data, got in made:
            assert kind == "tiger" or got == hashlib.new(kind, data).digest(), (s.enhanced, kind, len(data))
        return made
    return check


def test_crypto_hashes(env):
    r = random.Random(1)
    inputs = [r.randbytes(n) for n in (0, 1, 55, 56, 63, 64, 65, 119, 128, 1000)]
    old, new = both(env, lambda s: hashes(env, s, inputs))
    assert old == new


def test_crypto_hmac(env):
    r = random.Random(2)

    def build(s):
        s.call(REGISTER_HASH, DESC["sha1"])
        s.call(REGISTER_HASH, DESC["sha256"])
        outs = []
        for key, parts in cases:
            for index, kind in enumerate(("sha1", "sha256")):
                state, out, size = s.data(bytes(0x1B0)), s.data(bytes(32)), s.data(struct.pack("<I", 32))
                calls = [s.call("hmac_init", state, index, s.data(key), len(key))]
                calls += [s.call("hmac_process", state, s.data(p), len(p)) for p in parts]
                calls.append(s.call("hmac_done", state, out, size))
                outs.append((kind, key, parts, out, size, calls))

        def check():
            for kind, key, parts, out, size, calls in outs:
                want = hmac.new(key, b"".join(parts), kind).digest()
                assert all(s.results[c] == 0 for c in calls), (s.enhanced, kind, [s.results[c] for c in calls])
                assert struct.unpack("<I", s.read(size, 4))[0] == len(want)
                assert s.read(out, len(want)) == want, (s.enhanced, kind, len(key))
        return check
    cases = [(r.randbytes(20), [r.randbytes(6), b"DESKTOP-1"]), (r.randbytes(64), [b"a" * 200]), (r.randbytes(100), [b"", b"x"])]
    both(env, build)


def test_crypto_fastfile_cipher(env):
    """DB_DecompressIOStream: AES-256, a counter with its low end first, whole blocks and what is left."""
    r = random.Random(3)
    iv, data = r.randbytes(16), r.randbytes(3000)

    def right(key):
        n = int.from_bytes(iv, "little")
        blocks = b"".join(((n + i) % 2 ** 128).to_bytes(16, "little") for i in range(len(data) // 16 + 1))
        e = Cipher(algorithms.AES(key), modes.ECB()).encryptor()
        return bytes(a ^ b for a, b in zip(data, e.update(blocks)))

    def build(s):
        made = [s.call(REGISTER_CIPHER, DESC["aes"]), s.call(FIND_CIPHER, s.data(b"aes\0"))]
        outs = []
        for size in (32, 16, 24):
            key = bytes(range(size))
            state, at = s.data(bytes(1040)), s.data(data)
            made.append(s.call("ctr_start", 0, s.data(iv), s.data(key), size, 0, 0, state))
            done = 0
            for n in (16, 1, 100, 1000, 7, 3000 - 1124):
                made.append(s.call(CTR_JUMP, at + done, at + done, n, state))  # in place
                done += n
            outs.append((key, at))
        refused = [s.call("ctr_start", i, s.data(iv), s.data(bytes(32)), 32, 0, 0, s.data(bytes(1040))) for i in (1, 32, -1)]

        def check():
            assert not any(s.results[c] for c in made) and [s.results[c] for c in refused] == [10] * 3
            for key, at in outs:
                assert s.read(at, len(data)) == right(key), (s.enhanced, len(key))
        return check
    both(env, build)


# ---- RSA ----------------------------------------------------------------------------------------------------------------
def mgf(seed, n, kind):
    return b"".join(hashlib.new(kind, seed + struct.pack(">I", i)).digest() for i in range(n // 20 + 1))[:n]


def xor(a, b):
    return bytes(x ^ y for x, y in zip(a, b))


def pss(key, digest, salt, kind="sha256"):
    """A signature as Activision's: PKCS #1 v2.1 PSS of a digest of any length."""
    numbers = key.private_numbers()
    n, d = numbers.public_numbers.n, numbers.d
    size, bits = (n.bit_length() + 6) // 8, n.bit_length() - 1
    inner = hashlib.new(kind, bytes(8) + digest + salt).digest()
    block = bytes(size - len(salt) - len(inner) - 2) + b"\1" + salt
    masked = bytearray(xor(block, mgf(inner, len(block), kind)))
    masked[0] &= 0xFF >> 8 * size - bits
    return pow(int.from_bytes(bytes(masked) + inner + b"\xBC", "big"), d, n).to_bytes((n.bit_length() + 7) // 8, "big")


def public(key):
    return key.public_key().public_bytes(Encoding.DER, PublicFormat.PKCS1)


def test_crypto_rsa_signatures(env):
    r = random.Random(4)
    keys = [rsa.generate_private_key(65537, bits) for bits in (2048, 1024)]
    digest = r.randbytes(20)  # the loader signs 20 bytes with SHA-256 inside
    text = r.randbytes(77)

    def build(s):
        s.call(REGISTER_HASH, DESC["sha256"])
        zeros, good, bad, sizes, ones, nots = [], [], [], [], [], []
        for key in keys:
            size = key.key_size // 8
            at, sig = s.data(bytes(72)), pss(key, digest, b"saltsalt")
            zeros.append(s.call("rsa_import", s.data(public(key)), len(public(key)), at))
            stat = s.data(b"\xFF" * 4)
            zeros.append(s.call("rsa_verify_hash", s.data(sig), size, s.data(digest), 20, 0, 8, stat, at))
            good.append(stat)
            for wrong, d, salt, n in ((sig[:-1] + bytes([sig[-1] ^ 1]), digest, 8, size), (sig, digest[:-1] + b"\0", 8, size), (sig, digest, 9, size),
                                      (sig, digest, 0, size), (bytes(size), digest, 8, size), (sig, digest, 8, size - 1), (b"\xFF" * size, digest, 8, size),
                                      (pss(key, digest, b"saltsalt", "sha1"), digest, 8, size)):
                stat = s.data(b"\xFF" * 4)
                bad.append((s.call("rsa_verify_hash", s.data(wrong), n, s.data(d), 20, 0, salt, stat, at), stat))
            s.call("rsa_free", at)
            # DemonWare's class: the exe's own libtommath counts the key's bits, and it hashes the data itself
            own = s.data(bytes(0x58))
            ones.append(s.call(0x142D0C800, own, s.data(public(key)), len(public(key))))
            sizes.append((own + 0x50, size))
            sig = pss(key, hashlib.sha256(text).digest(), b"")
            ones.append(s.call(0x142D0C9B0, own, s.data(sig), s.data(text), len(text)))
            nots.append(s.call(0x142D0C9B0, own, s.data(sig), s.data(text + b"1"), len(text) + 1))
            s.call(0x142D0C7F0, own)
        refused = s.call("rsa_import", s.data(b"\x30\x03\x02\x01"), 4, s.data(bytes(72)))

        def check():
            assert not any(s.results[c] for c in zeros), [s.results[c] for c in zeros]
            assert all(s.read(at, 4) == b"\1\0\0\0" for at in good), (s.enhanced, "a good signature refused")
            assert all(s.read(at, 4) == bytes(4) for _, at in bad), (s.enhanced, "a bad signature taken")
            assert all(s.results[c] & 0xFF == 1 for c in ones) and not any(s.results[c] & 0xFF for c in nots), (s.enhanced, [s.results[c] for c in ones + nots])
            assert all(struct.unpack("<I", s.read(at, 4))[0] == size for at, size in sizes), "the bits of a key"
            assert s.results[refused] != 0
        return check
    both(env, build)


def test_crypto_machine_id(env):
    """141FA6CF0 encrypts it with RSA-OAEP for Activision's key."""
    key = rsa.generate_private_key(65537, 2048)
    numbers = key.private_numbers()
    text = b"0x00112233,00:11:22:33:44:55,PC,peter\n"

    def build(s):
        found = [s.call(REGISTER_PRNG, DESC["sprng"]), s.call(FIND_PRNG, s.data(b"sprng\0")), s.call(REGISTER_HASH, DESC["sha1"])]
        at, out, size, small = s.data(bytes(72)), s.data(bytes(256)), s.data(struct.pack("<I", 256)), s.data(struct.pack("<I", 255))
        done = [s.call("rsa_import", s.data(public(key)), len(public(key)), at)]
        label, plain = s.data(b"machineid"), s.data(text)
        no_room = s.call("rsa_encrypt_key", plain, len(text), out, small, label, 9, 0, 0, 0, at)
        done.append(s.call("rsa_encrypt_key", plain, len(text), out, size, label, 9, 0, 0, 0, at))
        long = s.call("rsa_encrypt_key", s.data(bytes(256)), 256, out + 0, s.data(struct.pack("<I", 256)), label, 9, 0, 0, 0, at)
        s.call("rsa_free", at)

        def check():
            assert not any(s.results[c] for c in found + done) and s.results[no_room] == 6 and s.results[long] != 0
            n = numbers.public_numbers.n
            block = pow(int.from_bytes(s.read(out, 256), "big"), numbers.d, n).to_bytes(256, "big")
            seed = xor(block[1:21], mgf(block[21:], 20, "sha1"))
            data = xor(block[21:], mgf(seed, 235, "sha1"))
            assert block[0] == 0 and data[:20] == hashlib.sha1(b"machineid").digest() and data[20:].lstrip(b"\0") == b"\1" + text, s.enhanced
            return seed
        return check
    for enhanced in (True,):  # the exe's own draws from CryptoAPI, which isn't here
        s = Script(env, enhanced)
        check = build(s)
        s.run()
        assert check() in b"".join(s.drawn) and not s.heap.live


# ---- elliptic curves ----------------------------------------------------------------------------------------------------
class Curve:
    def __init__(self, p, b, n, g):
        self.p, self.b, self.n, self.g = p, b, n, g

    def add(self, a, b):
        if a is None or b is None:
            return a or b
        if a[0] == b[0]:
            if (a[1] + b[1]) % self.p == 0:
                return None
            slope = (3 * a[0] * a[0] - 3) * pow(2 * a[1], -1, self.p)
        else:
            slope = (b[1] - a[1]) * pow(b[0] - a[0], -1, self.p)
        x = (slope * slope - a[0] - b[0]) % self.p
        return x, (slope * (a[0] - x) - a[1]) % self.p

    def times(self, k, a=None):
        a, out = a or self.g, None
        while k:
            if k & 1:
                out = self.add(out, a)
            a, k = self.add(a, a), k >> 1
        return out


P224 = Curve(2 ** 224 - 2 ** 96 + 1, 0xB4050A850C04B3ABF54132565044B0B7D7BFD8BA270B39432355FFB4,
             0xFFFFFFFFFFFFFFFFFFFFFFFFFFFF16A2E0B8F03E13DD29455C5C2A3D,
             (0xB70E0CBD6BB4BF7F321390B94A03C1D356C21122343280D6115C1D21, 0xBD376388B5F723FB4C22DFE6CD4375A05A07476444D5819985007E34))
P192 = Curve(2 ** 192 - 2 ** 64 - 1, 0x64210519E59C80E70FA7E9AB72243049FEB8DEECC146B9B1,
             0xFFFFFFFFFFFFFFFFFFFFFFFF99DEF836146BC9B1B4D22831,
             (0x188DA80EB03090F67CBF20EB43A18800F4FF0AFD82FF1012, 0x07192B95FFC8DA78631011ED6B24CDD573F977A11E794811))


def der(tag, body):
    size = bytes([len(body)]) if len(body) < 128 else bytes([0x81, len(body)])
    return bytes([tag]) + size + body


def number(v):
    return der(2, v.to_bytes(v.bit_length() // 8 + 1, "big", signed=True))


def packet(x, y, size=28, private=None, flags=None):
    """A key as ecc_export writes it, and as the game sends it: 100 bytes, zeros after it."""
    bits = b"\x07" + (bytes([0x80]) if private is not None else b"\0") if flags is None else flags
    return der(0x30, der(3, bits) + number(size) + number(x) + number(y) + (b"" if private is None else number(private))).ljust(100, b"\0")


def exchange(env, enhanced, seed, theirs):
    """(what our key was drawn from, our packet, [(accepted, secret)] for each of `theirs`)"""
    s = Script(env, enhanced)
    key, ours, size = s.data(bytes(0x30)), s.data(bytes(100)), s.data(struct.pack("<I", 100))
    made = [s.call(KEY_INIT, key), s.call(KEY_EXPORT, key, ours, size)]
    answers = []
    for p in theirs:
        out = s.data(b"\xEE" * 28)
        answers.append((s.call(KEY_SECRET, key, s.data(p), 100, out, 28), out))
    s.call(KEY_FREE, key)
    s.run(seed)
    assert [s.results[c] & 0xFF for c in made] == [1, 1] and s.read(size, 4) == b"\x64\0\0\0"
    if enhanced:
        assert not s.heap.live, "memory kept"
    return s.drawn[-1], s.read(ours, 100), [(s.results[c] & 0xFF, s.read(out, 28)) for c, out in answers]


def test_crypto_sessions(env):
    r = random.Random(140)
    for seed in range(3):
        peers = [r.randrange(1, P224.n) for _ in range(2)] + [1, 2, P224.n - 1]
        points = [P224.times(k) for k in peers]
        drawn, ours, answers = exchange(env, True, seed, [packet(*p) for p in points])
        private = int.from_bytes(drawn, "big") % P224.n
        assert ours == packet(*P224.times(private)), (seed, ours.hex())
        for point, answer in zip(points, answers):
            assert answer == (1, P224.times(private, point)[0].to_bytes(28, "big")), (seed, point)
    first = {e: exchange(env, e, 7 + e, [])[1] for e in (False, True)}
    secrets = {e: exchange(env, e, 7 + e, [first[not e]])[2][0] for e in (False, True)}  # an original player and this one
    assert first[False] != first[True] and secrets[False] == secrets[True] and secrets[True][0] == 1, secrets


def test_crypto_sessions_refuse(env):
    x, y = P224.times(12345)
    good = packet(x, y)
    n = good[1] + 2
    bad = [bytes(100), packet(x, y + 1), packet(x + P224.p, y), packet(x, y - P224.p), packet(x, y, 27), packet(x, y, 24), packet(0, 0), packet(-x, y),
           packet(x, y, private=5), good[:n] + b"\1" + bytes(99 - n), packet(x, y, flags=b"\0"), b"\x30\x7F" + good[2:], packet(*P192.times(5), 24),
           good[:10] + b"\x84\xFF\xFF\xFF\xFF" + good[15:],  # lengths that wrap around (der_lengths.c)
           *(b"\x30\x84\xFF\xFF\xFF" + bytes([k]) + good[2:96] for k in (0xFF, 0xFA, 0xF0)),
           *(good[:9] + b"\x84\xFF\xFF\xFF" + bytes([k]) + good[14:] for k in (0xFF, 0xF8)),
           *(good[:10] + b"\x84\xFF\xFF\xFF" + bytes([k]) + good[15:] for k in (0xF0, 0xF8))]
    r = random.Random(5)
    for _ in range(12):
        b = bytearray(good)
        b[r.randrange(n)] ^= 1 << r.randrange(8)
        bad.append(bytes(b))
    _, _, answers = exchange(env, True, 1, [good] + bad + [good])
    assert answers[0][0] == answers[-1][0] == 1 and answers[0] == answers[-1]
    assert all(a == (0, b"\xEE" * 28) for a in answers[1:-1]), [i for i, a in enumerate(answers[1:-1]) if a[0]]


def test_crypto_publisher_signatures(env):
    """LiveStorage_VerifyPublisherFile: a key of the exe's, a Tiger hash and a signature of two numbers."""
    r = random.Random(6)
    private, digest = r.randrange(1, P192.n), r.randbytes(24)
    k = r.randrange(1, P192.n)
    x = P192.times(k)[0] % P192.n
    y = pow(k, -1, P192.n) * (int.from_bytes(digest, "big") + x * private) % P192.n
    sig = der(0x30, number(x) + number(y))
    own = packet(*P192.times(private), 24)[:66]
    exe = [bytes(env.machine.mu.mem_read(a, 63)) for a in (0x14310C4A0, 0x14310C4E0, 0x14310C520, 0x14310C560)]

    def build(s):
        zeros = []
        for data in exe:  # as they are
            key = s.data(bytes(0x28))
            zeros += [s.call("ecc_import", s.data(data), 63, key)]
            s.call("ecc_free", key)
        key = s.data(bytes(0x28))
        zeros.append(s.call("ecc_import", s.data(own), len(own), key))
        good, bad = s.data(b"\xFF" * 4), []
        zeros.append(s.call("ecc_verify_hash", s.data(sig), len(sig), s.data(digest), 24, good, key))
        for wrong, d in ((der(0x30, number(x) + number(y ^ 1)), digest), (sig, digest[:-1] + bytes([digest[-1] ^ 1])), (der(0x30, number(0) + number(y)), digest),
                         (der(0x30, number(x) + number(0)), digest), (der(0x30, number(x + P192.n) + number(y)), digest), (bytes(20), digest), (sig[:-1], digest)):
            stat = s.data(b"\xFF" * 4)
            s.call("ecc_verify_hash", s.data(wrong), len(wrong), s.data(d), 24, stat, key)
            bad.append(stat)
        s.call("ecc_free", key)

        def check():
            assert not any(s.results[c] for c in zeros), (s.enhanced, [s.results[c] for c in zeros])
            assert s.read(good, 4) == b"\1\0\0\0" and all(s.read(b, 4) == bytes(4) for b in bad), (s.enhanced, [s.read(b, 4) for b in bad])
        return check
    both(env, build)
