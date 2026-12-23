"""The original's Havok Script VM in the emulator, for tests of code that works on one.

    vm = HksVM(env); vm.run([...steps...])

Steps are run one after another in one emulated call, so the VM lives through them; each is a generator function
step(vm) that yields (address, args) for a call and gets RAX back. `script` and `call` below are the usual ones.
The VM is the original's: its hks_newstate, libraries, compiler and interpreter. Python stands in for the C runtime
imports it uses (setjmp and longjmp among them, so protected calls work) and for the allocator it is given.
"""
import struct

from unicorn import x86_const as X
from unicorn.x86_const import (UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RAX, UC_X86_REG_RCX, UC_X86_REG_RDX,
                               UC_X86_REG_RIP, UC_X86_REG_RSP)

from harness import SCRATCH, program_write

NEWSTATE, OPENLIBS, LOADBUFFER, PCALL, GETFIELD, TOLSTRING = (
    0x141E54400, 0x141E52DB0, 0x141E52BB0, 0x141E54EF0, 0x141E196B0, 0x14013D590)
STATIC_STRINGS = 0x14005CA00  # a static initializer of the exe: the names every VM starts with (types, metamethods)
ALLOCATOR, PANIC, OUT_OF_MEMORY = 0x141E1C0E0, 0x141E53F60, 0x142016720
VERSION_BLOCK = 0x143163DC0  # copied into the settings by UI_Init
GLOBALS = -10002
SHARING_OFF, SHARING_SECURE = 0, 2  # the settings' bytecode mode (+0x88)

ARENA, ARENA_SIZE = 0x20000000, 0x04000000
CODE, TABLE, NEXT = SCRATCH + 0xF0000, SCRATCH + 0xF1000, SCRATCH + 0xF2000
SAVED = [getattr(X, f"UC_X86_REG_{r}") for r in ("RBX", "RBP", "RSI", "RDI", "R12", "R13", "R14", "R15",
                                               *(f"XMM{i}" for i in range(6, 16)))]


def cstr(mu, va):
    out = b""
    while b"\0" not in out:
        out += bytes(mu.mem_read(va + len(out), 1))
    return out[:-1]


