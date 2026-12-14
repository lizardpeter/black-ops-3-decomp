#!/usr/bin/env python3
"""Bounded Wine run of a BO3 executable on a virtual display, with all network sockets blocked.

    python3 tools/offline/wine_run.py --exe <exe> --game <game dir> --prefix <wine prefix> --output <new dir>
                                      [--seconds 120] [--shot-every 10] [--display :99] [-- game arguments]
    python3 tools/offline/wine_run.py --self-test

The exe must be one this repo knows: an original listed in target.toml (verified by sha256) or a package built by
tools/offline/package.py (verified against its manifest.json). It runs with the game directory as working
directory. Every process in the tree may create only AF_UNIX sockets (Wine's own IPC, the X display) and netlink
sockets (the local kernel's interface list); IPv4, IPv6, packet sockets and io_uring are refused by an inherited seccomp policy, so the game cannot reach any server,
official or custom. The approach is ghosts-decomp's tools/offline/wine_smoke.py.

Writes to --output: wine.log (Wine's stderr with +loaddll,+seh and timestamps), stdout.log, shot-NNNs.png
desktop captures, and result.json (exit code, timeout, elapsed, hashes, socket policy).

This is a diagnostic on Linux/Wine with a software GPU: it shows how far startup gets, not how the game runs on
Windows hardware.
"""
import argparse
import ctypes
import ctypes.util
import hashlib
import json
import os
import platform
import signal
import subprocess
import sys
import time
import tomllib
from pathlib import Path

from startup_trace import reduce_log, redact_args

ROOT = Path(__file__).resolve().parents[2]


def deny_ip_sockets():
    """Refuse IP and packet sockets and io_uring for this process and its children, in both the x86-64 and the i386
    ABI (newer Wine starts every process through its i386 preloader, which then talks to wineserver over AF_UNIX).

    A classic BPF seccomp filter, written out here so each ABI's rule is exact:
    - socket(family, ...): EPERM unless family is AF_UNIX (1) or AF_NETLINK (16). Netlink talks to the local kernel
      only, and Wine's network-interface list (nsiproxy, behind gethostbyname) needs it; without it the game's local
      host lookup at startup never returns.
    - i386 socketcall(SYS_SOCKET, ...): its family is in memory a filter can't read, and Wine's i386 preloader makes
      its AF_UNIX socket to wineserver this way. So the process first enters a network namespace of its own (no
      interface but a loopback that is down: no address is reachable from it, whatever socket it opens), and only
      then is socketcall allowed; where no namespace can be made it stays EPERM (32-bit Wine then can't start).
    - io_uring_setup: EPERM (it could open sockets without the socket syscall).
    - x32 syscalls on x86-64 (bit 30 set): EPERM.
    Everything else is allowed."""
    if sys.platform != "linux" or platform.machine() != "x86_64":
        raise RuntimeError("requires x86-64 Linux")
    isolated = False
    for flags in (os.CLONE_NEWNET, os.CLONE_NEWUSER | os.CLONE_NEWNET):
        try:
            os.unshare(flags)
            isolated = True
            break
        except OSError:
            pass
    LD, JEQ, JSET, RET, K, ABS, W = 0x00, 0x10, 0x40, 0x06, 0x00, 0x20, 0x00
    ALLOW, EPERM = 0x7FFF0000, 0x00050001
    AUDIT_X86_64, AUDIT_I386 = 0xC000003E, 0x40000003
    NR, ARCH, ARG0 = 0, 4, 16  # offsets in struct seccomp_data (args[0] low 32 bits, little endian)

    def stmt(code, k):
        return (code, 0, 0, k)

    def jump(code, k, jt, jf):
        return (code, jt, jf, k)

    def socket_rule(nr):
        # at the syscall number in A: if nr is this socket syscall, allow only AF_UNIX and AF_NETLINK
        return [jump(JEQ | K | 0x05, nr, 0, 5),
                stmt(LD | W | ABS, ARG0),
                jump(JEQ | K | 0x05, 1, 1, 0),
                jump(JEQ | K | 0x05, 16, 0, 1),
                stmt(RET | K, ALLOW),
                stmt(RET | K, EPERM)]

    x86_64 = [stmt(LD | W | ABS, NR),
              jump(JSET | K | 0x05, 0x40000000, 0, 1), stmt(RET | K, EPERM),  # x32
              jump(JEQ | K | 0x05, 425, 0, 1), stmt(RET | K, EPERM),  # io_uring_setup
              *socket_rule(41),
              stmt(LD | W | ABS, NR),
              stmt(RET | K, ALLOW)]
    i386 = [stmt(LD | W | ABS, NR),
            jump(JEQ | K | 0x05, 425, 0, 1), stmt(RET | K, EPERM),  # io_uring_setup
            jump(JEQ | K | 0x05, 102, 0, 3),  # socketcall
            stmt(LD | W | ABS, ARG0),
            jump(JEQ | K | 0x05, 1, 0, 1), stmt(RET | K, ALLOW if isolated else EPERM),  # SYS_SOCKET
            stmt(LD | W | ABS, NR),
            *socket_rule(359),
            stmt(LD | W | ABS, NR),
            stmt(RET | K, ALLOW)]
    # a socket_rule's "not this syscall" branch jumps over its 5 following instructions, to a reload of the number
    program = [stmt(LD | W | ABS, ARCH),
               jump(JEQ | K | 0x05, AUDIT_X86_64, 0, len(x86_64)),
               *x86_64,
               jump(JEQ | K | 0x05, AUDIT_I386, 0, len(i386)),
               *i386,
               stmt(RET | K, EPERM)]  # any other ABI

    class Filter(ctypes.Structure):
        _fields_ = [("code", ctypes.c_uint16), ("jt", ctypes.c_uint8), ("jf", ctypes.c_uint8), ("k", ctypes.c_uint32)]

    class Program(ctypes.Structure):
        _fields_ = [("len", ctypes.c_uint16), ("filter", ctypes.POINTER(Filter))]

    filters = (Filter * len(program))(*[Filter(c, jt, jf, k) for c, jt, jf, k in program])
    prog = Program(len(program), filters)
    libc = ctypes.CDLL(None, use_errno=True)
    libc.prctl.argtypes = [ctypes.c_int, ctypes.c_ulong, ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong]
    if libc.prctl(38, 1, None, 0, 0):  # PR_SET_NO_NEW_PRIVS
        raise RuntimeError("PR_SET_NO_NEW_PRIVS failed")
    if libc.prctl(22, 2, ctypes.byref(prog), 0, 0):  # PR_SET_SECCOMP, SECCOMP_MODE_FILTER
        raise RuntimeError("seccomp filter rejected: errno %d" % ctypes.get_errno())


