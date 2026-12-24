"""P0095: the patch fastfiles' LZMA decoder is 7-Zip 26.06's.

The exe's own streamed reader (1414A2150) runs with both decoders inside. It has part of the library inlined, and sets up,
wraps and frees the decoder's structure itself, as this test's driver does in the way of DB_LoadXFile and 1414A1280.
- streams with every kind of properties, larger than their dictionary, come out the same, in whatever pieces they
  are read and asked for;
- cut-off and damaged streams end the read as before, and nothing is written outside the output;
- what the decoder allocates is freed by the game's own two calls; when there is no memory, the original's error.
"""
import lzma
import random
import struct

import unicorn.x86_const as X

import x64_driver
from exe_callers import redirects
from harness import SCRATCH

NAMES = ("LzmaDec_Allocate", "LzmaDec_DecodeToDic")
READER, NEXT_CHUNK, HASH_CHUNK = 0x1414A2150, 0x1414A1FC0, 0x1414A0430
STATE = 0x14F3B6420  # the reader's globals: buffer, position in the file, filled; chunk and its size; ended; the decoder
AREA, AREA_SIZE = 0x70000000, 0x800000  # not rolled back
JOB, CHUNK, WINDOW, OUT, HEAP = AREA, AREA + 0x10000, AREA + 0x100000, AREA + 0x200000, AREA + 0x400000
GUARD = b"\xCC" * 64

DRIVER = r"""
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long long u64;
typedef struct Game { u8 *window; u64 at, filled; u8 pad1[0x18]; u8 *chunk; u64 pad2, chunkSize; u8 pad3[0x78]; u8 ended, pad4[7];
                      u8 dec[0x88]; void *alloc, *free; u64 used, size; } Game;
_Static_assert(__builtin_offsetof(Game, chunk) == 0x30 && __builtin_offsetof(Game, chunkSize) == 0x40 && __builtin_offsetof(Game, ended) == 0xC0
               && __builtin_offsetof(Game, dec) == 0xC8 && __builtin_offsetof(Game, alloc) == 0x150 && __builtin_offsetof(Game, used) == 0x160, "the exe's globals");
typedef struct { int (*allocate)(void *, const u8 *, u32, void *); u8 *(*read)(u64, u64, u64 *); Game *game; u8 *heap, *window, *out;
                 u8 props[8]; u32 refuse, piece, room; int error; u32 blocks, freed, made, ended; } Job;
static Job *const job = (Job *)0x70000000;
static void *Take(void *p, u64 n) { if (++job->blocks == job->refuse) return 0; u8 *a = job->heap; job->heap += n + 31 & ~15ull;
    for (u64 i = 0; i < n; i += 8) *(u64 *)(a + i) = 0xA5A5A5A5A5A5A5A5; return a; }
static void Give(void *p, void *a) { if (a) job->freed++; }
int Drive(void) {
    Game *g = job->game; u8 *d = g->dec; u64 at = 0x1000;
    g->alloc = Take; g->free = Give; g->window = job->window; g->at = at; g->filled = 0;
    *(u64 *)(d + 0x18) = 0;
    job->error = job->allocate(d, job->props, 5, &g->alloc);
    if (!job->error) {
        *(u64 *)(d + 0x30) = 0; *(u32 *)(d + 0x60) = *(u32 *)(d + 0x64) = 1;
        *(u32 *)(d + 0x5C) = *(u32 *)(d + 0x6C) = *(u32 *)(d + 0x40) = 0;
        for (u32 n; job->made < job->room && !g->ended; job->made += n, at += n) {
            u8 *p = job->read(at, job->piece, 0);
            n = p ? g->filled : 0; if (n > job->room - job->made) n = job->room - job->made;
            for (u32 i = 0; i < n; i++) job->out[job->made + i] = p[i];
        }
    }
    job->ended = g->ended;
    if (*(u64 *)(d + 0x18)) { ((void (*)(void *, u64))g->free)(&g->alloc, *(u64 *)(d + 0x10)); ((void (*)(void *, u64))g->free)(&g->alloc, *(u64 *)(d + 0x18)); }
    return 1;
}
"""


def pack(data, dictionary, lc, lp, pb):
    made = lzma.compress(data, lzma.FORMAT_ALONE, filters=[{"id": lzma.FILTER_LZMA1, "dict_size": dictionary, "lc": lc, "lp": lp, "pb": pb}])
    return made[:5], made[13:]  # without the size, which the game has elsewhere


