"""Store XAnimInfo records with duplicate siblings and a three-level hierarchy."""
import random
from struct import pack_into

from harness import HEAP


POOL = 0x159B81920
STRIDE = 0x58
# (animation id, next sibling, first child, parent). Node 3 duplicates 2, hiding its child 7.
NODES = ((0, 0, 0, 0), (1, 0, 2, 0), (2, 3, 5, 1), (2, 4, 7, 1),
         (3, 0, 0, 1), (4, 6, 0, 2), (5, 0, 0, 2), (6, 0, 0, 3))


def tree(seed):
    data = bytearray(0x200)
    pack_into("<QI", data, 0, HEAP + 0x40, int(seed % 9 != 8))
    pack_into("<I", data, 0x44, 7)
    for i in range(7):
        entry = 0x68 + 24 * i
        if i < 3:
            pack_into("<HH4xH6xHH", data, entry, 1, 2, 0, (seed << 4) ^ (i << 5), 1 + 2 * i)
        else:
            pack_into("<HH4xH", data, entry, 1, 0, 1 + (i % 2))
    return bytes(data)


def setup_tree(seed):
    def setup(w):
        r = random.Random(seed)
        buf = bytearray(STRIDE * len(NODES))
        for i, (anim, sibling, children, parent) in enumerate(NODES):
            base = STRIDE * i
            if not i:
                continue
            if i == 1 and seed % 5 == 0:
                anim = 0
            if children:
                pack_into("<H", buf, base + 8, (seed + i) * 4)
            else:
                parts = bytearray(0xD0)
                pack_into("<B", parts, 0x25, (seed + i) % 2)
                pack_into("<f", parts, 0x54, r.choice((0, 1, 5, r.uniform(0, 20))))
                pack_into("<Q", buf, base + 8, w.alloc(bytes(parts)))
                pack_into("<I", buf, base + 0x30, i)
            pack_into("<6fHH", buf, base + 0x10, r.random(), r.random(), r.random(),
                      r.choice((0, 0.5, 1, 1.1)), r.choice((0, 0.5, 1, r.random())), r.uniform(-2, 3), i, i + 1)
            pack_into("<h", buf, base + 0x3A, i + 10)
            if i == 2 and seed % 6 == 0:
                children = 0  # Empty blend with an active duplicate sibling.
            pack_into("<IIII", buf, base + 0x44, sibling, children, parent, anim)
        w.write(POOL, buf)

    return setup


def trees(arg_builder, seeds=16):
    return [{"args": arg_builder(tree(seed), i, seed), "setup": setup_tree(seed)}
            for seed in range(seeds) for i in range(8)]


def attach_empty_parts(obj):
    """Supply the leaf entries of the embedded DObj tree with an empty XAnimParts."""
    obj.extend(bytes(0x100))
    for i in range(3, 7):
        pack_into("<Q", obj, 0x278 + i * 24, HEAP + 0x400)
