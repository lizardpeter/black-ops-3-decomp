"""P0100 (B0150): the game's JSON is jansson 2.15.1's.

The exe's own small functions around the library run with both versions inside:
- texts read by JSON_Parse are walked in memory as the game's inlined code does it (members in the list at 0x28 of an object, arrays'
  tables, texts and numbers at 0x10) and hold what Python's json reads, the same in both, and are written back by JSON_Print;
- objects and arrays put together and changed with the game's functions (set or add a text, a number, a yes or no, nothing);
- JSON_Unpack's numbers;
- broken texts are refused by both, with nothing kept; values nested without end are refused, where the original's stack runs out.
"""
import json
import random
import re
import struct

import unicorn.x86_const as X

from exe_script import Script, both

LIBRARY = ("utf8_check_string", "json_object", "json_object_get", "json_object_set_new", "json_object_set_new_nocheck", "json_array",
           "json_array_append_new", "json_string_nocheck", "json_delete", "JSON_SetString", "JSON_Unpack", "JSON_Print", "JSON_Parse")
SET_TEXT, SET_NUMBER, SET_BOOL, SET_VALUE, SET_NULL = 0x141EA4C30, 0x141EA4CB0, 0x141EA4D50, 0x141EA4E00, 0x141EA4F00
APPEND_NULL, ARRAY_SIZE, JSON_TRUE = 0x1414943D0, 0x141EA4FC0, 0x1430F78F0
LIVE_FREE = 0x14220EF80  # Com_LiveDeallocate, of the allocator the game gives jansson
CRT = "api-ms-win-crt-"


def signed(v, bits=64):
    v &= (1 << bits) - 1
    return v - (1 << bits) if v >> bits - 1 else v


