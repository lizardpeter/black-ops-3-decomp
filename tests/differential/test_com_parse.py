"""Per-thread parse stacks, token positions and quoted CSV fields."""
import struct

from harness import HEAP, TLS_BLOCK
import syms
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX


def session(index, depth, cached=True):
    def setup(w):
        ids = ("s_mainThreadId", "s_renderThreadId", "unk_159804830", "unk_159804838")
        for i, name in enumerate(ids):
            w.u64(syms.va(name), 801 + i)
        w.u64(TLS_BLOCK + 0x2B0, 801 + index if cached else 0)
        for i in range(4):
            address = syms.va("g_parse") + 0x4818 * i
            w.write(address + 0x4400, struct.pack("<i4xQQ", depth, 0x112233, 0x4567))
            for level in {0, depth, depth + 1}:
                w.write(address + 0x440 * level, b"\xCC" * 0x440)
    return setup


def thread_cases(args, count=4):
    return [{"args": args, "setup": session(i, d, cached),
             "fakes": {"KERNEL32.dll!GetCurrentThreadId": lambda mu, i=i: 801 + i}}
            for i in range(count) for d in (0, 1, 14) for cached in (True, False)]


def text_arg(text):
    return struct.pack("<Q", HEAP + 8) + text + b"\0"


FIELDS = [b"", b",", b",abc", b"plain", b"alpha,beta", b"xy,", b"ab\rcd", b"\nnext", b"\r\nnext",
          b'""', b'"in, quotes",end', b'"a""b"c', b'"one\ntwo"', b'abc\r\ndef', b"a" * 1028 + b",more"]
CASES = [
    {"symbol": "?Com_GetParseThreadInfo@@YAPEAUParseThreadInfo@@XZ", "ret": "int64", "inputs": thread_cases([], 5)},
    {"symbol": "?Com_InitParse@@YAXXZ", "ret": "void", "inputs": thread_cases([])},
    {"symbol": "?Com_BeginParseSession@@YAXPEBD@Z", "ret": "void", "inputs": thread_cases([b"config.ini\0"])},
    {"symbol": "?sub_1423B30E0@@YAPEBDPEAPEBDH@Z", "ret": "int64",
     "inputs": [{"args": [text_arg(text), allow], "setup": session(i, i)}
                for text in FIELDS for allow in (0, 1) for i in range(4)]},
]


def tokens(text, flags, unget=False):
    space, quotes, csv, negative, numbers = flags

    def setup(w):
        session(0, 1)(w)
        info = syms.va("g_parse") + 0x440
        w.write(info, b"previous\0")
        w.write(info + 0x404, struct.pack("<i6B", 7, unget, space, quotes, csv, negative, numbers))
        w.write(info + 0x410, struct.pack("<Q", HEAP + 8 + len(text) + 1))
        w.write(info + 0x428, struct.pack("<i4xQ", 5, HEAP + 8))
    return setup


def strchr(mu):
    # The Store parser calls the CRT to test the optional extra characters.
    address = mu.reg_read(UC_X86_REG_RCX)
    c = mu.reg_read(UC_X86_REG_RDX) & 255
    while True:
        byte = mu.mem_read(address, 1)[0]
        if byte == c:
            return address
        if not byte:
            return 0
        address += 1


def token_inputs(ext=False):
    results = []
    words = [b"", b" \t abc def\nnext", b"\r\nnext", b"// ignored\n11", b" /*two\nlines*/ one two",
             b'"left \\"quotes\\" and \\\\ right" token', b'"two\nlines"', b"3.142 11", b".25 + 8", b"-42 -1",
             b"-2.0e+10 end", b"1E-4", b".x", b"file/path.ext", b"_name-23", b"@word3.abc", b"/dir",
             b"\\file", b"!=", b"&& foo", b"++i", b"::", b"->", b"=== 5", b"#define", b"\xffid\xff next",
             b"one two\nthree", b"a" * 1030, b"123" * 345]
    for flags in ((1, 0, 0, 0, 1), (1, 1, 0, 0, 1), (0, 1, 0, 1, 1), (0, 0, 0, 0, 0),
                  (0, 0, 0, 0, 1), (1, 0, 1, 0, 1)):
        for text in FIELDS if flags[2] else words:
            for k in (0, 1):
                arg = text_arg(text) + b"@-\0"
                results.append({"args": [arg, k] if ext else [arg], "setup": tokens(text, flags, not ext and k),
                                "fakes": {"VCRUNTIME140.dll!strchr": strchr}})
    return results


CASES.extend([
    {"symbol": "?Com_ParseExt@@YAPEBDPEAPEBDH@Z", "ret": "int64", "inputs": token_inputs(True)},
    *[{"symbol": f"?{name}@@YAPEBDPEAPEBD@Z", "ret": "int64", "inputs": token_inputs()}
      for name in ("Com_Parse", "Com_ParseOnLine")],
    # With numbers disabled, a long sequence of digits is tokenized a byte
    # at a time. Each I_strcat scans the current line from the start.
    {"symbol": "?Com_ParseRestOfLine@@YAPEBDPEAPEBD@Z", "ret": "int64", "inputs": token_inputs(), "limit": 20000000},
])
