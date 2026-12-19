#!/usr/bin/env python3
"""P0059: the local player's profile in the game folder (enhanced/direct/profile_file.cpp), with startup.cpp.

The real sources are compiled for the host with the Win32 calls they make replaced by a small mock over a temporary
folder (the "game folder": GetModuleFileNameW gives <folder>\\BlackOps3.exe). Checks: the first start makes
players\\profile.json with a random id and "Unknown Soldier", and later starts read the same player; an edited name is
used; a bad name keeps the id and is never written back; a bad file means no player and stays untouched; the file is
the one tools/enhanced/profile.py reads and writes; +direct_player takes precedence and leaves the file alone; failures
to read, write or get a random id do what the source says.
"""
import ctypes as C
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/enhanced"))
import profile as launcher_profile  # noqa: E402

MOCK = r'''
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <unistd.h>
#include <sys/stat.h>
static std::string folder;
static char commandLine[10000];
static unsigned int lastError, failOpenRead, randomFails, zeroRandoms;
static unsigned char randomByte = 0x5A;
static std::string debugLog;
static std::string Path(const wchar_t *w)
{
    std::string s;
    for (; *w; ++w) s += *w == L'\\' ? '/' : (char)*w;
    return s;
}
extern "C" {
void MockSetup(const char *dir, const char *cmd, unsigned int failRead, unsigned int fails, unsigned int zeros)
{
    folder = dir; failOpenRead = failRead; randomFails = fails; zeroRandoms = zeros; debugLog.clear();
    std::snprintf(commandLine, sizeof(commandLine), "%s", cmd);
}
const char *MockLog() { return debugLog.c_str(); }
char *GetCommandLineA() { return commandLine; }
void OutputDebugStringA(const char *s) { debugLog += s; debugLog += "\n"; }
unsigned int GetModuleFileNameW(void *, wchar_t *out, unsigned int size)
{
    std::string p = folder + "\\BlackOps3.exe";
    if (p.size() + 1 > size) return size;
    for (size_t i = 0; i <= p.size(); ++i) out[i] = (unsigned char)p[i];
    return (unsigned int)p.size();
}
void *CreateFileW(const wchar_t *path, unsigned int access, unsigned int, void *, unsigned int, unsigned int, void *)
{
    std::string p = Path(path);
    if (access & 0x80000000u)
    {
        if (failOpenRead) { lastError = 5; return (void *)-1; }
        FILE *f = std::fopen(p.c_str(), "rb");
        if (!f) { lastError = errno == ENOTDIR ? 3 : errno == ENOENT ? (access_dir(p) ? 2 : 3) : 5; return (void *)-1; }
        return f;
    }
    FILE *f = std::fopen(p.c_str(), "wb");
    if (!f) { lastError = 5; return (void *)-1; }
    return f;
}
int ReadFile(void *f, void *buffer, unsigned int size, unsigned int *read, void *)
{
    *read = (unsigned int)std::fread(buffer, 1, size, (FILE *)f);
    return 1;
}
int WriteFile(void *f, const void *buffer, unsigned int size, unsigned int *written, void *)
{
    *written = (unsigned int)std::fwrite(buffer, 1, size, (FILE *)f);
    return 1;
}
int CloseHandle(void *f) { std::fclose((FILE *)f); return 1; }
int CreateDirectoryW(const wchar_t *path, void *) { return mkdir(Path(path).c_str(), 0700) == 0; }
int MoveFileExW(const wchar_t *from, const wchar_t *to, unsigned int) { return std::rename(Path(from).c_str(), Path(to).c_str()) == 0; }
int DeleteFileW(const wchar_t *path) { return unlink(Path(path).c_str()) == 0; }
unsigned int GetLastError() { return lastError; }
long BCryptGenRandom(void *, unsigned char *out, unsigned int size, unsigned int)
{
    if (randomFails) { --randomFails; return -1; }
    for (unsigned int i = 0; i < size; ++i) out[i] = zeroRandoms ? 0 : randomByte++;
    if (zeroRandoms) --zeroRandoms;
    return 0;
}
}
'''
# whether the file's folder exists decides ERROR_FILE_NOT_FOUND (2) or ERROR_PATH_NOT_FOUND (3), as on Windows
MOCK = MOCK.replace("#include <sys/stat.h>", "#include <sys/stat.h>\n#include <cerrno>\nstatic bool access_dir(const std::string &p)"
                    " { std::string d = p.substr(0, p.rfind('/')); struct stat s; return stat(d.c_str(), &s) == 0; }")


def build(root):
    mock = root / "mock.cpp"
    mock.write_text(MOCK)
    out = root / "profile_file.so"
    subprocess.run(["g++", "-std=c++17", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", str(mock),
                    str(ROOT / "enhanced/direct/profile_file.cpp"), str(ROOT / "enhanced/direct/startup.cpp"),
                    str(ROOT / "enhanced/direct/profile.cpp"), "-o", str(out)], check=True)
    lib = C.CDLL(str(out))
    lib.MockSetup.argtypes = [C.c_char_p, C.c_char_p, C.c_uint, C.c_uint, C.c_uint]
    lib.MockLog.restype = C.c_char_p
    lib.T7DirectPlayerId.restype = C.c_ulonglong
    lib.T7DirectPlayerName.restype = C.c_char_p
    lib.T7DirectPlayerIdText.restype = C.c_char_p
    lib.T7DirectProfileParse.argtypes = [C.c_char_p, C.c_uint, C.c_char_p, C.c_char_p]
    return lib