def read(env, enhanced, props, stream, room, chunk=0x3000, piece=0x4000, refuse=0):
    m, mu = env.machine, env.machine.mu
    if not any(low <= AREA <= high for low, high, _ in mu.mem_regions()):
        mu.mem_map(AREA, AREA_SIZE)
    code, entry = x64_driver.build(DRIVER, "Drive")
    left, entered = [stream], []

    def next_chunk(mu):
        part, left[0] = left[0][:chunk], left[0][chunk:]
        if not part:
            m._emulated_write(STATE + 0xC0, b"\1")
        mu.mem_write(CHUNK, part + b"\xEE" * 32)
        m._emulated_write(STATE + 0x30, struct.pack("<Q", CHUNK))
        m._emulated_write(STATE + 0x40, struct.pack("<Q", len(part)))
        return 1

    def setup(w):
        w.write(SCRATCH, code)
        w.write(STATE, bytes(0x170))
        w.write(0x14F3B5F2D, b"\7")
        mu.mem_write(WINDOW, b"\xCC" * (piece + 64))
        mu.mem_write(OUT, b"\xCC" * (room + 64))
        mu.mem_write(JOB, struct.pack("<6Q8s8I", env.original(NAMES[0]), READER, STATE, HEAP, WINDOW, OUT, props, refuse, piece, room, 0, 0, 0, 0, 0))
    mu.ctl_flush_tb()
    at = redirects(env, NAMES) if enhanced else {}
    at[env.dll.exports[NAMES[1]]] = lambda mu: entered.append(1)
    got = m.call(SCRATCH + entry, [], "int", setup, {NEXT_CHUNK: next_chunk, HASH_CHUNK: lambda mu: 0}, at=at, limit=0)
    assert got[0] == 1, got[0]
    error, blocks, freed, made, ended = struct.unpack("<i4I", mu.mem_read(JOB + 6 * 8 + 8 + 12, 20))
    out = bytes(mu.mem_read(OUT, room + 64))
    assert out[made:] == b"\xCC" * (room + 64 - made) and bytes(mu.mem_read(WINDOW + piece, 64)) == GUARD
    if not error:
        assert blocks == freed == 2, (blocks, freed)
        assert bool(entered) == enhanced, "the wrong decoder ran"
    return error, out[:made], ended


def sample(n, seed=3):
    r = random.Random(seed)
    words = [r.randbytes(r.randrange(3, 40)) for _ in range(300)]
    out = bytearray()
    while len(out) < n:
        k = r.random()
        out += r.choice(words) if k < 0.9 else r.randbytes(200) if k < 0.97 else out[-3000:-1000]
    return bytes(out[:n])


def test_lzma_same_data(env):
    data = sample(90000)
    for dictionary, lc, lp, pb in ((0x1000, 3, 0, 2), (0x10000, 3, 0, 2), (0x18000, 0, 4, 0), (0x8000, 4, 0, 4), (0x20000, 1, 2, 0), (0x5000, 0, 0, 0)):
        props, stream = pack(data, dictionary, lc, lp, pb)
        for chunk, piece in ((0x3000, 0x4000), (7, 0x900), (len(stream), 0x11111)) if lc == 3 else ((0x1001, 0x5003),):
            for new in (False, True):
                got = read(env, new, props, stream, len(data), chunk, piece)
                assert got[0] == 0 and got[1] == data, (dictionary, lc, lp, pb, chunk, piece, new, got[0], len(got[1]))


def test_lzma_bad_streams(env):
    data, r = sample(30000, 5), random.Random(8)
    props, stream = pack(data, 0x4000, 3, 0, 2)
    bad = [stream[:k] for k in (1, 3, 5, 500, len(stream) // 2)]
    for _ in range(30):
        b = bytearray(stream)
        b[r.randrange(5, len(b))] ^= 1 << r.randrange(8)
        bad.append(bytes(b))
    ended = 0
    for i, b in enumerate(bad):
        old, new = (read(env, e, props, b, len(data) + 5000) for e in (False, True))
        n = min(len(old[1]), len(new[1]))
        assert old[0] == new[0] == 0 and old[2] == new[2] == 1 and old[1][:n] == new[1][:n], (i, len(old[1]), len(new[1]))
        assert abs(len(old[1]) - len(new[1])) < 300, (i, len(old[1]), len(new[1]))
        ended += len(new[1]) < len(data)
    assert ended > 20, ended


def test_lzma_refuses(env):
    props, stream = pack(sample(3000), 0x1000, 3, 0, 2)
    for p, refuse in ((b"\xE1" + props[1:], 0), (b"\xFF" + props[1:], 0), (props, 1), (props, 2)):
        old, new = (read(env, e, p, stream, 3000, refuse=refuse) for e in (False, True))
        assert old[0] == new[0] != 0, (p, refuse, old[0], new[0])
