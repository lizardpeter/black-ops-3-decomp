"""XAnim bone remapping and last-reference release in the script string table."""
from struct import pack, pack_into

from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9

from harness import HEAP
from xanim_fixture import POOL, STRIDE, setup_tree


INTERN_MAP = 0x14137DAF0
FREE = 0x14137E030
REFS = POOL + 100 * STRIDE


def setup(seed):
    def init(w):
        setup_tree(seed)(w)
        w.u64(0x143B1F308, REFS)
        for i in range(4, 8):
            parts = bytearray(0x100)
            pack_into("<H", parts, 0x42, i - 4)
            pack_into("<Q", parts, 0x68, w.alloc(pack("<III", 4095, 2047, 6143)))
            w.u64(POOL + STRIDE * i + 8, w.alloc(bytes(parts)))
            # Vary user flags and refcount independently. Give each old map room for its header.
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


def intern(mu):
    # Echo the initialized bytes into an input buffer for byte-for-byte comparison.
    # Store passes a size that includes two uninitialized bytes of stack padding.
    data = mu.mem_read(mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_R8) - 2)
    size = mu.reg_read(UC_X86_REG_R8)
    user = mu.reg_read(UC_X86_REG_RDX)
    kind = mu.reg_read(UC_X86_REG_R9)
    mu.mem_write(HEAP + 0x380, pack("<III", size, user, kind) + bytes(data))
    return 91


def maps():
    for seed in range(72):
        parts = bytearray(0x500)
        table = bytearray(0x4000)
        pack_into("<H", parts, 0x42, seed % 32)
        pack_into("<Q", parts, 0x68, HEAP + 0x100)
        for i in range(32):
            pack_into("<I", parts, 0x100 + 4 * i, 2047 + (i % 9) * 2048)
        for i, index in enumerate((0, 31, 32, 383, 0x8000, 0x8101, seed)):
            pack_into("<IH", table, ((2047 + i) & 2047) * 8, 2047 + i * 2048, index)
        yield [bytes(parts), bytes(table)]


FAKES = {INTERN_MAP: intern, FREE: lambda mu: None}
CASES = [
    {"symbol": "?XAnimGetAnimMap@@YAIPEBUXAnimParts@@PEBUXModelNameMap@@@Z", "ret": "int", "fakes": FAKES,
     "inputs": list(maps())},
    {"symbol": "?XAnimResetAnimMap_r@@YAXPEAUXModelNameMap@@I@Z", "ret": "void", "fakes": FAKES,
     "observe": {FREE: "iqi"}, "inputs": list(resets(False))},
    {"symbol": "?XAnimResetAnimMap@@YAXPEAUDObj@@I@Z", "ret": "void", "fakes": FAKES,
     "observe": {FREE: "iqi"}, "inputs": list(resets(True))},
]
