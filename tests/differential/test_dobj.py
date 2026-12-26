"""Store collision and bone queries including empty models and null collision geometry."""
from dobj_fixture import dobj


OUT = b"\xcc" * 16
OBJECTS = [dobj(i, [6, 0, 11, 3][:i % 5]) for i in range(100)]


def by_name():
    obj = dobj(17, [6, 0, 11, 3])
    return [[obj, model, name, index.to_bytes(2, "little", signed=True)]
            for model in (b"PART0\0", b"part2\0", b"Part1\0", b"other\0", 0)
            for name in (1, 4, 208, 500)
            for index in (-1, 0, 3, 6, 13, 127)]


CASES = [
    {"symbol": "?DObjGetModelBoneIndex@@YAHPEBUDObj@@PEBDIPEAF@Z", "ret": "int", "inputs": by_name()},
    {"symbol": "?DObjGetBounds@@YAXPEBUDObj@@PEAM1@Z", "ret": "void", "inputs": [[obj, OUT, OUT] for obj in OBJECTS]},
    {"symbol": "?DObjGetBoneNameId@@YAIPEBUDObj@@F@Z", "ret": "int",
     "inputs": [[obj, bone] for obj in OBJECTS[:12] for bone in (0, 1, 5, 6, 8, 16, 17, 19, 20, 255)]},
    {"symbol": "?DObjGetContents@@YAIPEBUDObj@@@Z", "ret": "int", "inputs": [[obj] for obj in OBJECTS]},
    {"symbol": "?DObjHasContents@@YAHPEBUDObj@@I@Z", "ret": "int",
     "inputs": [[obj, mask] for obj in OBJECTS[:30] for mask in (0, 1, 0x55555555, 0x80000000, 0xFF00, -1)]},
    {"symbol": "?DObjGetCollmap@@YAPEAUPhysGeomList@@PEBUDObj@@@Z", "ret": "int64", "inputs": [[obj] for obj in OBJECTS]},
    {"symbol": "?DObjGetBoneBounds@@YAHPEBUDObj@@HFPEAM1@Z", "ret": "int",
     "inputs": [[obj, i, bone, OUT, OUT] for obj in OBJECTS[:25] for i in range(obj[0x122])
                for bone in (-1, 0, 1, 2, 3)]},
]
