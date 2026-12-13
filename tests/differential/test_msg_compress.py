"""Hand-written cases for qcommon/msg.cpp: MSG_ReadBitsCompress (142223C90).

Arguments: the packet (from), its size, and the output buffer (to, 0x11000 bytes, so writes up to the 0x10000 limit and
a little past it are compared). msgHuff_decompressorTree points at a small tree built in scratch for each input:
inner nodes (symbol 0x101) and leaves 'A' (0), 'B' (10), 'C' (110), 0x100 (1110, stored as byte 0) and nothing past
1111 (a null child, which the original turns into a 0 without consuming bits). The inflater (sub_142393D30) is faked
and observed with its lengths.

Inputs: each mode (0 copy, 1 Huffman, 2 inflate, others) with sizes 1, 2, small, 0x10000, 0x10001, 0x10002; Huffman
streams that decode to more than 0x10000 bytes, run off the tree, or end mid-code. Sizes of 0 and below crash the
original in mode 0 (B0096) and are in tests/enhanced/test_msg_compress.py instead; in modes 1 and 2 they are here.

Mutation check: see the commit adding this file.
"""
import random
import struct

from harness import SCRATCH

SYM = "?MSG_ReadBitsCompress@@YAHPEBEHPEAE@Z"
TREE_PTR = 0x148E304D8
NODES = SCRATCH + 0x90000
FROM, TO = 0x14000, 0x11000

# (left, right, symbol): index 0 is the root
TREE = [(1, 2, 0x101), (None, None, 0x41), (3, 4, 0x101), (None, None, 0x42), (5, 6, 0x101), (None, None, 0x43),
        (7, None, 0x101), (None, None, 0x100)]


def tree_setup(w):
    addr = [NODES + 0x40 * i for i in range(len(TREE))]
    for i, (l, r, sym) in enumerate(TREE):
        w.write(addr[i], struct.pack("<QQ", addr[l] if l is not None else 0, addr[r] if r is not None else 0)
                + bytes(0xC) + struct.pack("<i", sym))
    w.u64(TREE_PTR, addr[0])


def huff(codes):
    """Pack a string of '0'/'1' bits, first bit in each byte's lowest bit."""
    out = bytearray((len(codes) + 7) // 8)
    for i, c in enumerate(codes):
        if c == "1":
            out[i >> 3] |= 1 << (i & 7)
    return bytes(out)


def one(mode, body, size=None, no_tree=False):
    data = bytes([mode]) + body
    size = len(data) if size is None else size
    buf = (data + bytes(FROM))[:FROM]
    return {"args": [buf, size, bytes(TO)], "setup": (lambda w: w.u64(TREE_PTR, 0)) if no_tree else tree_setup}


FAKES = {"sub_142393D30": lambda mu: 0x1234}
OBSERVE = {"sub_142393D30": "qiqii"}


def inputs():
    r = random.Random(98)
    out = []
    for n in (0, 1, 7, 0x100, 0xFFFF, 0x10000, 0x10001):
        out.append(one(0, r.randbytes(min(n, FROM - 1)), size=n + 1))
    codes = {"A": "0", "B": "10", "C": "110", "Z": "1110"}
    for text in ("A", "ABC", "CBA" * 20, "Z" * 5, "B" * 100):
        out.append(one(1, huff("".join(codes[c] for c in text))))
    out.append(one(1, huff("0" * 7 + "110" + "0" * 6)))  # a code across a byte boundary, a 1 just past it
    out.append(one(1, huff("0" * 5 + "1110" + "0" * 7)))
    out.append(one(1, huff("1111" * 8)))                  # runs off the tree: zeros without consuming bits
    out.append(one(1, huff("11")))                        # ends mid-code
    out.append(one(1, bytes(0x2001)))                     # all 'A': 0x10008 symbols, past the limit
    out.append(one(1, bytes(0x1FFF)))
    out.append(one(1, b"\x00\x01", no_tree=True))
    for size in (1, 0, -1, -100, 0x10001, 0x10002):
        out.append(one(1, bytes(4), size=size))
    for size in (1, 5, 0x10001, 0, -7):
        out.append(one(2, r.randbytes(8), size=size))
    for mode in (3, 0x80, 0xFF):
        out.append(one(mode, r.randbytes(8)))
    return out


# the 0x10000-byte output limit takes ~65536 decoded symbols to reach: more than the default instruction limit
CASES = [{"symbol": SYM, "ret": "int", "inputs": inputs(), "fakes": FAKES, "observe": OBSERVE, "limit": 20_000_000}]
