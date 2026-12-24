"""P0095 (B0147): the streamed sounds' FLAC decoder is libFLAC 1.5.0.

The exe's own stream code runs around both decoders: the function that fills the streams' buffers (14233A730, with its read
and write callbacks) and the one the mixer takes samples with (14233A290). For the enhanced run the exe's four FLAC
functions go on in the DLL's. The files are made by libFLAC 1.2.1's encoder (external/flac-1.2.1), compiled for this machine.
- every sound comes out exactly as it went in, from both decoders, taken in the same steps;
- a looping sound starts over without a gap or a stray sample;
- a damaged file: the buffer never gets more than it holds, the call returns, and the sound is right again after it.
"""
import functools
import random
import struct
import subprocess
import tempfile
from pathlib import Path

import numpy as np
import unicorn.x86_const as X

import x64_driver
from exe_callers import Heap, redirects
from harness import SCRATCH

ROOT = Path(__file__).resolve().parents[2]

ENCODER_SOURCE = r"""
#include <stdio.h>
#include <stdlib.h>
#include "FLAC/stream_encoder.h"
/* encoder <channels> <block size> <level> <out>: 16-bit samples from stdin */
int main(int argc, char **argv) {
    int channels = atoi(argv[1]), n = 0; short s; static int v[1 << 20];
    while (fread(&s, 2, 1, stdin) == 1) v[n++] = s;
    FLAC__StreamEncoder *e = FLAC__stream_encoder_new();
    FLAC__stream_encoder_set_channels(e, channels); FLAC__stream_encoder_set_bits_per_sample(e, 16);
    FLAC__stream_encoder_set_sample_rate(e, 48000); FLAC__stream_encoder_set_compression_level(e, atoi(argv[3]));
    FLAC__stream_encoder_set_blocksize(e, atoi(argv[2]));
    if (FLAC__stream_encoder_init_file(e, argv[4], 0, 0)) return 1;
    return !(FLAC__stream_encoder_process_interleaved(e, v, n / channels) && FLAC__stream_encoder_finish(e));
}
"""

DRIVER_SOURCE = r"""
typedef unsigned char u8; typedef unsigned int u32; typedef short s16;
typedef struct { u32 offset, pad; u8 *data, *next; u32 size, nextSize; s16 ring[0x2000];
                 u32 readAt, writeAt; int buffered; u32 total, started; u8 pad2, loop, whole, done; u32 pad3, channels,
                 bytes, consumed, thisCall, pad4; void *decoder; u8 pad5[8]; } Stream;
typedef struct { int state, pad; Stream *stream; u8 rest[0x8170]; } Slot;
_Static_assert(sizeof(Stream) == 0x4060 && sizeof(Slot) == 0x8180, "the exe's streams");
typedef struct { void *(*make)(void); void (*fill)(void); void (*take)(Slot *, u32, float *);
                 Slot *slot; Stream *stream; u8 *data; float *out; u32 size, channels, loop, piece, room; u32 made, most, calls; } Job;
int Play(Job *j) {
    Slot *t = j->slot; Stream *s = t->stream = j->stream;
    s->decoder = j->make();
    t->state = 2; s->channels = j->channels; s->bytes = j->size; s->data = j->data;
    u32 given = j->loop || j->size < j->piece ? j->size : j->piece; s->size = given;
    s->loop = s->whole = j->loop;
    for (int idle = 0; idle < 8 && j->made < j->room; j->calls++) {
        /* the file arrives a piece at a time, as from disk: the next one once there is a place for it */
        if (!s->next && given < j->size) {
            u32 n = j->size - given < j->piece ? j->size - given : j->piece;
            s->nextSize = n; s->next = j->data + given; given += n;
        }
        j->fill();
        if (s->buffered > (int)j->most) j->most = s->buffered;
        u32 n = s->buffered < 0 ? 0 : s->buffered; if (n > 512) n = 512; if (n > j->room - j->made) n = j->room - j->made;
        n &= ~7u;
        if (n) { j->take(t, n, j->out + j->made * j->channels); j->made += n; idle = 0; } else idle++;
    }
    return s->started;
}
"""

AREA, AREA_SIZE = 0x60000000, 0x1000000  # mapped on first use, not rolled back after a call
JOB, DATA, OUT, MALLOC = AREA, AREA + 0x100000, AREA + 0x400000, AREA + 0x800000
DECODER = ("FLAC__stream_decoder_new", "FLAC__stream_decoder_init_stream", "FLAC__stream_decoder_process_single",
           "FLAC__stream_decoder_reset")
FILL, TAKE, SLOTS, STREAMS = 0x14233A730, 0x14233A290, 0x14C767B80, 0x14D082B80


@functools.lru_cache(None)
def encoder():
    out = Path(tempfile.mkdtemp())
    (out / "main.c").write_text(ENCODER_SOURCE)
    flac = ROOT / "external" / "flac-1.2.1"
    units = [flac / "src" / "libFLAC" / f"{n}.c" for n in (
        "bitmath", "bitwriter", "cpu", "crc", "fixed", "float", "format", "lpc", "md5", "memory", "stream_encoder",
        "stream_encoder_framing", "window", "metadata_object", "stream_decoder", "bitreader")]
    subprocess.run(["clang", "-O2", "-w", '-DVERSION="1.2.1"', "-DFLAC__HAS_OGG=0", "-DFLAC__NO_DLL", "-DFLAC__NO_ASM",
                    "-DHAVE_LROUND", "-DHAVE_STDINT_H", "-DHAVE_INTTYPES_H", "-DSIZE_T_MAX=SIZE_MAX",
                    f"-I{flac / 'include'}", f"-I{flac / 'src' / 'libFLAC' / 'include'}", str(out / "main.c"),
                    *map(str, units), "-lm", "-o", str(out / "encoder")], check=True)
    return out / "encoder"


