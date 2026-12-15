#!/usr/bin/env python3
"""Execute the offline runtime's local XPackage and XStore objects (gdk_package.cpp, gdk_store.cpp) natively.

Built with the host compiler against small stand-ins for the Windows calls and the async plumbing they use (the
game folder is a temporary folder; an async operation completes at once and calls its callback, as the local
plumbing does on the game's immediate queues). Checked:
- the package object answers its class with IXPackageImpl3 (e2a4734b-2f4a-456d-aa8f-d065e04fb209) and nothing else;
  IsPackagedProcess false, locale en-US, unrelated slots still fail;
- XPackageEnumeratePackages lists the multiplayer package (store id 9N7LLT9RG1V8, details laid out as the game reads
  them) only when zone/mp_common.ff is in the game folder, and nothing for XPackageKind::Game; the mount path is the
  game folder; an unknown package doesn't mount;
- the Store object answers its class with each IXStoreImpl interface; the entitled durables are the full game's two
  mode products, installed or not (one alone is the Multiplayer Starter Pack); a package's license is valid only when
  it is installed and with a context.
"""
import ctypes as C
import os
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class Guid(C.Structure):
    _fields_ = [("a", C.c_uint32), ("b", C.c_uint16), ("c", C.c_uint16), ("d", C.c_ubyte * 8)]


def guid(a, b, c, bytes8):
    return Guid(a, b, c, (C.c_ubyte * 8)(*bytes8))


CLASS = guid(0xaf406016, 0xe850, 0x4aa8, [0xa8, 0x8d, 0x2f, 0x3d, 0xcb, 0x9d, 0xac, 0x7e])
IID3 = guid(0xe2a4734b, 0x2f4a, 0x456d, [0xaa, 0x8f, 0xd0, 0x65, 0xe0, 0x4f, 0xb2, 0x09])
WRONG = guid(0xe2a4734b, 0x2f4a, 0x456d, [0xaa, 0x8f, 0x06, 0x5e, 0x04, 0xfb, 0x20, 0x09])
USER = guid(0x01acd177, 0x91f9, 0x4763, [0xa3, 0x8e, 0xcc, 0xbb, 0x55, 0xce, 0x32, 0xe0])
STORE = guid(0x0dd112ac, 0x7c24, 0x448c, [0xb9, 0x2b, 0x39, 0x60, 0xfb, 0x5b, 0xd3, 0x0c])
STORE5 = guid(0x5c48dedf, 0x0b67, 0x4492, [0xa4, 0xb5, 0x68, 0x29, 0xb8, 0xe7, 0x96, 0xe1])

# Host stand-ins: the Windows calls (wchar_t is the host's; the code under test only passes it through) and the
# local async plumbing (gdk_local_user.cpp's T7LocalBeginCompletion / TakeCompletion).
STANDINS = r'''
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <sys/stat.h>
#include "gdk_local.h"
extern "C" void OutputDebugStringA(const char *) {}
extern "C" unsigned long GetModuleFileNameW(void *, wchar_t *out, unsigned long size)
{
    const char *exe = getenv("T7_TEST_EXE");
    size_t n = mbstowcs(out, exe, size);
    return n < size ? (unsigned long)n : 0;
}
extern "C" unsigned long GetFileAttributesW(const wchar_t *path)
{
    char p[2048];
    wcstombs(p, path, sizeof p);
    for (char *c = p; *c; ++c) if (*c == '\\') *c = '/';
    struct stat st;
    return stat(p, &st) ? 0xFFFFFFFFu : 0x80u;
}
void Gdk_Copy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void Gdk_Zero(void *d, size_t n) { memset(d, 0, n); }
size_t Gdk_StrLen(const char *s) { return s ? strlen(s) : 0; }
const char kLocalMountIdentity[] = "m", kLocalProductsIdentity[] = "p", kLocalLicenseIdentity[] = "l";
HRESULT T7LocalBeginCompletion(XAsyncBlock *b, const char *kind, u64 payload)
{
    if (!b) return GDK_E_POINTER;
    memcpy(b->internal, &kind, 8); memcpy(b->internal + 8, &payload, 8);
    if (b->callback) b->callback(b);
    return GDK_S_OK;
}
HRESULT T7LocalTakeCompletion(XAsyncBlock *b, const char *kind, u64 *payload)
{
    const char *k; memcpy(&k, b->internal, 8);
    if (k != kind) return GDK_E_INVALIDARG;
    memcpy(payload, b->internal + 8, 8); memset(b->internal, 0, 32);
    return GDK_S_OK;
}
'''


