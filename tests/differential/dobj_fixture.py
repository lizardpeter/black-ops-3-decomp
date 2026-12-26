"""Store DObj fixtures. All nested pointers land in the first argument buffer."""
import random
from struct import pack_into

from harness import HEAP


def dobj(seed, counts):
    r = random.Random(seed)
    buf = bytearray(0x300 + 0x800 * len(counts))
    pack_into("<Q", buf, 0x18, HEAP + 0x200)
    pack_into("<f", buf, 0x10C, (-0.0, 0.0, r.uniform(-200, 200))[seed % 3])
    pack_into("<hB", buf, 0x120, sum(counts), len(counts))
    for i, bones in enumerate(counts):
        base = 0x300 + 0x800 * i
        addr = HEAP + base
        pack_into("<Q", buf, 0x200 + 8 * i, addr)
        roots = min(bones, 1 + seed % 2)
        pack_into("<QBB6xQQ", buf, base, addr + 0x160, bones, roots, addr + 0x180, addr + 0x200)
        pack_into("<8s", buf, base + 0x160, f"Part{i}".encode())
        for j in range(bones):
            pack_into("<I", buf, base + 0x180 + 4 * j, i * 100 + j + 1 if j else 1)
            if j >= roots:
                buf[base + 0x200 + j - roots] = j - r.randrange(j)
        surfs = min(bones, (i + seed) % 5)
        pack_into("<QiIQ", buf, base + 0xD8, addr + 0x220, surfs, 1 << r.randrange(32), addr + 0x380)
        for j in range(surfs):
            pack_into("<6fh", buf, base + 0x22C + 0x30 * j, *(r.uniform(-20, 20) for _ in range(6)), j % 3)
        maps = (seed + i) % 4
        pack_into("<B", buf, base + 0x118, maps)
        pack_into("<Q", buf, base + 0x130, addr + 0x2E0)
        for j in range(maps):
            geom = base + 0x320 + 0x20 * j
            if r.randrange(3):
                pack_into("<Q", buf, base + 0x2E0 + j * 16, HEAP + geom)
                pack_into("<I", buf, geom + 0x10, 1 << r.randrange(32))
    return bytes(buf)
