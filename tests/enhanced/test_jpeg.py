"""P0098 (B0148): the game's JPEG is libjpeg-turbo 3.2.2's.

- the function that writes pictures makes the same file, byte for byte, as the exe's own with libjpeg 6b: colors, noise
  and edges, odd sizes, with and without a comment, in memory and as a file; a picture whose JPEG doesn't fit its buffer
  is refused, where the original writes past it;
- thumbnails: the exe's size and pixels, within the rounding of its color conversion, for every way of storing color,
  progressive or not; what the exe refuses (gray, four colors, no JPEG) is refused;
- damaged and cut files, and files asking for thousands of passes: refused or decoded, never a byte outside the picture.
The JPEGs are made by libjpeg 6b (external/libjpeg-6b), compiled for this machine.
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
from exe_callers import Heap
from harness import SCRATCH

ROOT = Path(__file__).resolve().parents[2]
ENCODER_SOURCE = r"""
#include <stdio.h>
#include <stdlib.h>
#include "jpeglib.h"
/* encoder <w> <h> <planes> <h samples> <v samples> <quality> <progressive> <restart>: the planes' samples from stdin */
int main(int argc, char **argv) {
    int a[9]; for (int i = 1; i < 9; i++) a[i] = atoi(argv[i]);
    struct jpeg_compress_struct c; struct jpeg_error_mgr e; c.err = jpeg_std_error(&e);
    jpeg_create_compress(&c); jpeg_stdio_dest(&c, stdout);
    c.image_width = a[1]; c.image_height = a[2]; c.input_components = a[3];
    c.in_color_space = a[3] == 1 ? JCS_GRAYSCALE : a[3] == 3 ? JCS_YCbCr : JCS_CMYK;
    jpeg_set_defaults(&c); jpeg_set_quality(&c, a[6], 1);
    c.comp_info[0].h_samp_factor = a[4]; c.comp_info[0].v_samp_factor = a[5]; c.restart_interval = a[8];
    if (a[7]) jpeg_simple_progression(&c);
    jpeg_start_compress(&c, 1);
    unsigned char *row = malloc(a[1] * a[3]);
    while (c.next_scanline < c.image_height) { fread(row, a[3], a[1], stdin); jpeg_write_scanlines(&c, &row, 1); }
    jpeg_finish_compress(&c); return 0;
}
"""
DRIVER = r"""
typedef struct { void *(*open)(const void *, int, int *, int *, int *); char (*read)(void *, void *, int, unsigned); char (*close)(void *);
                 void *data, *out; int size, room, rows, width, height, format, result; } Job;
