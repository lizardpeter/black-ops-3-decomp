#!/usr/bin/env python3
"""Validates actual bootstrap command-line parsing using compiled C++ functions."""
import ctypes as C
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MOCK = r'''
static char commandLine[10000] = {};
extern "C" char *GetCommandLineA() { return commandLine; }
// No +direct_player means the game folder's profile (profile_file.cpp, tested in tests/direct/profile_file.py):
// here its file can't be opened (access denied), so there is no player, as before that profile existed.
extern "C" unsigned int GetModuleFileNameW(void *, wchar_t *out, unsigned int) { out[0] = L'C'; out[1] = L'\\'; out[2] = L'g'; out[3] = 0; return 3; }
extern "C" void *CreateFileW(const wchar_t *, unsigned int, unsigned int, void *, unsigned int, unsigned int, void *) { return (void *)-1; }
extern "C" unsigned int GetLastError() { return 5; }
extern "C" int ReadFile(void *, void *, unsigned int, unsigned int *, void *) { return 0; }
extern "C" int WriteFile(void *, const void *, unsigned int, unsigned int *, void *) { return 0; }
extern "C" int CloseHandle(void *) { return 1; }
extern "C" int CreateDirectoryW(const wchar_t *, void *) { return 0; }
extern "C" int MoveFileExW(const wchar_t *, const wchar_t *, unsigned int) { return 0; }
extern "C" int DeleteFileW(const wchar_t *) { return 0; }
extern "C" long BCryptGenRandom(void *, unsigned char *, unsigned int, unsigned int) { return -1; }
extern "C" void OutputDebugStringA(const char *) {}
extern "C" void SetMockCommandLine(const char *text)
{
    unsigned int n = 0;
    while (text && text[n] && n < sizeof(commandLine) - 1) { commandLine[n] = text[n]; ++n; }
    commandLine[n] = 0;
}
'''
def main():
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        mock = root / "mock.cpp"
        mock.write_text(MOCK)
        output = root / "bootstrap.so"
        subprocess.run(["g++", "-std=c++17", "-shared", "-fPIC", "-Wall", "-Wextra",
                        "-Werror", str(mock), str(ROOT / "enhanced/direct/startup.cpp"),
                        str(ROOT / "enhanced/direct/profile.cpp"), str(ROOT / "enhanced/direct/profile_file.cpp"),
                        "-o", str(output)], check=True)
        lib = C.CDLL(str(output))
        lib.SetMockCommandLine.argtypes = [C.c_char_p]
        lib.T7DirectPlayerId.restype = C.c_ulonglong
        lib.T7DirectPlayerName.argtypes = [C.c_int]
        lib.T7DirectPlayerName.restype = C.c_char_p
        for cmd, expected in [
            (b'bo3.exe +direct_player ABCDEF0000000012 "Local One"', True),
            (b'bo3.exe +direct_player 0000000000000000 Player', False),
            (b'bo3.exe +direct_player bad Player', False),
            (b'bo3.exe +direct_player 0000000000000001', False),
            (b'bo3.exe +direct_player 0000000000000001 Player +direct_player 0000000000000002 Other', False),
            (b'bo3.exe "+direct_player 0000000000000001 Player"', False),
            (b'bo3.exe +direct_player 0000000000000001 "unfinished', False),
            (b'bo3.exe +direct_player 0000000000000001 "bad;command"', False),
            (b'bo3.exe +direct_player 0000000000000001 Player ' + b'x' * 8200, False),
        ]:
            lib.SetMockCommandLine(cmd)
            ok = bool(lib.T7DirectLoadStartupProfile())
            assert ok == expected, (cmd[:50], ok, expected)
            assert bool(lib.T7DirectPlayerId(0)) == expected
            if expected: assert lib.T7DirectPlayerName(0) == b"Local One"
    print("PASS: bounded command-line startup profile, duplicate rejection and no stale ID")
if __name__ == "__main__":
    main()
