"""Store XAnim cloning, restart and parent construction with deterministic pool allocation."""
from struct import pack, pack_into

from harness import HEAP, SCRATCH
from xanim_fixture import attach_empty_parts, NODES, POOL, STRIDE, setup_tree, tree


ALLOCATE = 0x142400F70
FREE = 0x1423FE440
INTERN_MAP = 0x14137DAF0
# Keep script reference counts in unused mapped records so atomic increments are compared too.
REFS = POOL + 100 * STRIDE
CURSOR = SCRATCH + 0x8000


def allocate(mu):
    n = mu.mem_read(CURSOR, 1)[0]
    mu.mem_write(CURSOR, bytes([n + 1]))
    return 10 + n


def setup(seed, notify=False):
    def init(w):
        setup_tree(seed)(w)
        w.u64(0x143B1F308, REFS)
        w.write(REFS, bytes(0x300))
        w.write(POOL + 10 * STRIDE, b"\xcc" * (8 * STRIDE))
        for i in range(10, 18):
            w.u32(POOL + STRIDE * i + 0x48, 0)
        for i in range(1, len(NODES)):
            base = POOL + i * STRIDE
            w.write(base + 0x28, pack("<HH", i, i if seed % 5 else i + 1))
            if notify:
                w.write(base + 0x34, pack("<IHHH", 10 + i, 40 + i, 50 + i, 60 + i))

    return init


def clones(mode):
    for seed in range(32 if mode == "tree" else 12):
        source = bytearray(tree(seed))
        pack_into("<i", source, 0xC, seed - 1)
        dest = pack("<Qii", 0, seed % 2, 100)
        for i in range(1, 8):
            if mode == "tree":
                args = [bytes(source), dest]
            elif mode == "reset":
                args = [bytes(source), i, seed]
            else:
                args = [bytes(source), dest, i, seed]
            yield {"args": args, "setup": setup(seed, True)}
            if mode == "tree":
                break


def restarts():
    for seed in range(16):
        buf = bytearray(tree(seed))
        pack_into("<H", buf, 0x68 + 24 + 16, 4 if seed % 3 else 0)
        for i in range(1, 8):
            yield {"args": [bytes(buf), i, ("f", 0.5 if seed % 2 else 0)], "setup": setup(seed)}


def parents(alloc):
    for seed in range(16):
        obj = bytearray(0x500)
        pack_into("<Q", obj, 0, HEAP + 0x200)
        obj[0x200:0x400] = tree(seed)
        pack_into("<Q", obj, 0x200, HEAP + 0x240)
        attach_empty_parts(obj)
        if seed % 3 == 0:
            pack_into("<I", obj, 0x208, 0)
        for i in range(7):
            args = [bytes(obj), i]
            if alloc:
                args.append(seed % 2)
            yield {"args": args, "setup": setup(seed)}


def fake_map(mu):
    return 91


def free(mu):
    return None


# Observe every argument to the engine allocator, including parent index, insertion order and DObj.
ALLOCATOR = {"fakes": {ALLOCATE: allocate}, "observe": {ALLOCATE: "qiiiiq"}}
CASES = [
    {"symbol": "?XAnimCheckFreeInfo@@YAXPEAUXAnimTree@@IHH@Z", "ret": "void", "fakes": {FREE: free}, "observe": {FREE: "qii"},
     "inputs": [{"args": [tree(seed), i, seed % 2, seed - 1], "setup": setup(seed)}
                for seed in range(16) for i in range(1, 8)]},
    {"symbol": "?XAnimCloneInitTime@@YAIPEAUXAnimTree@@II@Z", "ret": "int", **ALLOCATOR, "inputs": list(clones("reset"))},
    {"symbol": "?XAnimRestartNode@@YAIPEAUXAnimTree@@IM@Z", "ret": "int", **ALLOCATOR, "inputs": list(restarts())},
    {"symbol": "?XAnimRestart@@YAIPEAUXAnimTree@@IM@Z", "ret": "int", **ALLOCATOR, "inputs": list(restarts())},
    {"symbol": "?XAnimCloneAnimTree_r@@YAXPEBUXAnimTree@@PEAU1@II@Z", "ret": "void", **ALLOCATOR, "inputs": list(clones("branch"))},
    {"symbol": "?XAnimCloneClientAnimTree_r@@YAXPEBUXAnimTree@@PEAU1@II@Z", "ret": "void", **ALLOCATOR, "inputs": list(clones("branch"))},
    {"symbol": "?XAnimCloneAnimTree@@YAXPEBUXAnimTree@@PEAU1@@Z", "ret": "void", "fakes": {ALLOCATE: allocate, FREE: free},
     "observe": {ALLOCATE: "qiiiiq", FREE: "qii"}, "inputs": list(clones("tree"))},
    {"symbol": "?XAnimEnsureGoalWeightParent@@YAIPEAUDObj@@H@Z", "ret": "int", **ALLOCATOR, "inputs": list(parents(False))},
    {"symbol": "?XAnimAllocInfoIndex@@YAIPEAUDObj@@HH@Z", "ret": "int", "fakes": {ALLOCATE: allocate, INTERN_MAP: fake_map},
     "observe": {ALLOCATE: "qiiiiq"}, "inputs": list(parents(True))},
]