int Drive(Job *j) {
    j->result = -1;
    void *p = j->open(j->data, j->size, &j->width, &j->height, &j->format);
    if (!p) return 1;
    if ((long long)j->width * j->height * 4 > j->room) { j->close(p); j->result = -2; return 1; }
    j->result = (unsigned char)j->read(p, j->out, j->width * 4, j->rows ? j->rows : j->height);
    return 1;
}
"""

# mapped on first use, not rolled back after a call
AREA, AREA_SIZE, HEAP, HEAP_SIZE = 0x71000000, 0x500000, 0x72000000, 0x3000000
PIXELS, OUT = AREA + 0x300000, AREA + 0x200000
SCREENSHOT_DIR, GAME_DIR = 0x15465F830, 0x1490FFFD0
KEPT = [getattr(X, f"UC_X86_REG_{n}") for n in ("RBX", "RBP", "RSI", "RDI", "R12", "R13", "R14", "R15", *(f"XMM{i}" for i in range(6, 16)))]
RCX, RDX, R8, R9, RAX, RSP = (getattr(X, f"UC_X86_REG_{n}") for n in ("RCX", "RDX", "R8", "R9", "RAX", "RSP"))


@functools.lru_cache(None)
def encoder():
    out, jpeg = Path(tempfile.mkdtemp()), ROOT / "external" / "libjpeg-6b"
    (out / "main.c").write_text(ENCODER_SOURCE)
    units = [p for p in sorted(jpeg.glob("j*.c")) if p.name != "jmemansi.c"]
    subprocess.run(["clang", "-std=gnu89", "-O2", "-w", f"-I{ROOT / 'external' / 'config' / 'libjpeg'}", f"-I{jpeg}",
                    str(out / "main.c"), *map(str, units), "-o", str(out / "encoder")], check=True)
    return out / "encoder"


def make(samples, across=2, down=2, quality=85, progressive=0, restart=0):
    h, w, planes = samples.shape
    return subprocess.run([str(encoder()), *map(str, (w, h, planes, across, down, quality, progressive, restart))],
                          input=samples.astype(np.uint8).tobytes(), stdout=subprocess.PIPE, check=True).stdout


def picture(w, h, planes=3, kind="smooth", seed=1):
    y, x = np.mgrid[0:h, 0:w]
    if kind == "noise":
        return np.random.default_rng(seed).integers(0, 256, (h, w, planes))
    if kind == "edges":
        return np.stack([((x // 5 + y // 7 + c) % 2) * 255 for c in range(planes)], 2)
    return np.stack([128 + 100 * np.sin((x * (c + 1) + y * 2) / 23) for c in range(planes)], 2)


def models(env):
    """The CRT's memory and jumps, and the memory the exe's decoder has from the game."""
    mu = env.machine.mu
    if not any(low <= AREA <= high for low, high, _ in mu.mem_regions()):
        mu.mem_map(AREA, AREA_SIZE)
        mu.mem_map(HEAP, HEAP_SIZE)
    heap, jumps = Heap(HEAP, HEAP_SIZE - 0x1000000), {}
    game = [HEAP + HEAP_SIZE - 0x1000000]

    def setjmp(mu):
        sp = mu.reg_read(RSP)
        jumps[mu.reg_read(RCX)] = sp, bytes(mu.mem_read(sp, 8)), [mu.reg_read(r) for r in KEPT]
        return 0

    def longjmp(mu):  # goes on where setjmp returned, which is what a fake does
        sp, back, kept = jumps[mu.reg_read(RCX)]
        mu.mem_write(sp, back)
        for r, v in zip(KEPT, kept):
            mu.reg_write(r, v)
        mu.reg_write(RSP, sp)
        return mu.reg_read(RDX) & 0xFFFFFFFF or 1

    def take(mu):  # zeroed, with the mark of the game's temporary memory before it
        at = game[0] + 0x40
        size = mu.reg_read(RCX) & 0xFFFFFFFF
        game[0] = at + size + 15 & ~15
        assert game[0] < HEAP + HEAP_SIZE
        mu.mem_write(at - 0x40, bytes(0x3C) + struct.pack("<I", 0x89537892) + bytes(size))
        return at
    fakes = {0x142377180: take, 0x14238D1E0: take, 0x1423771B0: lambda mu: 0, 0x14238CAC0: lambda mu: 0}
    for name, fn in {**heap.fakes(), "vcruntime140.dll!__intrinsic_setjmp": setjmp, "vcruntime140.dll!longjmp": longjmp}.items():
        fakes.update({at: fn for at in env.at(name)})
    return heap, fakes


def save(env, enhanced, bgr, comment=None, name=None, room=None, folder="", short=False):
    """(the size it gives, the JPEG, what was done with files, the bytes after the buffer are untouched)"""
    h, w, _ = bgr.shape
    m, mu, files = env.machine, env.machine.mu, []
    heap, fakes = models(env)
    room = w * h * 3 if room is None else room

    def reg(r):
        return mu.reg_read(r)

    def file(what):
        def run(mu):
            files.append((what, *{"open": lambda: (m.read_cstr(reg(RCX)), m.read_cstr(reg(RDX))), "delete": lambda: (m.read_cstr(reg(RCX)),),
                                  "write": lambda: (bytes(mu.mem_read(reg(RCX), reg(RDX) * reg(R8))), reg(R9)), "close": lambda: (reg(RCX),)}[what]()))
            return {"open": 0x1234560, "write": reg(R8) - short, "close": 0, "delete": 1}[what]
        return run
    stdio = "api-ms-win-crt-stdio-l1-1-0.dll!"
    for name_, what in (("FS_FOpenFileWriteToDir", "open"), ("FS_Delete", "delete"), (stdio + "fwrite", "write"), (stdio + "fclose", "close")):
        fakes.update({at: file(what) for at in env.at(name_)})

    def setup(w_):
        mu.mem_write(AREA, bytes(AREA_SIZE))
        mu.mem_write(PIXELS, bgr.astype(np.uint8).tobytes())
        mu.mem_write(AREA, (name or "").encode() + b"\0")
        mu.mem_write(AREA + 0x100, (comment or "").encode() + b"\0")
        mu.mem_write(OUT + room, b"\xEE" * 64)
        w_.write(SCREENSHOT_DIR, folder.encode() + b"\0")
        w_.write(GAME_DIR, b"main\0")
    va = env.dll.exports["?R_SaveJpeg@@YAXPEBDHHHPEAE1PEAH0@Z"] if enhanced else env.original("R_SaveJpeg")
    got = m.call(va, [AREA if name else 0, 0, w, h, PIXELS, 0 if name else OUT, AREA + 0x200, AREA + 0x100 if comment is not None else 0],
                 "void", setup, fakes, limit=0)
    assert not isinstance(got[0], str), got[0]
    assert not heap.live, "memory kept"
    size = struct.unpack("<i", mu.mem_read(AREA + 0x200, 4))[0]
    return size, bytes(mu.mem_read(OUT, max(size, 0))) if not name else b"", files, bytes(mu.mem_read(OUT + room, 64)) == b"\xEE" * 64


def test_jpeg_same_screenshots(env):
    for w, h, kind, comment in ((64, 48, "smooth", "t7"), (64, 48, "noise", None), (37, 29, "edges", ""), (48, 17, "noise", "x" * 200),
                                (33, 40, "smooth", "a"), (40, 24, "edges", None)):
        bgr = picture(w, h, kind=kind)
        old, new = (save(env, e, bgr, comment) for e in (False, True))
        assert old[0] > 300 and old[1][:2] == b"\xFF\xD8" and old[1][-2:] == b"\xFF\xD9" and old[3]
        assert old == new, (w, h, kind, old[0], new[0])
    bgr = picture(64, 48)
    for folder in ("", "shots"):
        for short in (False, True):
            old, new = (save(env, e, bgr, name="a.jpg", folder=folder, short=short) for e in (False, True))
            assert old == new and len(new[2]) == 3 + short and new[2][0] == ("open", b"a.jpg", (folder or "main").encode()), (folder, short)
    tiny = picture(8, 8, kind="noise")  # 192 bytes for a JPEG of at least 600
    assert not save(env, False, tiny)[3], "the original stopped at the buffer's end after all"
    size, _, _, kept = save(env, True, tiny)
    assert size == 0 and kept


def thumbnail(env, enhanced, data, rows=0):
    """(width, height, red, green, blue, alpha rows) or None"""
    m, mu = env.machine, env.machine.mu
    heap, fakes = models(env)
    code, entry = x64_driver.build(DRIVER, "Drive")
    room = 0x100000

    def setup(w):
        w.write(SCRATCH, code)
        mu.mem_write(AREA, bytes(0x1000) + data + b"\xEE" * 64)
        mu.mem_write(OUT, b"\xCC" * (room + 64))
        names = ("sub_141DAE450", "sub_141DAE720", "sub_141DAE8F0")
        exports = {n.split("@")[0].lstrip("?"): va for n, va in env.dll.exports.items() if n.startswith("?sub_141DAE")}
        mu.mem_write(AREA, struct.pack("<5Q7i", *(exports[n] if enhanced else env.original(n) for n in names), AREA + 0x1000, OUT,
                                       len(data), room, rows, 0, 0, 0, 0))
    mu.ctl_flush_tb()
    got = m.call(SCRATCH + entry, [AREA], "int", setup, fakes, limit=0)
    assert got[0] == 1, got[0]
    assert not heap.live, "memory kept"
    width, height, form, result = struct.unpack("<4i", mu.mem_read(AREA + 40 + 12, 16))
    if result < 0:
        return None
    n = width * height * 4
    out = bytes(mu.mem_read(OUT, room + 64))
    assert form == 28 and out[n:] == b"\xCC" * (room + 64 - n), "wrote outside the picture"
    return result, np.frombuffer(out[:n], np.uint8).reshape(height, width, 4).astype(int)


def test_jpeg_thumbnails(env):
    for w, h, across, down, restart, kind in ((64, 48, 2, 2, 0, "smooth"), (35, 51, 2, 2, 0, "edges"), (50, 33, 2, 1, 3, "smooth"), (31, 40, 1, 1, 0, "noise"),
                                              (33, 35, 1, 2, 0, "smooth")):
        samples = picture(w, h, kind=kind)
        for progressive in (0, 1):
            data = make(samples, across, down, 95, progressive, restart)
            old, new = (thumbnail(env, e, data) for e in (False, True))
            assert old and new and old[0] == new[0] == 1 and old[1].shape == new[1].shape == (h, w, 4), (w, h, progressive, old, new)
            apart = np.abs(old[1] - new[1])
            if down == 2 and across == 1:  # libjpeg 6b repeats these rows, libjpeg-turbo blends them
                assert apart.mean() < 3, (w, h, apart.mean())
            else:
                assert apart.max() <= 1, (w, h, across, down, apart.max(), apart.mean())
    y = picture(48, 32)
    y[:, :, 1:] = (128, 255)  # red
    red = thumbnail(env, True, make(y))[1]
    assert red[:, :, 0].mean() > red[:, :, 2].mean() + 80 and (red[:, :, 3] == 255).all()
    data = make(picture(40, 40))
    old, new = (thumbnail(env, e, data, rows=20) for e in (False, True))  # fewer rows than it has: decoded, and refused
    assert old[0] == new[0] == 0 and np.abs(old[1][:20] - new[1][:20]).max() <= 1 and (new[1][20:] == 0xCC).all()
    for bad in (b"", b"\xFF", b"\xFF\xD8", b"\x89PNG" + bytes(100), make(picture(32, 32, 1), 1, 1), make(picture(32, 32, 4), 1, 1)):
        assert thumbnail(env, True, bad) is None
    assert thumbnail(env, False, make(picture(32, 32, 1), 1, 1)) is None and thumbnail(env, False, make(picture(32, 32, 4), 1, 1)) is None


def test_jpeg_bad_files(env):
    rnd = random.Random(142)
    good = [make(picture(64, 48), quality=75), make(picture(64, 48), quality=75, progressive=1)]
    refused = 0
    for i in range(60):
        data = bytearray(good[i % 2])
        if i % 3 == 0:
            del data[rnd.randrange(2, len(data)):]
        else:
            for _ in range(rnd.randrange(1, 6)):
                data[rnd.randrange(2, len(data) if i % 3 == 1 else 400)] = rnd.randrange(256)
        got = thumbnail(env, True, bytes(data))
        refused += got is None or not got[0]
    assert 5 < refused < 55, refused
    scans = good[1]  # its last pass over the picture, 3000 more times
    last = scans.rindex(b"\xFF\xDA")
    assert thumbnail(env, True, scans[:-2] + scans[last:-2] * 3000 + b"\xFF\xD9") is None
