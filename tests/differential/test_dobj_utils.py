"""Store DObj bone lookups and traversal of models with one or more roots."""
import random
from struct import pack, pack_into

from harness import HEAP

from dobj_fixture import dobj


OBJECTS = [dobj(i, [6, 0, 11, 3][:i % 5]) for i in range(10)]
BONES = (-1, 0, 1, 2, 5, 6, 7, 8, 15, 16, 17, 18, 19, 20, 300)


def by_index():
    return [[obj, i, name, b"\xcc" * 4] for obj in OBJECTS[:5]
            for i in (-1, 0, 1, 2, 3, 4) for name in (1, 6, 202, 303, 0)]


def by_mask():
    return [[OBJECTS[4], name, pack("<h", index), mask]
            for mask in (0, 1, 2, 4, 8, -1)
            for name in (1, 4, 202, 303, 500)
            for index in (-2, -1, 0, 3, 6, 7, 17, 500)]


def descendants():
    # Non-zero offset and guard bytes on both sides distinguish truncation from overwriting siblings.
    return [[dobj(i, [6, 0, 11, 3]), parent, b"\xcc" * 52, limit, model, i % 4]
            for i in range(12) for parent in (0, 1, 6, 7, 15, 17, 19, 20)
            for limit, model in ((1, 0), (3, b"paRT2\0"), (16, 0), (16, b"Part0\0"))]


def bone_info():
    for i in range(80):
        obj = bytearray(dobj(i, [8, 5, 0, 9][:i % 5]))
        pack_into("<Q", obj, 0x10, HEAP + 0x138)
        pack_into("<H", obj, 0x11C, int(i % 7 != 0))
        if i % 3:
            pack_into("<Q", obj, 0x138, HEAP + 0x140)
            pack_into("<i", obj, 0x1C0, i % 4)
            if i % 8:
                pack_into("<Q", obj, 0x140 + 0x20 * (i % 4), HEAP + 0x240)
        yield [bytes(obj), b"\xcc" * 200]


def angles():
    r = random.Random(0x1423FCE70)
    yield bytes(12)
    yield pack("<3f", -0.0, 0, -0.0)
    yield pack("<3f", 90, 180, -90)
    for _ in range(120):
        yield pack("<3f", *(r.uniform(-720, 720) for _ in range(3)))


def local_tags():
    for i, rotation in enumerate(angles()):
        obj = bytearray(b"\xcc" * 0x400)
        pack_into("<QQ", obj, 0x58, HEAP + 0x200 if i % 5 else 0, HEAP + 0x300 if i % 7 else 0)
        pack_into("<H", obj, 0x124, 0x410 if i % 2 else 0x800)
        yield [bytes(obj), pack("<3f", -0.0, i, -i), rotation if i % 3 else 0, i % 8]


CASES = [
    {"symbol": "?DObjGetBoneInfo@@YAXPEBUDObj@@PEAPEAUXBoneInfo@@@Z", "ret": "void", "inputs": list(bone_info())},
    {"symbol": "?DObjSetLocalTagInternal@@YAXPEAUDObj@@PEBM1F@Z", "ret": "void", "inputs": list(local_tags())},
    {"symbol": "?DObjSetAngles@@YAXPEAUDObjAnimMat@@PEBM@Z", "ret": "void",
     "inputs": [[b"\xcc" * 32, rotation] for rotation in angles()]},
    {"symbol": "?DObjGetModelBoneIndex@@YAHPEBUDObj@@HIPEAF@Z", "ret": "int", "inputs": by_index()},
    {"symbol": "?DObjGetBoneIndex@@YAHPEBUDObj@@IPEAFI@Z", "ret": "int", "inputs": by_mask()},
    {"symbol": "?DObjGetModelIndexFromBoneIndex@@YAHPEBUDObj@@FPEAH@Z", "ret": "int",
     "inputs": [[obj, bone, b"\xcc" * 8] for obj in OBJECTS for bone in BONES]},
    {"symbol": "?DObjGetParentBone@@YAFPEBUDObj@@F@Z", "ret": "short",
     "inputs": [[obj, bone] for obj in OBJECTS for bone in BONES]},
    {"symbol": "?DObjGetChildBones@@YAHPEBUDObj@@FPEAFHPEBDH@Z", "ret": "int", "inputs": descendants()},
    {"symbol": "?DObjGetAllChildBones@@YAHPEBUDObj@@FPEAFHPEBDH@Z", "ret": "int", "inputs": descendants()},
]
