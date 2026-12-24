#!/usr/bin/env python3
"""Build and run tests/vulkan/test_choice.cpp: the choice between Direct3D and Vulkan (enhanced/gfx_vk/renderer_choice.cpp).
Needs g++ with its sanitizers and a Vulkan 1.3 driver (CI: Mesa's software driver); no game files.

    python3 tests/vulkan/test_choice.py [setting|choice|failures|nodriver|noloader]
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from run import HERE, OUT, ROOT, SOURCES  # noqa: E402

MODES = ("setting", "choice", "failures", "nodriver", "noloader")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    source, exe = ROOT / "enhanced" / "gfx_vk", OUT / "test_choice"
    subprocess.run(["g++", "-std=c++17", "-O1", "-g", "-Wall", "-Werror", "-fno-exceptions", "-fsanitize=address",
                    f"-I{ROOT / 'include'}", f"-I{source}", *[source / s for s in [*SOURCES, "renderer_choice.cpp"]],
                    HERE / "platform_host.cpp", HERE / "test_choice.cpp", "-ldl", "-pthread", "-o", exe], check=True)
    failed = False
    with tempfile.TemporaryDirectory(prefix="t7-choice-") as folder:
        for mode in sys.argv[1:] or MODES:
            # the leaks looked for are the ones of Vulkan objects; the drivers keep memory of their own
            env = {**os.environ, "ASAN_OPTIONS": "detect_leaks=0"}
            if mode == "nodriver":
                env |= {"VK_DRIVER_FILES": "/nonexistent.json", "VK_ICD_FILENAMES": "/nonexistent.json"}
            result = subprocess.run([exe, mode, Path(folder) / mode], capture_output=True, text=True, env=env, timeout=900)
            failed |= result.returncode != 0
            print(f"{'FAIL' if result.returncode else 'ok  '} {mode}{': ' + result.stdout if result.stdout else ''}", flush=True)
            if result.returncode:
                print(f"exit {result.returncode}\n" + "\n".join(result.stderr.splitlines()[-30:]))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
