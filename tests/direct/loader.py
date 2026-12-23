#!/usr/bin/env python3
"""Structural audit of the game-folder loader (runtime/loader, XINPUT9_1_0.dll).

It must export exactly xinput9_1_0's four functions (forwarded to the system DLL) plus T7LoaderInstallRedirects,
import only kernel32, and carry the pinned Store exe's identity (timestamp and image size) it checks before loading
anything. What it does at run time is in docs/enhanced-build.md; this checks the file, not a game run.
"""
import argparse
import struct
from pathlib import Path

import pefile

EXPORTS = {"XInputGetCapabilities", "XInputGetDSoundAudioDeviceGuids", "XInputGetState", "XInputSetState",
           "T7LoaderInstallRedirects"}
IMPORTS = {"LoadLibraryW", "GetProcAddress", "GetModuleHandleW", "GetModuleFileNameW", "GetSystemDirectoryW",
           "VirtualProtect", "GetCommandLineW", "GetCurrentProcess", "TerminateProcess", "OutputDebugStringA",
           "FlushInstructionCache",
           "DisableThreadLibraryCalls", "CreateFileW", "WriteFile", "CloseHandle"}


def audit(path):
    pe = pefile.PE(str(path))
    assert pe.FILE_HEADER.Machine == 0x8664 and pe.FILE_HEADER.Characteristics & 0x2000, "must be an x64 DLL"
    exports = {s.name.decode() for s in pe.DIRECTORY_ENTRY_EXPORT.symbols if s.name}
    assert exports == EXPORTS, exports
    imported = {d.dll.decode().lower(): {i.name.decode() for i in d.imports if i.name}
                for d in getattr(pe, "DIRECTORY_ENTRY_IMPORT", [])}
    assert set(imported) == {"kernel32.dll"}, imported
    assert imported["kernel32.dll"] <= IMPORTS, imported["kernel32.dll"] - IMPORTS
    # the exe identity it compares against: cmp against 0x67363F2A and 0x1A53F000 as immediates in its code
    code = b"".join(s.get_data() for s in pe.sections if s.Characteristics & 0x20000000)
    for value in (0x67363F2A, 0x1A53F000):
        assert struct.pack("<I", value) in code, f"exe identity {value:#x} missing"
    print("PASS: XINPUT9_1_0.dll loader forwards XInput, imports only kernel32, checks the Store exe identity")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--dll", type=Path, required=True)
    audit(ap.parse_args().dll)
