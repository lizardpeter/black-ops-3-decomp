"""Store blend duration adjustment, notify selection, and parent propagation."""
from struct import pack

from xanim_fixture import POOL, STRIDE, setup_tree, tree


def setup_goal(seed):
    def setup(w):
        setup_tree(seed)(w)
        refs = POOL + 100 * STRIDE
        w.u64(0x143B1F308, refs)
        w.write(refs, bytes(0x300))
        for i in range(1, 4):
            w.write(POOL + i * STRIDE + 8, pack("<H", (seed + i) & 0x43))
    return setup


def goals():
    for seed in range(24):
        for i in range(1, 8):
            weight = (0, 0.0005, 0.001, 0.25, 0.5, 1, 1.25)[(seed + i) % 7]
            time = (0, 0.1, 0.7, 2)[seed % 4]
            yield seed, i, [("f", weight), ("f", time), ("f", (seed - 4) * 0.25), seed % 3, i * 0x10003]


NODES = [{"args": [tree(seed), i, *args], "setup": setup_goal(seed)} for seed, i, args in goals()]
CASES = [
    {"symbol": "?XAnimSetGoalWeightNode@@YAHPEAUXAnimTree@@IMMMII@Z", "ret": "int", "inputs": NODES},
    {"symbol": "?XAnimSetCompleteGoalWeightNode@@YAHPEAUXAnimTree@@IMMMII@Z", "ret": "int", "inputs": NODES},
]
