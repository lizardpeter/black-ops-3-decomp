"""The exe's own code with enhanced functions inside (`redirects`), and a heap for code that allocates."""
import unicorn.x86_const as X

HEAP_DLL = "api-ms-win-crt-heap-l1-1-0.dll"
MEMCMP, STRCMP = "vcruntime140.dll!memcmp", "api-ms-win-crt-string-l1-1-0.dll!strcmp"


def export(env, name):
    """The DLL's symbol for a name: itself, or a C++ function's of that name."""
    if name in env.dll.exports:
        return name
    found = [n for n in env.dll.exports if n.startswith(f"?{name}@@")]
    assert len(found) == 1, (name, found)
    return found[0]


def redirects(env, names):
    """`at` hooks for Machine.call: the exe's copy of each function goes on in the enhanced DLL's, as with the loader's
    jump. (Writing the jumps into the exe and back leaves translated code behind in the emulator.)"""
    def to(name):
        new = env.dll.exports[export(env, name)]
        return lambda mu: mu.reg_write(X.UC_X86_REG_RIP, new)
    return {env.original(name): to(name) for name in names}


def memcmp(mu):
    """The CRT's, which the harness answers 0 for."""
    n = mu.reg_read(X.UC_X86_REG_R8)
    a, b = (bytes(mu.mem_read(mu.reg_read(r), n)) if n else b"" for r in (X.UC_X86_REG_RCX, X.UC_X86_REG_RDX))
    return (a > b) - (a < b)


def strcmp(mu):
    a, b = (bytes(mu.mem_read(mu.reg_read(r), 256)).split(b"\0")[0] for r in (X.UC_X86_REG_RCX, X.UC_X86_REG_RDX))
    return (a > b) - (a < b)


class Heap:
    """malloc, calloc, realloc and free over an area the test gives; memory is dirty, and every block must be freed once."""
    def __init__(self, base, size, refuse=0):
        self.base, self.size, self.refuse = base, size, refuse
        self.start()

    def start(self, *_):
        self.at, self.live, self.count, self.spare = self.base, {}, 0, {}

    def fakes(self):
        return {f"{HEAP_DLL}!{f}": getattr(self, f) for f in ("malloc", "calloc", "realloc", "free")}

    def malloc(self, mu):
        return self.take(mu, mu.reg_read(X.UC_X86_REG_RCX))

    def calloc(self, mu):
        return self.take(mu, mu.reg_read(X.UC_X86_REG_RCX) * mu.reg_read(X.UC_X86_REG_RDX), b"\0")

    def realloc(self, mu):
        old, n = mu.reg_read(X.UC_X86_REG_RCX), mu.reg_read(X.UC_X86_REG_RDX)
        p = self.take(mu, n)
        if p and old:
            mu.mem_write(p, bytes(mu.mem_read(old, min(n, self.live[old]))))
            self.spare.setdefault(self.live.pop(old), []).append(old)
        return p

    def take(self, mu, n, fill=b"\xA5"):
        self.count += 1
        if self.count == self.refuse:
            return 0
        if self.spare.get(n):  # as the CRT does, memory given back is used again
            p = self.spare[n].pop()
        else:
            p, self.at = self.at, self.at + (n + 31 & ~15)
        assert self.at <= self.base + self.size, f"the test's heap is full: {n} bytes asked"
        mu.mem_write(p, fill * n)
        self.live[p] = n
        return p

    def free(self, mu):
        return self.release(mu.reg_read(X.UC_X86_REG_RCX))

    def release(self, p):
        if p:
            self.spare.setdefault(self.live.pop(p), []).append(p)
        return 0
