#!/usr/bin/env python3
"""Compare the enhanced build's shader converter with vkd3d-shader, by running the game's shaders through both.

    python3 tests/vulkan/compare.py [--stage ps|vs|cs] [--sample N] [--seeds 1,2,3] [--log FILE] [hash ...]

Needs the shaders tools/shaders/extract.py takes from the fastfiles (.work/shaders), clang++, glslangValidator,
libvkd3d-dev and a Vulkan 1.3 software driver, so it runs where the originals are, not in CI. Each shader and seed is a
process of its own with a time limit, and its loops are cut short (limit_loops). The driver runs
on one thread so that shaders whose threads race give one answer.
"""
import argparse
import os
import random
import struct
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
OUT = ROOT / "build" / "vulkan-tests"
SHADERS = ROOT / ".work" / "shaders"
sys.path.insert(0, str(ROOT / "tools" / "shaders"))
import dxbc  # noqa: E402


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    exe = OUT / "compare_shaders"
    gfx = ROOT / "enhanced" / "gfx_vk"
    subprocess.run(["clang++", "-std=c++17", "-O1", "-g", "-Wall", "-Werror", "-fno-exceptions",
                    f"-I{ROOT / 'include' / '_external' / 'vulkan'}", f"-I{ROOT / 'include'}", f"-I{gfx}",
                    "-I/usr/include/vkd3d", gfx / "dxbc_convert.cpp", gfx / "vk_api.cpp", HERE / "platform_host.cpp",
                    HERE / "compare_shaders.cpp", "-ldl", "-lvkd3d-shader", "-l:libvulkan.so.1", "-o", exe], check=True)
    return exe


def validate(names):
    """Converts shaders as they are, of every stage, and checks each result with spirv-val."""
    gfx, exe, listing = ROOT / "enhanced" / "gfx_vk", OUT / "convert_shaders", OUT / "all.txt"
    subprocess.run(["clang++", "-std=c++17", "-O2", "-Wall", "-Werror", "-fno-exceptions", f"-I{ROOT / 'include'}", f"-I{gfx}",
                    gfx / "dxbc_convert.cpp", gfx / "spirv_pack.cpp", gfx / "vk_api.cpp", HERE / "platform_host.cpp", HERE / "convert_shaders.cpp",
                    "-ldl", "-o", exe], check=True)
    listing.write_text("".join(f"{name}\n" for name in names))
    converted = subprocess.run([exe, SHADERS, OUT, listing], capture_output=True, text=True)
    bad = [line for line in converted.stdout.splitlines() if "FAIL" in line]

    def check(name):
        path = OUT / f"{name}.spv"
        if not path.exists():
            return None
        r = subprocess.run(["spirv-val", "--target-env", "vulkan1.3", path], capture_output=True, text=True)
        path.unlink()
        return f"{name} invalid: {r.stderr.strip()[:200]}" if r.returncode else None

    with ThreadPoolExecutor(os.cpu_count()) as pool:
        bad += [line for line in pool.map(check, names) if line]
    print(f"{len(names)} shaders converted and valid" if not bad and not converted.returncode else "\n".join(bad or ["converting failed"]), flush=True)
    return not bad and not converted.returncode


def feed(inputs, integers):
    """The vertex shader for a set of registers: a quad whose outputs differ per vertex, register and component."""
    path = OUT / f"feed_{inputs:x}_{integers:x}.spv"
    if path.exists():
        return path
    lines, body = [], []
    for reg in range(32):
        if not inputs >> reg & 1:
            continue
        if integers >> reg & 1:
            lines.append(f"layout(location = {reg}) out flat uvec4 r{reg};")
            body.append(f"r{reg} = (uvec4({reg}, {reg + 1}, {reg + 2}, {reg + 3}) * seed) % 3;")
        else:
            lines.append(f"layout(location = {reg}) out vec4 r{reg};")
            body.append(f"r{reg} = value({reg});")
    source = path.with_suffix(f".{os.getpid()}.vert")
    source.write_text("""#version 460
layout(push_constant) uniform Push { uint seed; };
vec4 value(int reg)
{
    float at = float(reg * 4 + gl_VertexIndex) + float(seed) * 0.37;
    return fract(vec4(0.129, 0.317, 0.541, 0.733) * (at + 1.0)) * 1.5 - 0.25;
}
""" + "\n".join(lines) + """
void main()
{
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    float w = 1.0 + 0.25 * float(gl_VertexIndex);
    gl_Position = vec4((corner * 2.0 - 1.0) * w, (0.2 + 0.5 * corner.x) * w, w);
    """ + "\n    ".join(body) + "\n}\n")
    subprocess.run(["glslangValidator", "-V", "--quiet", "--target-env", "vulkan1.3", "-o", path, source], check=True)
    source.unlink()
    return path


