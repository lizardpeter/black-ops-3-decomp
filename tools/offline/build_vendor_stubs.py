#!/usr/bin/env python3
"""Build offline-only XCurl replacement for isolated BO3 diagnostics."""
import argparse
import subprocess
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
# What the local Demonware HTTP service (enhanced/offline/winhttp_stub.cpp) may import: no sockets, no HTTP provider.
WINHTTP_KERNEL32 = {"SetLastError", "QueueUserWorkItem", "OutputDebugStringA", "GetModuleHandleW",
                    "GetProcAddress", "GetSystemTimeAsFileTime",
                    # the lobby's storage: publisher\ and players\demonware\ in the game's folder only
                    "CreateFileA", "ReadFile", "WriteFile", "GetFileSize", "CloseHandle", "GetModuleFileNameA",
                    "CreateDirectoryA", "MoveFileExA", "DeleteFileA", "GetLastError"}
# ... and CNG for the lobby's SHA-1, HMAC-SHA1, AES-128-CBC and random numbers.
# The WinHTTP DLL's sources: the HTTP shim and the local Demonware service it hosts (lobby, datagrams, fast file).
# tools/offline/build_dll.py leaves these out of the legacy recon.dll.
WINHTTP_SOURCES = ("enhanced/offline/winhttp_stub.cpp", "enhanced/offline/demonware_lobby.cpp",
                   "enhanced/offline/demonware_datagram.cpp", "enhanced/offline/demonware_fastfile.cpp")
WINHTTP_BCRYPT = {"BCryptGenRandom", "BCryptOpenAlgorithmProvider", "BCryptCloseAlgorithmProvider", "BCryptCreateHash",
                  "BCryptHashData", "BCryptFinishHash", "BCryptDestroyHash", "BCryptGenerateSymmetricKey",
                  "BCryptSetProperty", "BCryptEncrypt", "BCryptDecrypt", "BCryptDestroyKey"}
def build(out):
    out.mkdir(parents=True, exist_ok=True)
    obj, dll = out / "xcurl.obj", out / "xcurl.dll"
    for cmd in [
        ["clang++", "--target=x86_64-pc-windows-msvc", "-std=c++17", "-O2",
         "-fno-exceptions", "-fno-rtti", "-ffreestanding", "-fno-builtin",
         "-fno-stack-protector", "-mno-stack-arg-probe", "-Wall", "-Werror",
         "-c", str(ROOT / "enhanced/offline/xcurl_stub.cpp"), "-o", str(obj)],
        ["lld-link", "/dll", "/entry:_DllMainCRTStartup", "/nodefaultlib",
         "/subsystem:windows", f"/out:{dll}", str(obj)]
    ]:
        p = subprocess.run(cmd, capture_output=True, text=True)
        if p.returncode: raise RuntimeError(f"{cmd}\n{p.stdout}{p.stderr}")
    # WinHTTP is a separate Windows system provider; offline imports are
    # redirected only when the isolated game actually loads this app-local DLL.
    # The local Demonware service: HTTP and auth (winhttp_stub.cpp), the in-process lobby (demonware_lobby.cpp) and
    # the in-process datagram network with its discovery servers (demonware_datagram.cpp) and the fast file of the
    # day (demonware_fastfile.cpp).
    sources = [ROOT / path for path in WINHTTP_SOURCES]
    objs = [out / f"{s.stem}.obj" for s in sources]
    winhttp = out / "winhttp.dll"
    libdef = out / "kernel32.def"
    libdef.write_text("LIBRARY kernel32.dll\nEXPORTS\n" + "".join(
        f"    {name}\n" for name in sorted(WINHTTP_KERNEL32)))
    lib = out / "kernel32.lib"
    bcryptdef, bcryptlib = out / "bcrypt.def", out / "bcrypt.lib"
    bcryptdef.write_text("LIBRARY bcrypt.dll\nEXPORTS\n" + "".join(f"    {name}\n" for name in sorted(WINHTTP_BCRYPT)))
    commands = [
        ["clang++", "--target=x86_64-pc-windows-msvc", "-std=c++17", "-O2",
         "-fno-exceptions", "-fno-rtti", "-ffreestanding", "-fno-builtin",
         "-fno-stack-protector", "-mno-stack-arg-probe", "-Wall", "-Werror",
         "-c", str(src), "-o", str(obj)] for src, obj in zip(sources, objs)] + [
        ["llvm-lib", "/machine:x64", f"/def:{libdef}", f"/out:{lib}"],
        ["llvm-lib", "/machine:x64", f"/def:{bcryptdef}", f"/out:{bcryptlib}"],
        ["lld-link", "/dll", "/entry:_DllMainCRTStartup", "/nodefaultlib",
         "/subsystem:windows", f"/out:{winhttp}", *map(str, objs), str(lib), str(bcryptlib)],
    ]
    for cmd in commands:
        p = subprocess.run(cmd, capture_output=True, text=True)
        if p.returncode: raise RuntimeError(f"{cmd}\n{p.stdout}{p.stderr}")
    # The original Store EXE statically imports 16 GameChat2 functions and
    # fail-fasts when any of them fails. Build the offline chat manager: users
    # but no voice, packets or Xbox services (enhanced/offline/gamechat2_stub.cpp).
    chatobj, chatdll = out / "gamechat2.obj", out / "gamechat2.dll"
    chatcmds = [
        ["clang++", "--target=x86_64-pc-windows-msvc", "-std=c++17", "-O2",
         "-fno-exceptions", "-fno-rtti", "-ffreestanding", "-fno-builtin",
         "-fno-stack-protector", "-mno-stack-arg-probe", "-Wall", "-Werror",
         "-c", str(ROOT / "enhanced/offline/gamechat2_stub.cpp"),
         "-o", str(chatobj)],
        ["lld-link", "/dll", "/entry:_DllMainCRTStartup", "/nodefaultlib",
         "/subsystem:windows", f"/out:{chatdll}", str(chatobj)]
    ]
    for cmd in chatcmds:
        p = subprocess.run(cmd, capture_output=True, text=True)
        if p.returncode:
            raise RuntimeError(f"{cmd}\\n{p.stdout}{p.stderr}")
    # Exactly seven pinned ScePad exports; no pad devices or Sony services.
    padobj, paddll = out / "libscepad.obj", out / "libScePad.dll"
    padcmds = [
        ["clang++", "--target=x86_64-pc-windows-msvc", "-std=c++17", "-O2",
         "-fno-exceptions", "-fno-rtti", "-ffreestanding", "-fno-builtin",
         "-fno-stack-protector", "-mno-stack-arg-probe", "-Wall", "-Werror",
         "-c", str(ROOT / "enhanced/offline/libscepad_stub.cpp"), "-o", str(padobj)],
        ["lld-link", "/dll", "/entry:_DllMainCRTStartup", "/nodefaultlib",
         "/subsystem:windows", f"/out:{paddll}", str(padobj)]
    ]
    for cmd in padcmds:
        p = subprocess.run(cmd, capture_output=True, text=True)
        if p.returncode:
            raise RuntimeError(f"{cmd}\\n{p.stdout}{p.stderr}")
    print(f"Built offline XCurl, WinHTTP, GameChat2 and libScePad shims in {out}; native game not tested")
    return dll
if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path, default=ROOT / "build/BlackOps3_MSStore/offline-shims")
    build(ap.parse_args().out)
