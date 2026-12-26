"""Store surface names, packed type ids and the vehicle friction table."""
import syms


def change_flags(w):
    # All shipping ids equal the one-based table index. Distinguish the packed field
    # from the index and exercise both edges of the mask.
    w.u32(syms.va("infoParms") + 12, (1 << 26) | (63 << 20) | 0xfffff)


def names():
    inputs = [[0], [b"\0"], [b"DeFaUlT\0"], [b"unknown\0"], [b"wood \0"], [b"\x80ice\0"],
              [b"glass\0car\0"], {"args": [b"bark\0"], "setup": change_flags}]
    for name in (b"bark", b"brick", b"concrete", b"flesh", b"glass", b"grass", b"ice", b"wood",
                 b"metal", b"metalthin", b"metalhollow", b"glassbulletproof", b"watershallow", b"bodyarmor"):
        inputs.extend([[name + b"\0"], [name.upper() + b"\0"], [name[:-1] + b"\0"]])
    return inputs


CASES = [
    {"symbol": "?Com_SurfaceTypeFromName@@YAHPEBD@Z", "ret": "int", "inputs": names()},
    {"symbol": "?Com_SurfaceFrictionScale@@YAMH@Z", "ret": "float",
     "inputs": [[i] for i in range(-1, 64)] + [[-2**31], [2**31 - 1]]},
]