class Json(Script):
    library = LIBRARY

    def more_fakes(self):
        mu, m = self.env.machine.mu, self.env.machine
        regs = (X.UC_X86_REG_RCX, X.UC_X86_REG_RDX, X.UC_X86_REG_R8, X.UC_X86_REG_R9)

        def arg(i):
            return mu.reg_read(regs[i]) if i < 4 else struct.unpack("<Q", mu.mem_read(mu.reg_read(X.UC_X86_REG_RSP) + 8 + 8 * i, 8))[0]

        def text(at, n=4096):
            out = b""
            while b"\0" not in out and len(out) < n:
                out += bytes(mu.mem_read(at + len(out), min(64, n - len(out))))
            return out.split(b"\0")[0]

        def write(at, data):
            m._emulated_write(at, data)

        def printf(_):
            size, args, out = arg(2), arg(5), b""
            for literal, spec, kind in re.findall(rb"([^%]+)|(%[-#0-9.]*(?:\*|\.\*)?)(I64d|I64u|lld|llu|[a-zA-Z%])", text(arg(3))):
                if literal:
                    out += literal
                    continue
                if kind == b"%":
                    out += b"%"
                    continue
                if b"*" in spec:
                    spec = spec.replace(b"*", b"%d" % signed(struct.unpack("<Q", mu.mem_read(args, 8))[0], 32))
                    args += 8
                raw = struct.unpack("<Q", mu.mem_read(args, 8))[0]
                args += 8
                if kind in (b"g", b"f", b"e"):
                    out += (spec + kind) % struct.unpack("<d", struct.pack("<Q", raw))[0]
                elif kind == b"s":
                    out += (spec + b"s") % text(raw)
                elif kind == b"p":
                    out += b"%016X" % raw
                elif kind == b"c":
                    out += bytes([raw & 0xFF])
                else:
                    bits = 64 if len(kind) == 4 or len(kind) == 3 else 32
                    out += (spec + kind[-1:]) % (signed(raw, bits) if kind[-1:] in b"di" else raw & (1 << bits) - 1)
            if size and arg(1):
                write(arg(1), out[:size - 1] + b"\0")
            return len(out)

        def strtod(_):
            found = re.match(rb"[-+]?\d+(\.\d*)?([eE][-+]?\d+)?", text(arg(0)))[0]
            if arg(1):
                write(arg(1), struct.pack("<Q", arg(0) + len(found)))
            mu.reg_write(X.UC_X86_REG_XMM0, struct.unpack("<Q", struct.pack("<d", float(found)))[0])
            if float(found) in (float("inf"), float("-inf")):
                write(self.errno, struct.pack("<I", 34))

        def strtoi(_):
            found = re.match(rb"[-+]?\d+", text(arg(0)))[0]
            if arg(1):
                write(arg(1), struct.pack("<Q", arg(0) + len(found)))
            v = int(found)
            if not -1 << 63 <= v < 1 << 63:
                write(self.errno, struct.pack("<I", 34))
            return min(max(v, -1 << 63), (1 << 63) - 1)

        def strchr(_):
            at = text(arg(0)).find(bytes([arg(1) & 0xFF]))
            return arg(0) + at if at >= 0 else 0

        def strncpy(_):
            write(arg(0), text(arg(1), arg(2))[:arg(2)].ljust(arg(2), b"\0"))
            return arg(0)

        def memchr(_):
            at = bytes(mu.mem_read(arg(0), arg(2))).find(bytes([arg(1) & 0xFF]))
            return arg(0) + at if at >= 0 else 0
        self.errno = self.data(bytes(4))
        point = self.data(b".\0")
        self.lconv = self.data(struct.pack("<Q", point))
        return {CRT + "stdio-l1-1-0.dll!__stdio_common_vsprintf": printf, CRT + "convert-l1-1-0.dll!strtod": strtod,
                CRT + "convert-l1-1-0.dll!_strtoi64": strtoi, "vcruntime140.dll!strchr": strchr, "vcruntime140.dll!memchr": memchr,
                CRT + "string-l1-1-0.dll!strncpy": strncpy, CRT + "runtime-l1-1-0.dll!_errno": lambda mu: self.errno,
                CRT + "locale-l1-1-0.dll!localeconv": lambda mu: self.lconv, LIVE_FREE: lambda mu: self.heap.release(arg(1))}

    def text(self, s):
        return self.data((s if isinstance(s, bytes) else s.encode()) + b"\0")

    def parse(self, s):
        s = s if isinstance(s, bytes) else s.encode()
        doc = self.data(bytes(0x118))
        return self.call("JSON_Parse", self.text("test"), self.data(s), len(s), doc), doc

    def tree(self, at):
        """The value at an address, read as the game's inlined code reads it; members in their order."""
        kind, refs = struct.unpack("<i4xq", self.read(at, 16))
        q = struct.unpack("<9Q", self.read(at + 0x10, 72)) if kind < 2 else struct.unpack("<Q", self.read(at + 0x10, 8))
        assert refs >= 1 or refs == -1, refs
        if kind == 0:
            out, node, end = {}, struct.unpack("<Q", self.read(at + 0x30, 8))[0], at + 0x28
            while node != end:
                out[self.string(node + 0x20)] = self.tree(struct.unpack("<Q", self.read(node + 0x10, 8))[0])
                node = struct.unpack("<Q", self.read(node + 8, 8))[0]
            assert len(out) == q[0], "the number of members"
            return out
        if kind == 1:
            return [self.tree(struct.unpack("<Q", self.read(q[2] + 8 * i, 8))[0]) for i in range(q[1])]
        if kind == 2:
            return self.string(q[0])
        return signed(q[0]) if kind == 3 else struct.unpack("<d", struct.pack("<Q", q[0]))[0] if kind == 4 else {5: True, 6: False, 7: None}[kind]

    def string(self, at):
        return self.env.machine.read_cstr(at, 4096).decode()


def make(r, depth=0):
    k = r.randrange(9 if depth < 4 else 7)
    if k == 0:
        return r.choice((True, False, None))
    if k in (1, 2):
        return r.choice((0, -1, 2 ** 63 - 1, -2 ** 63, r.randrange(-10 ** 6, 10 ** 6)))
    if k == 3:
        return r.choice((0.5, -1.25e-7, 1e300, 3.0, r.random() * 1000))
    if k < 7:
        return "".join(r.choice('abc "\\/\b\n\t\x01é€😀\x7f') for _ in range(r.randrange(12)))
    if k == 7:
        return [make(r, depth + 1) for _ in range(r.randrange(6))]
    return {f"k{r.randrange(100)}é"[:r.randrange(2, 5)]: make(r, depth + 1) for _ in range(r.randrange(12))}


def same(a, b):
    """Equal, telling numbers with and without a point apart."""
    if type(a) is not type(b):
        return False
    if isinstance(a, dict):
        return a.keys() == b.keys() and all(same(a[k], b[k]) for k in a)
    return len(a) == len(b) and all(map(same, a, b)) if isinstance(a, list) else a == b


