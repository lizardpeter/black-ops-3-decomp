"""Store filename extensions, unsigned decimal parsing, counted copies and affixes."""
import random


def paths():
    return [[s + b"\0"] for s in (
        b"", b".", b"..", b".hidden", b"a", b"ab.", b"x.cfg", b"abc.def.ghi", b".a.b.", b"../folder",
        b"dir.txt/file", b"dir.txt\\file", b"one/two.bak/", b"one\\two.bak\\", b"dir.x/.y", b"f.a/b.c",
        b"./.f", b"a.b\\c.d/e", b"a\0b.ext", b"\xff.ext", b"a:b.c", b"a" * 200 + b".b")]


def numbers():
    cases = [b"", b"0", b"1", b"00012", b" 42", b"+3", b"-1", b"12.3", b"09z", b"9\0z", b"4294967295",
             b"4294967296", b"5000000000", b"9999999999", b"4294967296!", b"9" * 100]
    r = random.Random(0x1423B4640)
    cases.extend(str(r.randrange(10**11)).encode() for _ in range(80))
    cases.extend(bytes([i]) for i in range(256))
    return [[0]] + [[s + b"\0"] for s in cases]


def copies():
    return [[dest, size, source, count]
            for dest in (0, b"\xCC" * 24) for size in (0, 1, 3, 4, 5, 12)
            for source in (0, b"\0", b"abc\0", b"a\x80bc\0")
            for count in (0, 1, 3, 4, 5, 12, 2**64 - 1)]


def affixes():
    return [[s + b"\0", token + b"\0"] for s in (b"", b"a", b"abc", b"ABC", b"a\x80c", b"\x80", b"abc\0d")
            for token in (b"", b"a", b"ab", b"c", b"bc", b"abc", b"AB", b"abcd", b"\x80", b"\x80c")]


CASES = [
    {"symbol": "?Com_GetExtensionSubString@@YAPEBDPEBD@Z", "ret": "int64", "inputs": paths()},
    {"symbol": "?I_atoui@@YAIPEBD@Z", "ret": "int", "inputs": numbers()},
    {"symbol": "?I_strncpy@@YAXPEAD_KPEBD1@Z", "ret": "void", "inputs": copies()},
    {"symbol": "?I_strendswith@@YA_NPEBD0@Z", "ret": "char", "inputs": affixes()},
    {"symbol": "?I_strstartswith@@YA_NPEBD0@Z", "ret": "char", "inputs": affixes()},
]
