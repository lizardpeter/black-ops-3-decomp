#!/usr/bin/env python3
"""Build and run the tests of the enhanced build's Vulkan device layer (enhanced/gfx_vk) on this machine's Vulkan.

    python3 tests/vulkan/run.py [--no-validation]

Needs clang++, glslangValidator (for the tests' own GLSL shaders: the game's are converted from its DXBC, never
compiled from GLSL) and a Vulkan 1.3 driver; CI uses Mesa's software driver (lavapipe). The renderer sources are the
ones the game DLL is built from; only the operating-system file differs (tests/vulkan/platform_host.cpp).
Fails on a failed check or on any message from the Khronos validation layer, which must be installed unless
--no-validation is given.
"""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
OUT = ROOT / "build" / "vulkan-tests"
SOURCES = ["vk_api.cpp", "vk_device.cpp", "vk_resources.cpp", "vk_pipeline.cpp", "gfx_format.cpp", "gfx_device.cpp"]


def main():
    validation = "--no-validation" not in sys.argv
    OUT.mkdir(parents=True, exist_ok=True)
    for shader in sorted((HERE / "shaders").iterdir()):
        name = shader.name.replace(".", "_")
        subprocess.run(["glslangValidator", "-V", "--quiet", "--vn", name, "-o", OUT / f"{shader.name}.h", shader],
                       check=True)
    exe = OUT / "test_device"
    subprocess.run(["clang++", "-std=c++17", "-O1", "-g", "-Wall", "-Werror", "-fno-exceptions",
                    f"-I{ROOT / 'include'}", f"-I{ROOT / 'enhanced' / 'gfx_vk'}", f"-I{OUT}",
                    *[ROOT / "enhanced" / "gfx_vk" / s for s in SOURCES],
                    HERE / "platform_host.cpp", HERE / "test_device.cpp", "-ldl", "-o", exe], check=True)
    if validation:
        layers = subprocess.run(["vulkaninfo", "--summary"], capture_output=True, text=True).stdout
        if "VK_LAYER_KHRONOS_validation" not in layers:
            sys.exit("the Khronos validation layer is not installed (vulkan-validationlayers), or pass --no-validation")
    failed = False
    for mode in ("offscreen", "swapchain"):
        # with the check that work reading what other work wrote waits for it, which a software driver would not show
        env = {**os.environ, "VK_LAYER_ENABLES": "VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT"}
        r = subprocess.run([exe, mode], capture_output=True, text=True, env=env)
        out = r.stdout + r.stderr
        print(out.rstrip())
        messages = [l for l in out.splitlines() if "VUID" in l or "SYNC-HAZARD" in l or "Validation Error" in l or "Validation Warning" in l]
        if r.returncode or messages:
            failed = True
            print(f"FAILED {mode}: exit {r.returncode}, {len(messages)} validation message(s)")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