def test_json_read_and_written(env):
    r = random.Random(1)
    values = [{}, [], {"messageID": 7, "action": "store", "variants": [{"include_rate": 3}] * 20}, {str(i): i for i in range(200)}]
    values += [{"v": make(r), "w": [make(r) for _ in range(5)]} for _ in range(25)]
    for value in values:
        texts = [json.dumps(value), json.dumps(value, ensure_ascii=False, indent=2) + "  // more"]  # what follows is ignored
        for text in texts:
            for enhanced in (False, True):
                s = Json(env, enhanced)
                (good, doc), out = s.parse(text), []
                for flags in (0, 0x20, 0x100, 0x142):
                    at = s.data(bytes(0x6000))
                    out.append((flags, at, s.call("JSON_Print", doc, at, 0x6000, flags)))
                small = s.data(b"\xAA" * 0x6000)
                s.call("JSON_Print", doc, small, 0, 0)
                s.run()
                assert s.results[good] & 0xFF == 1, (enhanced, text[:80])
                got = s.tree(struct.unpack("<Q", s.read(doc + 8, 8))[0])
                assert same(got, value), (enhanced, text[:200], str(got)[:200])
                assert s.read(doc + 0x10C, 1) == b"\1" and struct.unpack("<i", s.read(doc + 0x18, 4))[0] == len(json.dumps(value) if text is texts[0] else text[:-9].encode())
                for flags, at, call in out:
                    written = s.string(at) if s.results[call] < 4000 else s.read(at, s.results[call]).decode()
                    back = json.loads(written, object_pairs_hook=list if flags & 0x100 else None)
                    if flags & 0x100:
                        assert len(back) == len(value), written[:100]
                    else:
                        assert same(back, value) and s.results[call] == len(written.encode()), (enhanced, flags, written[:200])
                assert s.read(small, 4) == b"\xAA" * 4


def test_json_put_together(env):
    def build(s):
        o = s.call("json_object")
        root = s.result(o)
        done = [s.call(SET_TEXT, root, s.text("name"), s.text("first")), s.call(SET_TEXT, root, s.text("name"), s.text("sécond, longer")),
                s.call(SET_NUMBER, root, s.text("n"), 5), s.call(SET_NUMBER, root, s.text("n"), -7), s.call(SET_BOOL, root, s.text("yes"), 1),
                s.call(SET_BOOL, root, s.text("no"), 0), s.call(SET_NULL, root, s.text("none"))]
        refused = [s.call(SET_TEXT, root, s.text("bad"), s.text(b"\xFF\xFE")), s.call(SET_NUMBER, root, s.text("name"), 1),
                   s.call(SET_TEXT, root, s.text("n"), s.text("a number isn't a text"))]
        a = s.call("json_array")
        done.append(s.call(SET_VALUE, root, s.text("list"), s.result(a)))
        appended = []
        for i in range(30):
            t = s.call("json_string_nocheck", s.text(f"text {i}"))
            appended.append(s.call("json_array_append_new", s.result(a), s.result(t)))
        s.call(APPEND_NULL, s.result(a))
        appended.append(s.call("json_array_append_new", s.result(a), JSON_TRUE))
        size = s.call(ARRAY_SIZE, s.result(a))
        got = s.call("json_object_get", root, s.text("name"))
        missing = [s.call("json_object_get", root, s.text("nam")), s.call("json_object_get", s.result(a), s.text("name")), s.call("json_object_get", 0, s.text("name"))]
        for i in range(60):  # a table that grows
            done.append(s.call(SET_NUMBER, root, s.text(f"key{i}"), i))
        checks = [s.call("utf8_check_string", s.text(t)) for t in ("", "abc", "é€😀", b"\xC0\x80", b"\xED\xA0\x80", b"abc\xE2\x82", b"\xF4\x90\x80\x80")]
        doc = s.data(bytes(0x118))
        s.keep(root, doc + 8)
        out = s.data(bytes(0x4000))
        printed = s.call("JSON_Print", doc, out, 0x4000, 0)
        if s.delete:
            s.call("json_delete", root)

        def check():
            if s.delete:
                assert not s.heap.live
                return None
            res = s.results
            assert all(res[c] & 0xFF == 1 for c in done), [res[c] for c in done]
            assert not any(res[c] & 0xFF for c in refused) and not any(res[c] for c in appended + missing), [res[c] for c in refused + appended + missing]
            assert res[size] == 32 and res[got] != 0
            assert [bool(res[c]) for c in checks] == [True] * 3 + [False] * 4, [res[c] for c in checks]
            want = {"name": "sécond, longer", "n": -7, "yes": True, "no": False, "none": None,
                    "list": [f"text {i}" for i in range(30)] + [None, True], **{f"key{i}": i for i in range(60)}}
            tree = s.tree(struct.unpack("<Q", s.read(doc + 8, 8))[0])
            assert same(tree, want) and same(json.loads(s.read(out, res[printed]).decode()), want), (s.enhanced, tree)
            if s.enhanced:
                assert list(tree) == list(want)
        return check
    for delete in (False, True):
        for enhanced in (False, True):
            s = Json(env, enhanced)
            s.delete = delete
            s.keep = lambda value, at, s=s: s.call(s.mover, at, value)
            s.mover = store(s)
            check = build(s)
            s.run()
            check()


