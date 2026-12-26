"""Store blend duration adjustment, notify selection, and parent propagation."""
from struct import pack, pack_into

from harness import HEAP
from test_xanim_clone import ALLOCATE, INTERN_MAP, allocate, fake_map

from xanim_fixture import attach_empty_parts, POOL, STRIDE, setup_tree, tree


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


def setup_obj(seed):
    def setup(w):
        setup_goal(seed)(w)
        w.write(POOL + 10 * STRIDE, bytes(8 * STRIDE))
        for i in range(10, 18):
            w.u32(POOL + STRIDE * i + 0x50, 2)
            w.write(POOL + STRIDE * i + 0x10, b"\xa5" * 0x2E)
        if seed % 3 == 1:
            for i in range(1, 8):
                w.write(POOL + STRIDE * i + 0x2A, pack("<H", i))

    return setup


def object_goals(all_ancestors):
    for seed, i, args in goals():
        obj = bytearray(0x400)
        pack_into("<Q", obj, 0, HEAP + 0x200)
        obj[0x200:] = tree(seed)
        pack_into("<Q", obj, 0x200, HEAP + 0x240)
        attach_empty_parts(obj)
        root = [seed % 4] if all_ancestors else []
        yield {"args": [bytes(obj), i - 1, *root, *args, seed % 2], "setup": setup_obj(seed)}


ALLOC = {"fakes": {ALLOCATE: allocate, INTERN_MAP: fake_map}, "observe": {ALLOCATE: "qiiiiq"}}
OBJECTS = list(object_goals(False))
ANCESTORS = list(object_goals(True))
CASES += [
    {"symbol": "?XAnimSetGoalWeight@@YAHPEAUDObj@@HMMMIIH@Z", "ret": "int", **ALLOC, "inputs": OBJECTS},
    {"symbol": "?XAnimSetCompleteGoalWeight@@YAHPEAUDObj@@HMMMIIH@Z", "ret": "int", **ALLOC, "inputs": OBJECTS},
    {"symbol": "?XAnimSetGoalWeightKnob@@YAHPEAUDObj@@HMMMIIH@Z", "ret": "int", **ALLOC, "inputs": OBJECTS},
    {"symbol": "?XAnimSetCompleteGoalWeightKnob@@YAHPEAUDObj@@HMMMIIH@Z", "ret": "int", **ALLOC, "inputs": OBJECTS},
    {"symbol": "?XAnimSetGoalWeightKnobAll@@YAHPEAUDObj@@HHMMMIIH@Z", "ret": "int", **ALLOC, "inputs": ANCESTORS},
    {"symbol": "?XAnimSetCompleteGoalWeightKnobAll@@YAHPEAUDObj@@HHMMMIIH@Z", "ret": "int", **ALLOC, "inputs": ANCESTORS},
]
