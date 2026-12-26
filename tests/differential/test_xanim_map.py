"""XAnim bone remapping and last-reference release in the script string table."""
from struct import pack, pack_into

from harness import HEAP
from xanim_fixture import POOL, STRIDE, setup_tree


GET_MAP = 0x1423FDE90
FREE = 0x14137E030
REFS = POOL + 100 * STRIDE


def setup(seed):
    def init(w):
        setup_tree(seed)(w)
        w.u64(0x143B1F308, REFS)
        for i in range(4, 8):
            # Vary packed user flags and refcount independently. Give each old map room for its header.
            key = 8 * i
            w.u32(POOL + STRIDE * i + 0x30, key)
            w.u32(REFS + 28 * key, (seed << 16) | (1 + (i + seed) % 3))
            w.write(REFS + 28 * key + 0x34, pack("<H", i * seed))
    return init


def resets(root):
    for seed in range(12):
        obj = bytearray(0x400)
        pack_into("<Q", obj, 0x18, HEAP + 0x200)
        pack_into("<B", obj, 0x122, seed % 2)
        pack_into("<Q", obj, 0x200, HEAP + 0x220)
        pack_into("<BxH4xQ", obj, 0x228, 1, 1, HEAP + 0x300)
        pack_into("<II", obj, 0x300, 2047, 4095)
        for i in range(1, 8):
            yield {"args": [bytes(obj) if root else bytes(0x4000), i], "setup": setup(seed)}


FAKES = {GET_MAP: lambda mu: 91, FREE: lambda mu: None}
CASES = [
    {"symbol": "?XAnimResetAnimMap_r@@YAXPEAUXModelNameMap@@I@Z", "ret": "void", "fakes": FAKES,
     "observe": {GET_MAP: "qq", FREE: "iqi"}, "inputs": list(resets(False))},
    {"symbol": "?XAnimResetAnimMap@@YAXPEAUDObj@@I@Z", "ret": "void", "fakes": FAKES,
     "observe": {GET_MAP: "q", FREE: "iqi"}, "inputs": list(resets(True))},
]