LOOPS = 256  # iterations of all a shader's loops together, per pixel or thread


def limit_loops(data):
    """The same shader, leaving every loop once LOOPS iterations have gone by: the counts and indexes that end the
    game's loops come from its buffers, which here hold random words. Both translations get the changed bytecode."""
    stage, _, words = dxbc.program(data)
    listed = list(dxbc.instructions(words))
    if not any(i.name == "loop" for i in listed):
        return data
    op = {name: n for n, name in enumerate(dxbc.OPS)}
    temps = next((i.tail[0] for i in listed if i.name == "dcl_temps"), None)
    if temps is None:
        return data
    imm, x, y = 0x4001, 0x0010000A, 0x0010001A          # an immediate, and one component of a temporary to read
    start = [op["mov"] | 5 << 24, 0x00100032, temps, imm, 0]
    step = [op["iadd"] | 7 << 24, 0x00100012, temps, x, temps, imm, 1,
            op["uge"] | 7 << 24, 0x00100022, temps, x, temps, imm, LOOPS,
            op["breakc"] | 1 << 18 | 3 << 24, y, temps]
    out, begun = [], False
    for n, ins in enumerate(listed):
        end = listed[n + 1].offset if n + 1 < len(listed) else len(words)
        body = list(words[ins.offset:end])
        if ins.name == "dcl_temps":
            body[1] = temps + 1
        elif not begun and not ins.name.startswith("dcl_") and ins.name != "customdata":
            begun = True
            out += start
        out += body
        if ins.name == "loop":
            out += step
    parts = []
    for tag, body in dxbc.chunks(data):
        if tag in ("SHDR", "SHEX"):
            version, = struct.unpack_from("<I", body)
            body = struct.pack(f"<{len(out) + 2}I", version, len(out) + 2, *out)
        if tag != "RDEF":  # the reflection data isn't needed
            parts.append((tag, body))
    return dxbc.container(parts)


def as_pixel_shaders(data):
    """A vertex shader's code as pixel shaders, so that it can be compared like one: its inputs come interpolated from
    feed(), and its output registers, whatever they mean, are written to targets, eight at a time (the others go to
    spare temporaries). What only a vertex shader has is tested in test_convert.py."""
    _, _, words = dxbc.program(data)
    listed = list(dxbc.instructions(words))
    op = {name: n for n, name in enumerate(dxbc.OPS)}
    integers = {e[4] for e in dxbc.signature(data, "ISGN") if e[3] != 3}
    inputs = sorted({e[4] for e in dxbc.signature(data, "ISGN")})
    outputs = sorted({e[4] for e in dxbc.signature(data, "OSGN")})
    temps = next(i.tail[0] for i in listed if i.name == "dcl_temps")
    for first in range(0, len(outputs), 8):
        group = outputs[first:first + 8]
        out = []
        for n, ins in enumerate(listed):
            end = listed[n + 1].offset if n + 1 < len(listed) else len(words)
            body = list(words[ins.offset:end])
            if ins.name in ("dcl_input", "dcl_input_sgv"):
                reg = ins.operands[0].indexes[0][0]
                body = [op["dcl_input_ps"] | (1 if reg in integers else 2) << 11 | 3 << 24, *body[1:3]]
            elif ins.name in ("dcl_output", "dcl_output_siv"):
                if ins.operands[0].indexes[0][0] not in group:
                    continue
                body = [op["dcl_output"] | 3 << 24, *body[1:3]]
            elif ins.name == "dcl_temps":
                body[1] = temps + max(outputs) + 1
            if ins.name != "customdata":
                at = 1
                while body[at - 1] >> 31 and at < len(body):
                    at += 1
                for o in ins.operands or ():
                    if o.type == "output":
                        where = at + 1
                        while body[where - 1] >> 31:
                            where += 1
                        if body[where] in group:
                            body[where] = group.index(body[where])
                        else:
                            body[at] &= ~(0xFF << 12)  # a temporary
                            body[where] += temps
                    _, at = dxbc.operand(body, at)
            out += body

        def signature(registers, name, kinds):
            text = 8 + 24 * len(registers)
            rows = [struct.pack("<6I", text, i, 0, kinds(reg), i if name == "SV_Target" else reg, 0xF0F if name != "SV_Target" else 0xF)
                    for i, reg in enumerate(registers)]
            return struct.pack("<II", len(registers), 8) + b"".join(rows) + name.encode().ljust(12, b"\0")

        yield dxbc.container([("ISGN", signature(inputs, "T", lambda reg: 1 if reg in integers else 3)),
                              ("OSGN", signature(group, "SV_Target", lambda reg: 3)),
                              ("SHEX", struct.pack(f"<{len(out) + 2}I", 0x50, len(out) + 2, *out))])