def store(s):
    """Code that puts its second argument at its first."""
    return s.data(b"\x48\x89\x11\xC3")


def test_json_numbers_by_format(env):
    """MOTD_Parse and the others: {s:i s:b ...}, the numbers put where the arguments say."""
    def build(s):
        ok, doc = s.parse('{"version": 3, "enabled": true, "big": 70000, "text": "x", "off": false}')
        load = s.data(b"\x48\x8B\x01\xC3")  # returns what its argument points to
        root = s.result(s.call(load, doc + 8))
        outs = [s.data(b"\xCC" * 4) for _ in range(4)]
        good = s.call("JSON_Unpack", root, s.text("{s:i s:b s:i s:b}"), s.text("version"), outs[0], s.text("enabled"), outs[1], s.text("big"), outs[2],
                      s.text("off"), outs[3])
        junk = s.data(bytes(8))
        bad = [s.call("JSON_Unpack", root, s.text(f), s.text(k), junk) for f, k in (("{s:i}", "text"), ("{s:i}", "none"), ("{s:b}", "version"), ("[i]", "text"))]
        s.call("json_delete", root)

        def check():
            assert s.results[ok] & 0xFF == 1 and s.results[good] == 0 and all(s.results[c] == -1 for c in bad), [s.results[c] for c in bad]
            assert [struct.unpack("<i", s.read(o, 4))[0] for o in outs] == [3, 1, 70000, 0]
        return check
    both(env, Json, build)


BROKEN = ['', ' ', '"text"', '7', '{', '[', '[1', '[1,', '[1,]', '{"a"', '{"a":', '{"a":1', '{"a":1,', '{"a":1,}', "{'a':1}", '{a:1}', '["\\x"]', '["\\u12"]',
          '["\\ud800"]', '["\\u0000"]', '[01]', '[1.]', '[1e]', '[-]', '[tru]', '[nul]', '["a', '["\n"]', '[1e999]', '[9223372036854775808]', b'["\xff"]', b'["\xed\xa0\x80"]', '\0', '[1 2]',
          '{"a" 1}', '{1:2}', ']', '}']


def test_json_broken_texts(env):
    r = random.Random(3)
    whole = json.dumps({"a": [1, 2.5, "text", {"b": None}], "c": "é"}).encode()
    cut = [whole[:k] for k in range(len(whole))]
    for text in BROKEN + cut:
        def build(s):
            good, doc = s.parse(text)

            def check():
                assert s.results[good] & 0xFF == 0 and s.read(doc + 0x10C, 1) == b"\0", (s.enhanced, text)
                return struct.unpack("<i", s.read(doc + 0x10, 4))[0] if s.enhanced else None
            return check
        both(env, Json, build)
    for _ in range(150):  # whatever the damage, both agree on whether it is JSON, but for one thing
        b = bytearray(whole)
        for _ in range(r.randrange(1, 4)):
            b[r.randrange(len(b))] = r.choice(b'{}[]",:0 e\\\xff\x01u')
        results = []
        for enhanced in (False, True):
            s = Json(env, enhanced)
            good, doc = s.parse(bytes(b))
            s.run()
            results.append(s.tree(struct.unpack("<Q", s.read(doc + 8, 8))[0]) if s.results[good] & 0xFF else None)
        if results[0] is not None and results[1] is None:  # 2.4 took any character for a hexadecimal digit
            assert re.search(rb"\\u(?![0-9a-fA-F]{4})", b), bytes(b)
        else:
            assert same(*results), (bytes(b), results)


def test_json_nested(env):
    """The original goes a call deeper for each: a few thousand end the thread's stack."""
    for depth, taken in ((2000, True), (2048, True), (2049, False), (100000, False)):
        s = Json(env, True)
        good, doc = s.parse("[" * depth + "]" * depth if taken else "[" * depth)
        s.run()
        assert s.results[good] & 0xFF == taken, depth
        assert taken or not s.heap.live
    s = Json(env, False)
    s.parse("[" * 20000)
    try:
        s.run()
    except AssertionError as e:
        assert "fault" in str(e), e
    else:
        raise AssertionError("the original has a limit after all")
