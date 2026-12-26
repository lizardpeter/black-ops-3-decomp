"""Store XAnim pool initialization, including both ends of the free list."""
from xanim_fixture import POOL, STRIDE


def dirty_pool(seed):
    def setup(w):
        for index in (0, 1, seed * 251, 5998, 5999):
            w.write(POOL + index * STRIDE, bytes([seed + 1]) * STRIDE)
    return setup


CASES = [
    {"symbol": "?XAnimInit@@YAXXZ", "ret": "void",
     "inputs": [{"args": [], "setup": dirty_pool(i)} for i in range(20)]},
]
