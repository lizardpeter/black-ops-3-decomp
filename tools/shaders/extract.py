#!/usr/bin/env python3
"""Take the game's shaders out of the fastfiles and list what they are.

    python3 tools/shaders/extract.py [--originals DIR] [--out DIR] [--zones a,b,...]

Reads every fastfile in DIR/zone (default .work/originals), finds the shader programs in its decompressed stream and
writes each different one to OUT/<hash>.dxbc (default .work/shaders; the game's own content, never committed), where the
hash is the one in its container. Writes the list, which holds names and counts but no code, to
analysis/BlackOps3_MSStore/renderer/shaders.tsv, and what a converter has to handle to shader_features.tsv.

A shader is stored with the name of the file it was compiled from ("lit.hlsl#1a2b3c4d") and the preprocessor
definitions; the same program often appears under several names and in several fastfiles. Each is compiled for up to
five variants of the driver (PC_GENERIC, PC_GENERIC_UNOPT, PC_NVIDIA, PC_AMD, with SHADER_DEBUG_FEATURES or not).
"""
import argparse
import re
import struct
import sys
import zlib
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import dxbc  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "analysis" / "BlackOps3_MSStore" / "renderer"
BOUNDARY = 0x800000
NAME = re.compile(rb"([A-Za-z0-9_./\\-]+\.hlsl#[0-9a-f]+)\0((?:#define [^\0]*)?)")
WINDOW = 1 << 22  # more than any shader and its names


def stream(path):
    """The fastfile's decompressed blocks (docs/content.md)."""
    with open(path, "rb") as f:
        header = f.read(0x248)
        if header[:4] != b"TAff" or header[13] not in (1, 2):
            raise ValueError(f"{path.name}: {header[:8]!r}, compression {header[13]}")
        while True:
            at = f.tell()
            head = f.read(16)
            if len(head) < 16:
                return
            packed, size, stored, _ = struct.unpack("<4I", head)
            if packed == 0:
                return
            if size == 0:  # no room before the next 8 MB boundary: the data goes on there
                f.seek((at + BOUNDARY - 1) // BOUNDARY * BOUNDARY)
                continue
            yield zlib.decompressobj().decompress(f.read(stored)[:packed])


def shaders(path):
    """(name, definitions, container) for each shader in the fastfile, in order."""
    data, name, defines, start = b"", b"", b"", 0
    source = stream(path)
    more = True
    while more:
        for block in source:
            data += block
            if len(data) - start >= 2 * WINDOW:
                break
        else:
            more = False
        limit = len(data) if not more else len(data) - WINDOW
        while True:
            at = data.find(b"DXBC", start, limit)
            if at < 0:
                break
            last = None
            for last in NAME.finditer(data, start, at):
                pass
            if last:
                name, defines = last.groups()
            size, count = struct.unpack_from("<II", data, at + 24)
            if struct.unpack_from("<I", data, at + 20)[0] != 1 or not 0 < count < 32 or at + size > len(data):
                start = at + 4
                continue
            yield name.decode(), defines.decode("latin1"), data[at:at + size]
            start = at + size
        keep = max(start, limit - WINDOW if more else limit)
        data, start = data[keep:], 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--originals", type=Path, default=ROOT / ".work" / "originals")
    ap.add_argument("--out", type=Path, default=ROOT / ".work" / "shaders")
    ap.add_argument("--zones")
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    zones = sorted((args.originals / "zone").glob("*.ff"))
    if args.zones:
        zones = [z for z in zones if z.stem in args.zones.split(",")]
    found, names, places, total = {}, defaultdict(set), defaultdict(set), 0
    for zone in zones:
        n = 0
        for name, _, code in shaders(zone):
            key = code[4:20].hex()
            if found.setdefault(key, code) != code:
                sys.exit(f"{key}: two programs with one hash")
            names[key].add(name)
            places[key].add(zone.stem)
            n += 1
        total += n
        print(f"{zone.name}: {n} shaders, {len(found)} different so far", flush=True)
    rows, features = [], defaultdict(Counter)
    for key, code in found.items():
        (args.out / f"{key}.dxbc").write_bytes(code)
        stage, model, words = dxbc.program(code)
        count = 0
        for ins in dxbc.instructions(words):
            count += 1
            detail = ins.name
            if ins.name == "customdata":
                detail += f" {ins.token >> 11}"
            elif ins.name == "dcl_resource" or ins.name == "dcl_uav_typed":
                detail += f" {dxbc.DIMENSIONS[ins.token >> 11 & 0x1F]} {'/'.join(sorted({'%x' % (ins.tail[0] >> s & 15) for s in (0, 4, 8, 12)}))}"
            elif ins.name in ("dcl_input_sgv", "dcl_input_siv", "dcl_input_ps_sgv", "dcl_input_ps_siv", "dcl_output_siv",
                              "dcl_output_sgv"):
                detail += f" {ins.tail[0]}"
            elif ins.name == "dcl_globalflags":
                detail += f" {ins.token >> 11 & 0x1FFF:x}"
            elif ins.name == "dcl_input_ps":
                detail += f" interpolation {ins.token >> 11 & 0xF}"
            for used in {detail, *(f"operand {o.type}" for o in ins.operands),
                         *(f"relative {o.type}[{d}]" for o in ins.operands for d, x in enumerate(o.indexes) if x[1])}:
                features[used][stage] += 1
            features[detail]["programs"] += 0
        rows.append((key, stage, model, len(code), count, "1" if any(t == "RDEF" for t, _ in dxbc.chunks(code)) else "0",
                     ",".join(sorted(places[key])), ",".join(sorted(names[key]))))
    if not args.zones:
        rows.sort()
        with open(OUT / "shaders.tsv", "w") as f:
            f.write("hash\tstage\tmodel\tbytes\tinstructions\treflection\tfastfiles\tnames\n")
            f.writelines("\t".join(map(str, r)) + "\n" for r in rows)
        with open(OUT / "shader_features.tsv", "w") as f:
            f.write("feature\t" + "\t".join(dxbc.STAGES) + "\n")
            for k in sorted(features):
                f.write(k + "\t" + "\t".join(str(features[k][s]) for s in dxbc.STAGES) + "\n")
    print(f"{total} shaders, {len(found)} different, {sum(map(len, found.values())):,} bytes")
    print(dict(Counter((r[1], r[2]) for r in rows)))


if __name__ == "__main__":
    main()
