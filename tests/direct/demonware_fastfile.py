"""The local service's fast file of the day (enhanced/offline/demonware_fastfile.cpp), built with the host compiler
and OpenSSL (tests/direct/demonware_fastfile.cpp), read back as the Store build's loader reads a fast file:

- the XFile header: magic, version 0x251, PC client, zlib, not encrypted, the shipped files' archive checksum and
  changelist, the zone name (the publisher file name without ".ff"), zone size 0x30;
- the blocks: each header's sizes and offset, zlib data that inflates to exactly the stated size, the end block,
  and zero padding after it; the zone stream is an empty XAssetList (0x30 zero bytes);
- the checksum buffer computed here independently, the way the loader computes it (this computation verifies the
  shipped fast files' RSA-PSS signatures with the key in the exe: see the docs), is the one the service accepts with
  its signature, and only that buffer with only that signature.
"""
import hashlib
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NAME = b"en_core_ffotd_tu32_593"


def checksum_buffer(data, name):
    buf = bytearray()
    i = 0
    for _ in range(4000):
        if i >= len(name):
            i = 0
        buf += bytes([name[i]]) * 4
        i += 1
    counts = [1, 1, 1, 1]
    off, block = 0x248, 0
    while True:
        compressed, _, aligned, _ = struct.unpack_from("<4I", data, off)
        if not compressed:
            break
        stream = block % 4
        sha = hashlib.sha1(data[off + 16:off + 16 + compressed]).digest()
        slot = ((stream + 4 * counts[stream]) % 800) * 20
        for j in range(20):
            buf[slot + j] ^= sha[j]
        counts[stream] += 1
        off += 16 + aligned
        block += 1
    return bytes(buf)


def check(data):
    h = data[:0x248]
    assert h[:8] == b"TAff0000" and struct.unpack_from("<I", h, 8)[0] == 0x251
    assert (h[12], h[13], h[14], h[15]) == (0, 1, 0, 0), h[12:16]
    assert struct.unpack_from("<I", h, 0x18)[0] == 0x012C661A
    assert h[0x1C:0x2C].hex() == "19a68ef5ca52603db7571297a78e6be3"
    size, external, mapped = struct.unpack_from("<3Q", h, 0x90)
    assert (size, external, mapped) == (0x30, 0, 0)
    assert struct.unpack_from("<10Q", h, 0xA8) == (0x30,) + (0,) * 9
    assert h[0xF8:0x138] == NAME + bytes(64 - len(NAME))
    assert h[0x238:0x248] == bytes(16)
    off, zone, blocks = 0x248, b"", 0
    while True:
        compressed, decompressed, aligned, offset = struct.unpack_from("<4I", data, off)
        if not compressed:
            break
        assert offset == off and aligned == (compressed + 3) & ~3 and decompressed <= 0x40000
        body = data[off + 16:off + 16 + compressed]
        z = zlib.decompressobj()
        out = z.decompress(body)
        assert z.eof and not z.unused_data and len(out) == decompressed
        zone += out
        off += 16 + aligned
        blocks += 1
    assert blocks == 3 and zone == bytes(0x30)
    assert data[off:] == bytes(len(data) - off) and len(data) - off >= 4 * 16
    return checksum_buffer(data, NAME)


def main():
    cxx = shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        sys.exit("no host C++ compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe, ff = Path(tmp) / "ffotd", Path(tmp) / "ffotd.ff"
        subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-D__declspec(x)=",
                        str(ROOT / "tests/direct/demonware_fastfile.cpp"),
                        str(ROOT / "enhanced/offline/demonware_fastfile.cpp"), "-lcrypto", "-o", str(exe)], check=True)
        # one process: it writes the file, then is given the buffer computed here, and asked about it
        p = subprocess.Popen([str(exe), str(ff)], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        line = p.stdout.readline()
        if line != b"written\n":
            sys.exit(f"FAIL: {line!r}")
        buffer = check(ff.read_bytes())
        out, _ = p.communicate(buffer)
        # accepted; changed buffer, changed signature, wrong sizes refused
        if out.split() != [b"1", b"0", b"0", b"0"] or p.returncode:
            sys.exit(f"FAIL: T7LocalSignatureIssued {out!r}")
    print("PASS: fast file of the day")


if __name__ == "__main__":
    main()
