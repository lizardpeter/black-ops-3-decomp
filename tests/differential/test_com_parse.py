"""Per-thread parse stacks, token positions and quoted CSV fields."""
import struct

from harness import HEAP, TLS_BLOCK
import syms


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