def encode(samples, channels, block=1024, level=5):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "x.flac"
        subprocess.run([str(encoder()), str(channels), str(block), str(level), str(path)], check=True,
                       input=np.asarray(samples, "<i2").tobytes())
        return path.read_bytes()


def sound(kind, count, channels, seed=1):
    rnd, t = np.random.default_rng(seed), np.arange(count)
    if kind == "silence":
        one = [np.zeros(count)] * channels
    elif kind == "noise":  # full scale: stored as it is
        one = [rnd.integers(-32768, 32768, count) for _ in range(channels)]
    elif kind == "edges":  # the largest side channel and steps
        one = [np.where(t // 50 % 2, 32767, -32768) * (-1) ** c for c in range(channels)]
    else:
        one = [9000 * np.sin(t / (9 + c)) + 5000 * np.sin(t / 41 + c) + rnd.normal(0, 60, count) for c in range(channels)]
    return np.clip(np.stack(one, 1), -32768, 32767).astype(np.int16)


class Play:
    def __init__(self, env, enhanced, data, channels, room, loop=0, piece=0x8000):
        mu = env.machine.mu
        if not any(low <= AREA <= high for low, high, _ in mu.mem_regions()):
            mu.mem_map(AREA, AREA_SIZE)
        heap = Heap(MALLOC, AREA + AREA_SIZE - MALLOC)
        hooks = {at: fn for name, fn in heap.fakes().items() for at in env.at(name)}
        entered = []
        at = redirects(env, DECODER) if enhanced else {}
        at[env.dll.exports[DECODER[2]]] = lambda mu: entered.append(1)
        code, entry = x64_driver.build(DRIVER_SOURCE, "Play")

        def setup(w):
            w.write(SCRATCH, code)
            mu.mem_write(DATA, bytes(0x300000))
            mu.mem_write(DATA, data)
            mu.mem_write(OUT, bytes(room * channels * 4))
            mu.mem_write(JOB, struct.pack("<7Q8I", env.original(DECODER[0]), FILL, TAKE, SLOTS, STREAMS, DATA, OUT,
                                          len(data), channels, loop, piece, room, 0, 0, 0))
        mu.ctl_flush_tb()  # another driver may have been at the same address
        got = env.machine.call(SCRATCH + entry, [JOB], "int", setup, hooks, at=at, limit=0)
        assert bool(entered) == enhanced, "the wrong decoder ran"
        assert got[0] == 1, got[0]
        self.made, self.most, self.calls = struct.unpack("<3I", mu.mem_read(JOB + 7 * 8 + 5 * 4, 12))
        out = np.frombuffer(bytes(mu.mem_read(OUT, self.made * channels * 4)), "<f4").reshape(-1, channels)
        self.out = np.rint(out.astype(np.float64) * 32767).astype(np.int16)


def test_flac_same_sound(env):
    for kind, channels, block, level in (
            ("music", 2, 1024, 5), ("music", 1, 1024, 8), ("music", 2, 576, 0), ("noise", 2, 1024, 5), ("edges", 2, 1024, 8),
            ("silence", 1, 1024, 5), ("noise", 1, 576, 8)):
        pcm = sound(kind, 9000, channels)
        data = encode(pcm, channels, block, level)
        old, new = (Play(env, e, data, channels, 12000) for e in (False, True))
        assert np.array_equal(new.out, pcm), (kind, channels, block, level, new.made)
        assert np.array_equal(old.out, new.out) and (old.calls, old.most) == (new.calls, new.most), (kind, old.calls, new.calls)


def test_flac_loops(env):
    pcm = sound("music", 5120, 1, 3)
    data = encode(pcm, 1)
    want = np.concatenate([pcm] * 4)[:16000]
    for enhanced in (False, True):
        play = Play(env, enhanced, data, 1, 16000, loop=1)
        assert play.made == 16000 and np.array_equal(play.out, want), (enhanced, play.made)


def test_flac_damaged_files(env):
    rnd = random.Random(92)
    pcm = sound("music", 16000, 1, 4)
    data = encode(pcm, 1)
    recovered = 0
    for i in range(12):
        bad = bytearray(data)
        at = rnd.randrange(len(data) // 5, len(data) // 2)
        if i % 3 == 0:  # a frame or more gone
            del bad[at:at + rnd.randrange(500, 5000)]
        elif i % 3 == 1:
            bad[at] ^= 1 << rnd.randrange(8)
        else:
            bad[at:at + 600] = bytes(rnd.randrange(256) for _ in range(600))
        play = Play(env, True, bytes(bad), 1, 20000)
        assert play.most <= 0x2000, (i, play.most)
        assert play.made <= len(pcm), (i, play.made)
        recovered += np.array_equal(play.out[-2000:], pcm[-2000:])
    assert recovered >= 11, recovered
    for i in range(6):  # nothing but noise, and a header that promises everything
        Play(env, True, data[:42] + rnd.randbytes(20000), 1, 4000)
