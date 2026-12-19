"""Native CPU tests. Add --bench for timings, --sanitize for ASan + UBSan."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
cpu = root / "enhanced/cpu"
cc = [os.environ.get("CXX", "g++"), "-std=c++17", "-O3", "-ffp-contract=off",
      "-Wall", "-Wextra", "-Werror", "-I", str(cpu)]
if "--sanitize" in sys.argv:
    cc += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-fno-sanitize-recover=all"]

with tempfile.TemporaryDirectory() as tmp:
    for scalar in (False, True):
        flags = ["-DT7_CPU_SCALAR_ONLY"] if scalar else []
        objects = []
        for unit in ("pose", "visibility", "forces", "pose_avx2"):
            if unit == "pose_avx2" and scalar:
                continue
            obj = str(Path(tmp) / (unit + ".o"))
            isa = ["-mavx2"] if unit == "pose_avx2" else []
            subprocess.run(cc + flags + isa + ["-c", str(cpu / (unit + ".cpp")), "-o", obj], check=True)
            objects.append(obj)
        exe = str(Path(tmp) / "cpu_test")
        subprocess.run(cc + flags + objects + [str(root / "tests/cpu/math.cpp"), "-o", exe], check=True)
        subprocess.run([exe] + (["--bench"] if not scalar and "--bench" in sys.argv else []), check=True)
