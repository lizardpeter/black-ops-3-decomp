"""P0078 (B0144): the game's zlib is 1.4's.

The exe's own callers run with the replacements inside (exe_callers.redirects), and against the original:
- 142393D30 (messages, stats) inflates the same streams to the same bytes, raw and zlib, for every level and strategy,
  and refuses the same damaged, cut-off and too large ones, without writing past the output;
- 142393C40 packs data that both versions, and another zlib, unpack;
- a driver steps a stream in small pieces, as the fastfile reader does, and sees the same results, counts and bytes;
- every block a stream allocates is freed once, and running out of memory is refused.
"""
import random
import struct
import zlib

import x64_driver
from exe_callers import Heap, redirects
from harness import SCRATCH

INFLATE = ("inflateInit2_", "inflate", "inflateEnd")
DEFLATE = ("deflateInit2_", "deflate", "deflateEnd")
AREA, AREA_SIZE = SCRATCH + 0x80000, 0x70000
GUARD = b"\xCC" * 64


def samples():
    r = random.Random(3)
    text = b"".join(b"%s %d\n" % (r.choice((b"weapon", b"player", b"score", b"map mp_sector")), r.randrange(5000)) for _ in range(1500))
    return [b"", b"a", bytes(5000), text, r.randbytes(4000), text[:3000] + r.randbytes(3000) + bytes(3000)]


def pack(data, bits, level=9, strategy=0):
    c = zlib.compressobj(level, zlib.DEFLATED, bits, 9, strategy)
    return c.compress(data) + c.flush()


def one_shot(env, va, data, cap, bits, heap, at=None):
    """142393D30 or 142393C40 (src, srcLen, dst, dstCap, windowBits)."""
    heap.start()
    hooks = {at: fn for name, fn in heap.fakes().items() for at in env.at(name)}
    got = env.machine.call(va, [data + b"\xEE" * 8, len(data), b"\xCC" * cap + GUARD, cap, bits & 0xFFFFFFFF], "int", None, hooks, at=at, limit=60_000_000)
    assert not isinstance(got[0], str), got[0]
    out = got[1][1]
    assert out[cap:] == GUARD, "wrote past the output"
    assert not heap.live, "memory not freed"
    return got[0], out[:cap]


def both(env, names, run):
    return run(None), run(redirects(env, names))


def test_zlib_inflate_messages(env):
    heap, n = Heap(AREA, AREA_SIZE), 0
    for data in samples():
        for bits in (-13, -15, 15):
            for level, strategy in ((1, 0), (9, 0), (0, 0), (6, zlib.Z_FIXED), (6, zlib.Z_HUFFMAN_ONLY), (6, zlib.Z_RLE)):
                packed = pack(data, bits, level, strategy)
                want, got = both(env, INFLATE, lambda at: one_shot(env, 0x142393D30, packed, len(data) + 32, bits, heap, at))
                assert got == want and got[0] == len(data) and got[1][:len(data)] == data, (len(data), bits, level, strategy)
                n += 1
    assert n == 108