def describe(data):
    """(stage, the textures and samplers used for comparisons, inputs, integer inputs)"""
    stage, _, words = dxbc.program(data)
    textures = samplers = 0
    for ins in dxbc.instructions(words):
        if ins.name in ("sample_c", "sample_c_lz", "gather4_c"):
            textures |= 1 << ins.operands[2].indexes[0][0]
            samplers |= 1 << ins.operands[3].indexes[0][0]
    inputs = integers = 0
    for name, _, system, kind, reg, _, _ in dxbc.signature(data, "ISGN"):
        if system == 0 or stage == "vs":
            inputs |= 1 << reg
            if kind != 3:
                integers |= 1 << reg
    return stage, textures, samplers, inputs, integers


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stage", choices=("ps", "vs", "cs"))
    ap.add_argument("--sample", type=int)
    ap.add_argument("--seeds", default="1,2")
    ap.add_argument("--log", type=Path)
    ap.add_argument("--timeout", type=float, default=40)
    ap.add_argument("hashes", nargs="*")
    args = ap.parse_args()
    exe = build()
    names = args.hashes or sorted(p.stem for p in SHADERS.glob("*.dxbc"))
    if args.sample:
        random.Random(1).shuffle(names)
    valid = validate(names[:args.sample])
    jobs, files = [], []
    for name in names:
        data = (SHADERS / f"{name}.dxbc").read_bytes()
        stage, textures, samplers, inputs, integers = describe(data)
        if stage not in ("ps", "vs", "cs") or (args.stage and stage != args.stage):
            continue
        vertex = feed(inputs, integers) if stage != "cs" else "-"
        for part, code in enumerate(as_pixel_shaders(data) if stage == "vs" else [data]):
            path = OUT / (f"{name}.{part}.dxbc" if part else f"{name}.dxbc")
            path.write_bytes(limit_loops(code))
            files.append(path)
            jobs += [(path, stage, seed, f"{textures:x}", f"{samplers:x}", vertex) for seed in args.seeds.split(",")]
        if args.sample and len(jobs) >= args.sample * len(args.seeds.split(",")):
            break
    env = {**os.environ, "LP_NUM_THREADS": "1", "VK_DRIVER_FILES": "/usr/share/vulkan/icd.d/lvp_icd.json"}

    def run(job):
        path, stage, seed, textures, samplers, vertex = job
        try:
            r = subprocess.run([exe, path, seed, textures, samplers, vertex], capture_output=True,
                               text=True, timeout=args.timeout, env=env)
        except subprocess.TimeoutExpired:
            return job, "timeout"
        line = r.stdout.strip().splitlines()[-1] if r.stdout.strip() else ""
        return job, line or f"crashed {r.returncode} {r.stderr.strip()[-200:]}"

    counts, log = Counter(), open(args.log, "w") if args.log else None
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        for job, line in pool.map(run, jobs):
            word = line.split()[0]
            counts[(job[1], word)] += 1
            if log:
                print(job[0].stem, job[1], job[2], line, file=log, flush=True)
            elif word not in ("same", "close"):
                print(job[0].stem, job[1], job[2], line, flush=True)
    for path in files:
        path.unlink()
    for (stage, word), n in sorted(counts.items()):
        print(f"{stage} {word}: {n}")
    sys.exit(1 if not valid or any(w in ("DIFFERENT", "crashed") for _, w in counts) else 0)


if __name__ == "__main__":
    main()