def self_test():
    prog = """import socket, subprocess, sys
for fam in (socket.AF_INET, socket.AF_INET6, socket.AF_PACKET):
    try: socket.socket(fam)
    except PermissionError: pass
    else: raise AssertionError(fam)
socket.socket(socket.AF_UNIX).close()
r = subprocess.run([sys.executable, '-c', 'import socket; socket.socket(socket.AF_INET)'], capture_output=True)
assert r.returncode == 1, 'child not covered'
socket.socket(socket.AF_NETLINK, socket.SOCK_RAW).close()
import os
assert os.readlink('/proc/self/ns/net') != os.environ['T7_PARENT_NETNS'], 'no network namespace of its own'
print('PASS: own network namespace; IP and packet sockets denied, AF_UNIX and netlink allowed, children inherit')
"""
    env = dict(os.environ, T7_PARENT_NETNS=os.readlink("/proc/self/ns/net"))
    subprocess.run([sys.executable, "-c", prog], preexec_fn=deny_ip_sockets, env=env, check=True)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while chunk := f.read(1 << 20):
            h.update(chunk)
    return h.hexdigest()


def identify(exe: Path):
    """(kind, id, sha256) for a known original or package; raises otherwise."""
    digest = sha256(exe)
    cfg = tomllib.loads((ROOT / "target.toml").read_text())
    for b in cfg.get("build", []):
        if b["exe"]["sha256"] == digest:
            return "original", b["id"], digest
    manifest = exe.parent / "manifest.json"
    if manifest.exists():
        m = json.loads(manifest.read_text())
        if m.get("exe_sha256") == digest:
            dll = exe.parent / "recon.dll"
            if m.get("dll_sha256") and sha256(dll) != m["dll_sha256"]:
                raise ValueError("package recon.dll does not match its manifest")
            return "package:" + m.get("mode", "?"), m.get("build", "?"), digest
    raise ValueError(f"{exe} is neither an original in target.toml nor a verified package")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--exe", type=Path)
    ap.add_argument("--game", type=Path)
    ap.add_argument("--prefix", type=Path)
    ap.add_argument("--output", type=Path)
    ap.add_argument("--wine", default="/usr/lib/wine/wine64")
    ap.add_argument("--seconds", type=int, default=120)
    ap.add_argument("--shot-every", type=int, default=10)
    ap.add_argument("--trace-files", action="store_true", help="Wine +file diagnostic; raw log contains local paths")
    ap.add_argument("--display", default=":99")
    ap.add_argument("--debug", default="+timestamp,+pid,+loaddll,+module,+seh,+debugstr")
    ap.add_argument("--dlloverrides", default="mscoree,mshtml=;xgameruntime=n")
    ap.add_argument("arguments", nargs=argparse.REMAINDER)
    a = ap.parse_args()
    if a.self_test:
        self_test()
        return
    if not all((a.exe, a.game, a.prefix, a.output)):
        ap.error("--exe, --game, --prefix and --output are required")
    if not 1 <= a.seconds <= 3600:
        ap.error("--seconds must be 1..3600")
    exe, game = a.exe.resolve(), a.game.resolve()
    kind, build, digest = identify(exe)
    a.output.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if "proxy" not in k.lower()}  # no proxy handed to Wine
    if a.trace_files and "+file" not in a.debug:
        a.debug += ",+file"
    env.update(WINEPREFIX=str(a.prefix.resolve()), WINEARCH="win64", DISPLAY=a.display,
               WINEDEBUG=a.debug, WINEDLLOVERRIDES=a.dlloverrides)
    args = a.arguments[1:] if a.arguments[:1] == ["--"] else a.arguments
    start, timed_out, shots = time.monotonic(), False, []
    with open(a.output / "stdout.log", "wb") as out, open(a.output / "wine.log", "wb") as err:
        p = subprocess.Popen([a.wine, str(exe), *args], cwd=game, env=env, stdout=out, stderr=err,
                             close_fds=True, start_new_session=True, preexec_fn=deny_ip_sockets)
        next_shot = a.shot_every
        while True:
            try:
                code = p.wait(timeout=1)
                break
            except subprocess.TimeoutExpired:
                pass
            t = time.monotonic() - start
            if a.shot_every and t >= next_shot:
                png = a.output / f"shot-{int(t):04d}s.png"
                subprocess.run(["import", "-display", a.display, "-window", "root", str(png)],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=30)
                if png.exists():
                    shots.append(png.name)
                next_shot += a.shot_every
            if t >= a.seconds:
                timed_out = True
                os.killpg(p.pid, signal.SIGKILL)
                code = p.wait()
                break
        subprocess.run([a.wine.replace("wine64", "wineserver") if "wine64" in a.wine else "wineserver", "-k"],
                       env=env, stdout=out, stderr=err, timeout=20, preexec_fn=deny_ip_sockets)
    report = {"exe": exe.name, "kind": kind, "build": build, "exe_sha256": digest, "exit_code": code,
              "timed_out": timed_out, "elapsed_seconds": round(time.monotonic() - start, 1),
              "arguments": redact_args(args), "screenshots": shots,
              "socket_policy": "own network namespace (no reachable address); AF_UNIX and netlink only, IPv4/IPv6/packet sockets and io_uring_setup refused (i386 socketcall allowed inside the namespace only)",
              "renderer": "Wine on a virtual X display with a software GPU (Mesa llvmpipe/lavapipe)"}
    # The log may be truncated on abrupt termination; never infer missing milestones.
    trace = reduce_log((a.output / "wine.log").read_text(errors="replace"))
    report["startup"] = trace
    (a.output / "startup.json").write_text(json.dumps(trace, indent=2) + "\n")
    (a.output / "result.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report))


if __name__ == "__main__":
    main()