def test_zlib_inflate_refuses(env):
    heap, r = Heap(AREA, AREA_SIZE), random.Random(5)
    data = samples()[3][:4000]
    refused = 0
    for bits in (-13, 15):
        packed = pack(data, bits)
        bad = [packed[:k] for k in (0, 1, 7, len(packed) // 2, len(packed) - 1)]
        for _ in range(40):
            b = bytearray(packed)
            for _ in range(r.randrange(1, 4)):
                b[r.randrange(len(b))] ^= 1 << r.randrange(8)
            bad.append(bytes(b))
        for b in bad:
            (want, _), (got, _) = both(env, INFLATE, lambda at: one_shot(env, 0x142393D30, b, 4096, bits, heap, at))
            assert got == want, (bits, got, want)
            refused += got == 0
        (want, _), (got, _) = both(env, INFLATE, lambda at: one_shot(env, 0x142393D30, packed, 3999, bits, heap, at))
        assert got == want == 0, "too large for the output"
    assert refused >= 40, refused


def test_zlib_deflate(env):
    heap = Heap(AREA, AREA_SIZE)
    for data in samples():
        for bits in (-13, -15, 13, 15):
            (a, old), (b, new) = both(env, DEFLATE, lambda at: one_shot(env, 0x142393C40, data, len(data) + 200, bits, heap, at))
            assert zlib.decompress(old[:a], bits) == zlib.decompress(new[:b], bits) == data, (len(data), bits)
            assert b <= a + a // 50 + 8, (len(data), bits, a, b)
            back = one_shot(env, 0x142393D30, new[:b], len(data) + 32, bits, heap)  # the original reads the new one's
            assert back[0] == len(data) and back[1][:len(data)] == data
    (want, _), (got, _) = both(env, DEFLATE, lambda at: one_shot(env, 0x142393C40, samples()[4], 100, -13, heap, at))
    assert got == want == 0, "no room"


def test_zlib_streamed(env):
    """The fastfile reader's way: one stream, input and output in pieces, Z_SYNC_FLUSH."""
    source = r"""
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long long u64;
typedef struct { u8 *next_in; u32 avail_in, total_in; u8 *next_out; u32 avail_out, total_out; const char *msg;
                 u8 *state; u8 *(*zalloc)(void *, u32, u32); void (*zfree)(void *, void *); void *opaque;
                 int data_type; u32 adler; u32 reserved; } Stream;
typedef struct { int (*init)(Stream *, int, const char *, int); int (*inflate)(Stream *, int); int (*end)(Stream *);
                 u8 *heap, *in, *out; const char *version; int size, bits, piece, room; u32 blocks, freed; u32 seen[4000]; } Job;
static u8 *Alloc(void *o, u32 n, u32 size) { Job *j = o; u8 *p = j->heap; u32 b = n * size + 31 & ~15u;
    for (u32 i = 0; i < b; i++) p[i] = 0xA5; j->heap += b; j->blocks++; return p; }
static void Free(void *o, void *p) { ((Job *)o)->freed++; }
int Drive(Job *j) {
    Stream s; int r, n = 0, left = j->size;
    for (u32 i = 0; i < sizeof s; i++) ((volatile u8 *)&s)[i] = 0;
    s.zalloc = Alloc; s.zfree = Free; s.opaque = j;
    if (r = j->init(&s, j->bits, j->version, sizeof s)) return r;
    s.next_in = j->in; s.next_out = j->out;
    do {
        if (!s.avail_in) { s.avail_in = left < j->piece ? left : j->piece; left -= s.avail_in; }
        s.avail_out = j->room;
        r = j->inflate(&s, 2);
        if (n < 3990) { j->seen[n++] = r; j->seen[n++] = s.total_in; j->seen[n++] = s.total_out; j->seen[n++] = s.data_type & 0xC0; }
    } while (r == 0);
    j->end(&s);
    return r;
}
"""
    code, entry = x64_driver.build(source, "Drive")
    mu = env.machine.mu
    done = 0
    mu.ctl_flush_tb()
    for data in samples()[2:]:
        for bits in (15, -15):
            packed = pack(data, bits)
            for piece, room in ((len(packed), 700), (100, 4096), (37, 301)):
                seen = []
                for new in (False, True):
                    at = {}

                    def setup(w):
                        at["code"], at["job"] = w.alloc(code), w.alloc(bytes(80 + 16000))
                        at["in"], at["out"], version = w.alloc(packed), w.alloc(b"\xCC" * (len(data) + 5000)), w.cstr("1.2.8")
                        names = [env.dll.exports[n] if new else env.original(n) for n in INFLATE]
                        env.machine.mu.mem_write(at["job"], struct.pack("<QQQQQQQiiiiII", *names, AREA, at["in"], at["out"], version, len(packed), bits,
                                                                     piece, room, 0, 0))
                    where = SCRATCH + (len(code) + 15 & ~15)  # the second address the setup hands out
                    got = env.machine.call(SCRATCH + entry, [where], "int", setup, limit=60_000_000)
                    assert (at["code"], at["job"]) == (SCRATCH, where) and got[0] == 1, got[0]
                    job = bytes(mu.mem_read(at["job"], 80 + 16000))
                    blocks, freed = struct.unpack_from("<II", job, 72)
                    assert blocks == freed > 0, (blocks, freed)
                    out = bytes(mu.mem_read(at["out"], len(data) + 5000))
                    assert out[:len(data)] == data and set(out[len(data):]) == {0xCC}
                    seen.append(job[80:])
                assert seen[0][-32:] == seen[1][-32:]
                steps = [[struct.unpack_from("<iII", s, 16 * i) for i in range(1000)] for s in seen]
                last = [[x for x in s if any(x)][-1] for s in steps]
                assert last[0] == last[1] == (1, len(packed), len(data)), last
                done += 1
    assert done == 24


def test_zlib_without_memory(env):
    """The first block refused: an error from init. (The game's zalloc stops the game
    when malloc fails, so this is through a zalloc that returns null.)"""
    source = r"""
typedef unsigned char u8; typedef unsigned int u32;
typedef struct { u8 *next_in; u32 avail_in, total_in; u8 *next_out; u32 avail_out, total_out; const char *msg;
                 u8 *state; u8 *(*zalloc)(void *, u32, u32); void (*zfree)(void *, void *); void *opaque;
                 int data_type; u32 adler; u32 reserved; } Stream;
static u8 *None(void *o, u32 n, u32 size) { return 0; }
static void Free(void *o, void *p) { *(volatile int *)0 = 0; }
int Drive(int (*init)(Stream *, int, const char *, int), const char *version) {
    Stream s; for (u32 i = 0; i < sizeof s; i++) ((volatile u8 *)&s)[i] = 0;
    s.zalloc = None; s.zfree = Free;
    return init(&s, 15, version, sizeof s);
}
"""
    code, entry = x64_driver.build(source, "Drive")
    env.machine.mu.ctl_flush_tb()  # the other driver was at the same address
    for va in (env.original("inflateInit2_"), env.dll.exports["inflateInit2_"]):
        got = env.machine.call(SCRATCH + entry, [va, SCRATCH + 0x2000], "int",
                               lambda w: (w.alloc(code), w.write(SCRATCH + 0x2000, b"1.2.8\0")))
        assert got[0] == -4, got[0]