class HksVM:
    def __init__(self, env, sharing=SHARING_OFF):
        self.env, self.m, self.mu = env, env.machine, env.machine.mu
        self.sharing, self.L = sharing, 0
        if not any(a == ARENA for a, _, _ in self.mu.mem_regions()):
            self.mu.mem_map(ARENA, ARENA_SIZE)
        self.next = ARENA
        self.jumps = {}

    # ---- memory

    def alloc(self, data):
        va, self.next = self.next, (self.next + len(data) + 31) & ~15
        assert self.next < ARENA + ARENA_SIZE
        self.mu.mem_write(va, bytes(data))
        return va

    def u64(self, va):
        return struct.unpack("<Q", bytes(self.mu.mem_read(va, 8)))[0]

    def _allocate(self, mu):
        """(user data, block, old size, new size)"""
        old, was, size = (mu.reg_read(r) for r in (UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9))
        if not size:
            return 0
        new = self.alloc(b"\0" * size)
        if old:
            mu.mem_write(new, bytes(mu.mem_read(old, min(was, size))))
        return new

    # ---- imports

    def _setjmp(self, mu):
        rsp = mu.reg_read(UC_X86_REG_RSP)
        self.jumps[mu.reg_read(UC_X86_REG_RCX)] = (rsp + 8, self.u64(rsp), [mu.reg_read(r) for r in SAVED])

    def _longjmp(self, mu):
        rsp, rip, regs = self.jumps[mu.reg_read(UC_X86_REG_RCX)]
        for r, v in zip(SAVED, regs):
            mu.reg_write(r, v)
        mu.reg_write(UC_X86_REG_RAX, mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF or 1)
        mu.reg_write(UC_X86_REG_RSP, rsp)
        mu.reg_write(UC_X86_REG_RIP, rip)

    def _strtod(self, mu):
        at, end = mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX)
        text = cstr(mu, at).decode("latin-1")
        n = len(text)
        value = 0.0
        while n:
            try:
                value = float(text[:n])
                break
            except ValueError:
                n -= 1
        if end:
            program_write(mu, end, struct.pack("<Q", at + n))
        mu.reg_write(X.UC_X86_REG_XMM0, struct.unpack("<Q", struct.pack("<d", value))[0])

    def _vsprintf(self, mu):
        """__stdio_common_vsnprintf_s(options, buffer, size, most characters, format, locale, arguments): what the VM
        formats numbers and messages with"""
        rsp = mu.reg_read(UC_X86_REG_RSP)
        fmt, at = cstr(mu, self.u64(rsp + 0x28)).decode("latin-1"), self.u64(rsp + 0x38)
        out, i = "", 0
        while i < len(fmt):
            if fmt[i] != "%":
                out, i = out + fmt[i], i + 1
                continue
            j = i + 1
            while not fmt[j].isalpha():
                j += 1
            raw = bytes(mu.mem_read(at, 8))
            at += 8
            value = {"s": lambda: cstr(mu, struct.unpack("<Q", raw)[0]).decode("latin-1"),
                     "p": lambda: struct.unpack("<Q", raw)[0],
                     "d": lambda: struct.unpack("<i", raw[:4])[0]}.get(fmt[j], lambda: struct.unpack("<d", raw)[0])()
            out, i = out + fmt[i:j + 1].replace("p", "x") % value, j + 1
        program_write(mu, mu.reg_read(UC_X86_REG_RDX), out.encode("latin-1") + b"\0")
        mu.reg_write(UC_X86_REG_RAX, len(out))

    def _imports(self):
        def ctype(test):
            return lambda mu: mu.reg_write(UC_X86_REG_RAX, int(test(mu.reg_read(UC_X86_REG_RCX) & 0xFF)))

        def strchr(mu):
            at, c = mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) & 0xFF
            hit = (cstr(mu, at) + b"\0").find(bytes([c]))
            mu.reg_write(UC_X86_REG_RAX, at + hit if hit >= 0 else 0)

        def compare(limit):
            def fn(mu):
                a, b = cstr(mu, mu.reg_read(UC_X86_REG_RCX)), cstr(mu, mu.reg_read(UC_X86_REG_RDX))
                if limit:
                    n = mu.reg_read(UC_X86_REG_R8)
                    a, b = a[:n], b[:n]
                mu.reg_write(UC_X86_REG_RAX, ((a > b) - (a < b)) & 0xFFFFFFFF)
            return fn
        def strncpy_s(mu):
            text = cstr(mu, mu.reg_read(UC_X86_REG_R8))
            assert len(text) < mu.reg_read(UC_X86_REG_RDX)
            program_write(mu, mu.reg_read(UC_X86_REG_RCX), text + b"\0")
        S = "api-ms-win-crt-string-l1-1-0.dll!"
        return {"vcruntime140.dll!__intrinsic_setjmp": self._setjmp, "vcruntime140.dll!longjmp": self._longjmp,
                "vcruntime140.dll!strchr": strchr, S + "strcmp": compare(False), S + "strcoll": compare(False),
                S + "strncpy_s": strncpy_s,
                S + "strncmp": compare(True), S + "isalnum": ctype(lambda c: c < 128 and chr(c).isalnum()),
                S + "isalpha": ctype(lambda c: c < 128 and chr(c).isalpha()), S + "isdigit": ctype(lambda c: 48 <= c <= 57),
                S + "isspace": ctype(lambda c: c in b" \t\n\v\f\r"), S + "iscntrl": ctype(lambda c: c < 32 or c == 127),
                "api-ms-win-crt-convert-l1-1-0.dll!strtod": self._strtod,
                "api-ms-win-crt-stdio-l1-1-0.dll!__stdio_common_vsnprintf_s": self._vsprintf}

    # ---- steps

    def create(self, _):
        """The settings of UI_Init (1427E7BC0), with smaller tables and the bytecode mode asked for."""
        s = bytearray(0xA0)
        struct.pack_into("<IIQQQQQQQ", s, 0, 0x78, 100, 0x8000, 0, ALLOCATOR, self.alloc(b"\0" * 64), PANIC,
                         OUT_OF_MEMORY, self.alloc(b"Test\0"))
        struct.pack_into("<IIII", s, 0x40, 0x100, 256, 0x800, 0x20000)
        s[0x50:0x60] = self.mu.mem_read(VERSION_BLOCK, 0x10)
        s[0x60:0x70] = self.mu.mem_read(VERSION_BLOCK + 0x10, 0x10)
        struct.pack_into("<I", s, 0x60, 1)
        struct.pack_into("<QiiQIIII", s, 0x70, 0, -1, 0, 0, self.sharing, 1, 0x20, 0x8000)
        yield STATIC_STRINGS, []
        self.L = yield NEWSTATE, [self.alloc(s)]
        yield OPENLIBS, [self.L]

    def script(self, text):
        """Compiles and runs a script. A failure is an error of the test with the VM's message."""
        def step(vm):
            at = vm.alloc(text.encode() + b"\0")
            status = yield LOADBUFFER, [vm.L, vm.u64(vm.L + 0x10) + 0x568, at, len(text), vm.alloc(b"test\0")]
            if not status & 0xFFFFFFFF:
                status = yield PCALL, [vm.L, 0, 0, 0]
            if status & 0xFFFFFFFF:
                raise AssertionError((yield from vm._string(-1)))
        return step

    def _string(self, index):
        at = yield TOLSTRING, [self.L, index]
        return cstr(self.mu, at).decode() if at else None

    def value(self, name, out):
        """Puts the global `name`, as a string, in the list `out`."""
        def step(vm):
            yield GETFIELD, [vm.L, GLOBALS, vm.alloc(name.encode() + b"\0")]
            out.append((yield from vm._string(-1)))
            top = vm.u64(vm.L + 0x48)
            vm.mu.mem_write(vm.L + 0x48, struct.pack("<Q", top - 0x10))
        return step

    def depth(self):
        return (self.u64(self.L + 0x48) - self.u64(self.L + 0x50)) // 16

    def run(self, steps, setup=None, fakes=None, limit=60_000_000):
        """Runs the steps. Emulated code can't call Python by itself, so a small loop asks for each next call."""
        failure = []

        def calls():
            for step in [self.create, *steps]:
                yield from step(self)
        script = calls()
        started = []

        def next_call(mu):
            result = self.u64(TABLE + 0x28)
            try:
                va, args = script.send(result) if started else next(script)
                started.append(1)
            except StopIteration:
                return 0
            except Exception as e:  # raised again below: an exception can't cross the emulator
                failure.append(e)
                return 0
            for i in range(5):
                v = args[i] if i < len(args) else 0
                mu.mem_write(TABLE + 8 * i, struct.pack("<Q", v & (1 << 64) - 1))
            return va

        code = (b"\x48\x83\xec\x38" + b"\x48\xbb" + struct.pack("<Q", TABLE)            # sub rsp,38h; mov rbx,TABLE
                + b"\x48\xb8" + struct.pack("<Q", NEXT) + b"\xff\xd0"                   # loop: mov rax,NEXT; call rax
                + b"\x48\x85\xc0" + b"\x74\x20"                                         # test rax,rax; jz end
                + b"\x4c\x8b\x53\x20" + b"\x4c\x89\x54\x24\x20"                         # mov r10,[rbx+20h]; mov [rsp+20h],r10
                + b"\x48\x8b\x0b" + b"\x48\x8b\x53\x08" + b"\x4c\x8b\x43\x10" + b"\x4c\x8b\x4b\x18"  # rcx, rdx, r8, r9
                + b"\xff\xd0" + b"\x48\x89\x43\x28" + b"\xeb\xcf"                       # call rax; mov [rbx+28h],rax; jmp loop
                + b"\x48\x83\xc4\x38\xc3")                                              # end: add rsp,38h; ret

        def prepare(w):
            w.m.mu.mem_write(CODE, code)
            if setup:
                setup(w)
        before = dict(self.m._import_fns)
        self.m._import_fns.update(self._imports())
        try:
            result = self.m.call(CODE, [], "void", prepare,
                                 {NEXT: next_call, ALLOCATOR: self._allocate,
                                  **{va: fn for s, fn in (fakes or {}).items() for va in self.env.at(s)}}, limit=limit)
        finally:
            self.m._import_fns = before
        if failure:
            raise failure[0]
        assert not isinstance(result[0], str), result[0]
        return result
