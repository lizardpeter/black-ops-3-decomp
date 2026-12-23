#!/usr/bin/env python3
"""Build and run tests/vulkan/test_cache.cpp: the renderer's files on disk (enhanced/gfx_vk/disk_cache.cpp) with every kind of
damage, a full disk, another copy of the game, a kill in the middle of writing, other versions, and several threads at once.
Needs g++ with its sanitizers, no Vulkan driver and no game files.

    python3 tests/vulkan/test_cache.py [pack|file|places|threads|killed|pipelines|version]
"""
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SOURCE = ROOT / "enhanced" / "gfx_vk"
sys.path.insert(0, str(HERE))
import test_layer  # noqa: E402
from test_convert import OUT  # noqa: E402


def build(name, *flags, source=SOURCE):
    exe = OUT / name
    subprocess.run(["g++", "-std=c++17", "-g", "-O1", "-Wall", "-Werror", "-fno-exceptions", *flags, f"-I{source}",
                    f"-I{ROOT / 'include'}", f"-I{SOURCE}", HERE / "test_cache.cpp", HERE / "platform_host.cpp",
                    source / "spirv_pack.cpp", source / "dxbc_convert.cpp", source / "vk_api.cpp",
                    "-ldl", "-pthread", "-o", exe], check=True)
    return exe


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    only = sys.argv[1:]
    exe = build("test_cache", "-fsanitize=address,undefined", "-fno-sanitize-recover=all")
    test_layer.shaders()
    shaders = sorted(OUT.glob("layer_*.dxbc"))
    failed = False

    def run(what, program, mode, folder, *arguments):
        nonlocal failed
        began = time.time()
        # gcc's thread sanitizer doesn't start with the most random addresses newer kernels give
        fixed = ["setarch", "-R"] if "races" in what else []
        result = subprocess.run([*fixed, program, mode, folder, *arguments], capture_output=True, text=True, timeout=600)
        failed |= result.returncode != 0
        notes = result.stdout.strip()
        print(f"{'FAIL' if result.returncode else 'ok  '} {what}, {time.time() - began:.0f} s{': ' + notes if notes else ''}", flush=True)
        if result.returncode:
            lines = [line for line in result.stderr.splitlines() if not line.startswith("gfx_vk: ")]
            print(f"exit {result.returncode}\n" + "\n".join(lines[:40]))

    with tempfile.TemporaryDirectory(prefix="t7-cache-") as temporary:
        temporary = Path(temporary)
        for mode in ("pack", "file", "places", "threads", "killed", "pipelines"):
            if not only or mode in only:
                run(mode, exe, mode, temporary / mode, *(shaders if mode == "pack" else []))
        if not only or "threads" in only:
            run("threads, for races", build("test_cache_threads", "-fsanitize=thread"), "threads", temporary / "races")
        if not only or "version" in only:
            # the same program from a converter of the next version
            other = temporary / "other"
            shutil.copytree(SOURCE, other)
            header = (other / "dxbc_convert.h").read_text()
            changed = re.sub(r"(DXBC_CONVERTER_VERSION = )(\d+)", lambda m: m[1] + str(int(m[2]) + 1), header)
            assert changed != header
            (other / "dxbc_convert.h").write_text(changed)
            newer, folder = build("test_cache_newer", source=other), temporary / "version"
            run("written by this version", exe, "version", folder, "new")
            old = temporary / "old.bin"
            shutil.copy(folder / "vulkan_shaders.bin", old)
            run("read by this version", exe, "version", folder, "same")
            run("the next version makes its own", newer, "version", folder, "new")
            run("and so does this one again", exe, "version", folder, "new")
            run("old records behind a new header", newer, "tail", temporary / "tail", old)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
