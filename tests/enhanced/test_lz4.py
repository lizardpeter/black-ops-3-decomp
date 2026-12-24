"""P0094: the game's LZ4 is 1.11.1's.

- blocks packed by either version unpack with both, and with the decoder below, written from the block format;
- damaged and cut-off blocks and outputs that are too small are refused, and never write outside the output;
- LZ4_compress_default gives 0 when there is no room or no memory, and frees its state.
"""
import random

from exe_callers import Heap
from harness import SCRATCH

AREA, AREA_SIZE = SCRATCH + 0x80000, 0x70000
GUARD = b"\xCC" * 64


def unpack(b):
    out, i = bytearray(), 0
    while True:
        token = b[i]
        i += 1
        n = token >> 4
        if n == 15:
            while True:
                n += b[i]
                i += 1
                if b[i - 1] != 255:
                    break
        out += b[i:i + n]
        i += n
        if i == len(b):
            return bytes(out)
        offset = b[i] | b[i + 1] << 8
        i += 2
        n = token & 15
        if n == 15:
            while True:
                n += b[i]
                i += 1
                if b[i - 1] != 255:
                    break
        assert 0 < offset <= len(out)
        for _ in range(n + 4):
            out.append(out[-offset])


def samples():
    r = random.Random(9)
    words = [r.randbytes(r.randrange(3, 30)) for _ in range(60)]
    text = b"".join(r.choice(words) for _ in range(4000))
    return [b"a", b"abcdefghijklm", bytes(300), b"ab" * 4000, text[:9000], text[:70000], r.randbytes(5000), bytes(70000)]


def bound(n):
    return n + n // 255 + 16


def run(env, name, original, data, cap, heap):
    heap.start()
    got = env.call(name, [data + b"\xEE" * 16, b"\xCC" * cap + GUARD, len(data), cap], "int", fakes=heap.fakes(), original=original,
                   limit=60_000_000)
    assert not isinstance(got[0], str), got[0]
    out = got[1][1]
    assert out[cap:] == GUARD, "wrote past the output"
    assert not heap.live, "memory not freed"
    return got[0], out[:cap]


def test_lz4_round_trips(env):
    heap = Heap(AREA, AREA_SIZE)
    for data in samples():
        sizes = []
        for original in (True, False):
            n, packed = run(env, "LZ4_compress_default", original, data, bound(len(data)), heap)
            assert unpack(packed[:n]) == data
            sizes.append(n)
            for reader in (True, False):
                for cap in (len(data), len(data) + 100):
                    m, out = run(env, "LZ4_decompress_safe", reader, packed[:n], cap, heap)
                    assert m == len(data) and out[:m] == data, (len(data), original, reader, cap, m)
        assert sizes[1] <= sizes[0] + sizes[0] // 20 + 16, sizes


def test_lz4_refuses(env):
    heap, r = Heap(AREA, AREA_SIZE), random.Random(4)
    data = samples()[4][:6000]
    n, packed = run(env, "LZ4_compress_default", True, data, bound(len(data)), heap)
    packed = packed[:n]
    for cap in (0, 1, 100, len(data) - 1):
        assert run(env, "LZ4_decompress_safe", False, packed, cap, heap)[0] < 0, cap
    for k in (1, 2, 50, n - 1):
        got, out = run(env, "LZ4_decompress_safe", False, packed[:k], len(data), heap)
        assert got < 0 or out[:got] == data[:got] and got < len(data), k
    refused = 0
    for _ in range(150):  # whatever the damage does, `run` checks that nothing outside the output changes
        b = bytearray(packed)
        for _ in range(r.randrange(1, 6)):
            b[r.randrange(n)] = r.randrange(256)
        refused += run(env, "LZ4_decompress_safe", False, bytes(b), len(data), heap)[0] < 0
    assert refused > 50, refused


def test_lz4_no_room_or_memory(env):
    data = samples()[6]
    heap = Heap(AREA, AREA_SIZE)
    for cap in (0, 1, 500, len(data) - 1):
        assert run(env, "LZ4_compress_default", True, data, cap, heap)[0] == run(env, "LZ4_compress_default", False, data, cap, heap)[0] == 0
    heap = Heap(AREA, AREA_SIZE, refuse=1)
    assert run(env, "LZ4_compress_default", False, data, bound(len(data)), heap)[0] == 0
    assert heap.count == 1