class Details(C.Structure):
    _fields_ = [("packageIdentifier", C.c_char_p), ("version", C.c_uint64), ("kind", C.c_uint32),
                ("displayName", C.c_char_p), ("description", C.c_char_p), ("publisher", C.c_char_p),
                ("storeId", C.c_char_p), ("installing", C.c_bool), ("index", C.c_uint32), ("count", C.c_uint32)]


class Async(C.Structure):
    _fields_ = [("queue", C.c_void_p), ("context", C.c_void_p), ("callback", C.c_void_p), ("internal", C.c_ubyte * 32)]


def run(game):
    with tempfile.TemporaryDirectory() as temp:
        temp = Path(temp)
        (temp / "standins.cpp").write_text(STANDINS)
        dll = temp / "package.so"
        subprocess.run(["g++", "-std=c++17", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror",
                        "-Wno-unused-parameter", "-D__declspec(x)=", "-I", str(ROOT / "enhanced/offline"),
                        str(ROOT / "enhanced/offline/gdk_package.cpp"), str(ROOT / "enhanced/offline/gdk_store.cpp"),
                        str(temp / "standins.cpp"), "-o", str(dll)], check=True)
        os.environ["T7_TEST_EXE"] = str(game / "BlackOps3.exe")
        image = C.CDLL(str(dll))
        query = image.T7OfflinePackageQuery
        query.argtypes = [C.POINTER(Guid), C.POINTER(Guid), C.POINTER(C.c_void_p)]
        query.restype = C.c_int32
        handle = C.c_void_p(1234)
        assert query(C.byref(USER), C.byref(IID3), C.byref(handle)) != 0 and not handle.value
        assert query(C.byref(CLASS), C.byref(WRONG), C.byref(handle)) != 0 and not handle.value
        assert query(C.byref(CLASS), C.byref(IID3), C.byref(handle)) == 0 and handle.value
        this = handle.value
        table = (C.c_void_p * 41).from_address(C.c_void_p.from_address(this).value)
        assert C.CFUNCTYPE(C.c_bool, C.c_void_p)(table[4])(this) is False
        text = C.create_string_buffer(16)
        assert C.CFUNCTYPE(C.c_int32, C.c_void_p, C.c_size_t, C.c_char_p)(table[11])(this, 16, text) == 0
        assert text.value == b"en-US"
        assert C.CFUNCTYPE(C.c_int32, C.c_void_p)(table[3])(this) < 0

        seen = []
        CB = C.CFUNCTYPE(C.c_bool, C.c_void_p, C.POINTER(Details))
        cb = CB(lambda ctx, d: seen.append((d.contents.packageIdentifier, d.contents.storeId, d.contents.kind,
                                            d.contents.index, d.contents.count)) or True)
        enum = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.c_uint32, C.c_uint32, C.c_void_p, CB)(table[39])
        assert enum(this, 0, 0, None, cb) == 0 and not seen
        assert enum(this, 1, 0, None, cb) == 0
        installed = (game / "zone" / "mp_common.ff").exists()
        assert seen == ([(b"T7Local.Multiplayer", b"9N7LLT9RG1V8", 1, 0, 1)] if installed else []), seen

        mount = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.c_char_p, C.POINTER(Async))(table[37])
        result = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.POINTER(Async), C.POINTER(C.c_void_p))(table[38])
        size = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.c_void_p, C.POINTER(C.c_size_t))(table[24])
        path = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.c_void_p, C.c_size_t, C.c_char_p)(table[25])
        block = Async()
        assert mount(this, b"T7Local.Other", C.byref(block)) < 0
        if installed:
            assert mount(this, b"T7Local.Multiplayer", C.byref(block)) == 0
            h = C.c_void_p()
            assert result(this, C.byref(block), C.byref(h)) == 0 and h.value
            n = C.c_size_t()
            assert size(this, h, C.byref(n)) == 0
            buf = C.create_string_buffer(n.value)
            assert path(this, h, n.value, buf) == 0 and buf.value == str(game).encode(), buf.value
            assert path(this, h, n.value - 1, buf) < 0
        assert size(this, C.c_void_p(1234), C.byref(C.c_size_t())) < 0

        store_query = image._Z21T7LocalStoreInterfacePKvS0_
        store_query.argtypes = [C.c_void_p, C.c_void_p]
        store_query.restype = C.c_void_p
        assert store_query(C.addressof(STORE), C.addressof(USER)) is None
        store = store_query(C.addressof(STORE), C.addressof(STORE5))
        assert store and store_query(C.addressof(STORE), C.addressof(STORE)) == store
        slots = (C.c_void_p * 82).from_address(C.c_void_p.from_address(store).value)
        assert all(slots), "every XStore slot is filled"
        context = C.c_void_p()
        assert C.CFUNCTYPE(C.c_int32, C.c_void_p, C.c_void_p, C.POINTER(C.c_void_p))(slots[3])(
            store, None, C.byref(context)) == 0 and context.value
        entitled = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.c_void_p, C.c_uint32, C.c_uint32, C.POINTER(Async))(slots[9])
        entitled_result = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.POINTER(Async), C.POINTER(C.c_void_p))(slots[10])
        PCB = C.CFUNCTYPE(C.c_bool, C.POINTER(C.c_char_p), C.c_void_p)
        products = []
        pcb = PCB(lambda product, ctx: products.append(product[0]) or True)
        enumerate_products = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.c_void_p, C.c_void_p, PCB)(slots[15])
        for kinds, want in ((2, [b"9N7LLT9RG1V8", b"9P0MP154GX38"]), (1, [])):
            products.clear()
            block = Async()
            assert entitled(store, context, kinds, 25, C.byref(block)) == 0
            q = C.c_void_p()
            assert entitled_result(store, C.byref(block), C.byref(q)) == 0 and q.value
            assert enumerate_products(store, q, None, pcb) == 0 and products == want, (kinds, products)
        assert C.CFUNCTYPE(C.c_bool, C.c_void_p, C.c_void_p)(slots[16])(store, q) is False
        license_async = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.c_void_p, C.c_char_p, C.POINTER(Async))(slots[20])
        license_result = C.CFUNCTYPE(C.c_int32, C.c_void_p, C.POINTER(Async), C.POINTER(C.c_void_p))(slots[21])
        valid = C.CFUNCTYPE(C.c_bool, C.c_void_p, C.c_void_p)(slots[22])
        block = Async()
        assert license_async(store, None, b"T7Local.Multiplayer", C.byref(block)) < 0
        assert license_async(store, context, b"T7Local.Other", C.byref(block)) < 0
        if installed:
            assert license_async(store, context, b"T7Local.Multiplayer", C.byref(block)) == 0
            lic = C.c_void_p()
            assert license_result(store, C.byref(block), C.byref(lic)) == 0 and valid(store, lic) is True
        assert valid(store, C.c_void_p(1234)) is False
        assert C.CFUNCTYPE(C.c_int32, C.c_void_p)(slots[49])(store) < 0  # purchases: not here
    return installed


def main():
    # Each case in its own process: the content is probed once per process, as in the game.
    import sys
    if len(sys.argv) > 1:
        print(run(Path(sys.argv[1])))
        return
    with tempfile.TemporaryDirectory() as game:
        game = Path(game)
        (game / "zone").mkdir()
        assert subprocess.run([sys.executable, __file__, str(game)], capture_output=True, text=True,
                              check=True).stdout.strip() == "False"
        (game / "zone" / "mp_common.ff").write_bytes(b"TAff0000")
        assert subprocess.run([sys.executable, __file__, str(game)], capture_output=True, text=True,
                              check=True).stdout.strip() == "True"
    print("PASS: local XPackage (IXPackageImpl3, content packages from the game folder, mounts) and XStore "
          "(entitled durables, package licenses)")


if __name__ == "__main__":
    main()