class Game:
    def __init__(self, lib, root, name):
        self.lib, self.dir = lib, root / name
        self.dir.mkdir()
        self.file = self.dir / "players" / "profile.json"

    def start(self, cmd=b"BlackOps3.exe", fail_read=0, random_fails=0, zero_randoms=0):
        self.lib.MockSetup(str(self.dir).encode(), cmd, fail_read, random_fails, zero_randoms)
        ok = bool(self.lib.T7DirectLoadStartupProfile())
        return ok, self.lib.MockLog().decode()

    def player(self):
        return self.lib.T7DirectPlayerIdText(0).decode(), self.lib.T7DirectPlayerName(0).decode()

    def write(self, text):
        self.file.parent.mkdir(exist_ok=True)
        self.file.write_text(text)


def main():
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        lib = build(root)

        # the first start makes the profile; the next ones are the same player
        g = Game(lib, root, "first")
        ok, log = g.start()
        assert ok and "T7D:LOCAL_PROFILE_CREATED" in log, log
        pid, name = g.player()
        assert name == "Unknown Soldier" and len(pid) == 16 and int(pid, 16), (pid, name)
        record = launcher_profile.validate_profile(json.loads(g.file.read_text()))
        assert record == {"format": 1, "id": pid, "name": "Unknown Soldier"}, record
        assert not (g.file.parent / "profile.json.tmp").exists()
        before = g.file.read_bytes()
        ok, log = g.start()
        assert ok and "T7D:LOCAL_PROFILE_LOADED" in log and g.player() == (pid, "Unknown Soldier"), log
        assert g.file.read_bytes() == before

        # renaming: edit the file; the launcher's own writer (tools/enhanced/profile.py) makes the same file
        launcher_profile.load_or_create(g.file, "Peter G")
        ok, log = g.start()
        assert ok and g.player() == (pid, "Peter G"), (g.player(), log)
        g.write('{ "name": "Lizard_Peter-1", "format": 1, "id": "%s" }\r\n' % pid.upper())
        ok, log = g.start()
        assert ok and g.player() == (pid, "Lizard_Peter-1"), g.player()

        # a name the game can't use: the id stays, the player is Unknown Soldier, the file is left as it is
        for bad in ["bad;name", "x" * 32, "y" * 70, "", " lead", "trail ", 'q\\"uote', "tab\tx"]:
            text = '{"format":1,"id":"%s","name":"%s"}' % (pid, bad)
            g.write(text)
            ok, log = g.start()
            assert ok and "T7D:LOCAL_PROFILE_NAME_INVALID" in log and g.player() == (pid, "Unknown Soldier"), (bad, log)
            assert g.file.read_text() == text

        # a file that isn't a profile: no player, nothing written
        for text in ['{"format":1,"id":"0000000000000000","name":"A"}', '{"format":2,"id":"%s","name":"A"}' % pid,
                     '{"format":1,"id":"%sz","name":"A"}' % pid[:15], '{"format":1,"id":"%s"}' % pid,
                     '{"format":1,"id":"%s","name":"A","x":1}' % pid, '{"format":1,"id":"%s","name":"A"} x' % pid,
                     '{"format":10,"id":"%s","name":"A"}' % pid, '{"format":1,"format":1,"id":"%s"}' % pid,
                     "", "not json", "{" * 600]:
            g.write(text)
            ok, log = g.start()
            assert not ok and "T7D:LOCAL_PROFILE_INVALID" in log and not lib.T7DirectPlayerId(0), (text[:40], log)
            assert g.file.read_text() == text

        # +direct_player takes precedence and leaves the file alone; a bad one is no player (not the file's)
        g.write('{"format":1,"id":"%s","name":"From File"}' % pid)
        ok, _ = g.start(b'BlackOps3.exe +direct_player ABCDEF0000000012 "Local One"')
        assert ok and g.player() == ("abcdef0000000012", "Local One")
        ok, _ = g.start(b'BlackOps3.exe +direct_player bad Player')
        assert not ok and not lib.T7DirectPlayerId(0)
        assert json.loads(g.file.read_text())["name"] == "From File"

        # a profile that can't be read (access denied) is not replaced
        ok, log = g.start(fail_read=1)
        assert not ok and "T7D:LOCAL_PROFILE_UNREADABLE" in log
        assert json.loads(g.file.read_text())["name"] == "From File"

        # no players folder and it can't be made (a file is in its place): a player for this run, not saved
        g2 = Game(lib, root, "readonly")
        (g2.dir / "players").write_text("in the way")
        ok, log = g2.start()
        assert ok and "T7D:LOCAL_PROFILE_NOT_SAVED" in log and g2.player()[1] == "Unknown Soldier", log

        # the random id: an all-zero draw is drawn again; no random number at all means no player
        g3 = Game(lib, root, "zero")
        ok, log = g3.start(zero_randoms=1)
        assert ok and int(g3.player()[0], 16), g3.player()
        other = g3.player()[0]
        g4 = Game(lib, root, "norandom")
        ok, log = g4.start(random_fails=1)
        assert not ok and not g4.file.exists()

        # two games made two different players
        assert pid != other, (pid, other)
    print("PASS: the local profile in the game folder (players\\profile.json): created once as Unknown Soldier, "
          "renamed by editing, bad files untouched, +direct_player first")


if __name__ == "__main__":
    main()
