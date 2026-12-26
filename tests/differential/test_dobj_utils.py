"""Store DObj bone lookups and traversal of models with one or more roots."""
from struct import pack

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


CASES = [
    {"symbol": "?DObjGetModelBoneIndex@@YAHPEBUDObj@@HIPEAF@Z", "ret": "int", "inputs": by_index()},
    {"symbol": "?DObjGetBoneIndex@@YAHPEBUDObj@@IPEAFI@Z", "ret": "int", "inputs": by_mask()},
    {"symbol": "?DObjGetModelIndexFromBoneIndex@@YAHPEBUDObj@@FPEAH@Z", "ret": "int",
     "inputs": [[obj, bone, b"\xcc" * 8] for obj in OBJECTS for bone in BONES]},
    {"symbol": "?DObjGetParentBone@@YAFPEBUDObj@@F@Z", "ret": "short",
     "inputs": [[obj, bone] for obj in OBJECTS for bone in BONES]},
    {"symbol": "?DObjGetChildBones@@YAHPEBUDObj@@FPEAFHPEBDH@Z", "ret": "int", "inputs": descendants()},
    {"symbol": "?DObjGetAllChildBones@@YAHPEBUDObj@@FPEAFHPEBDH@Z", "ret": "int", "inputs": descendants()},
]
