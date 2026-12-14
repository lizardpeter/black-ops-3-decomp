"""Build and run tests/direct/demonware_datagram.cpp against the local service's datagram network, with the host C++
compiler (the service file has no Windows or CRT dependencies)."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    cxx = shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        sys.exit("no host C++ compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "datagram"
        subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-D__declspec(x)=",
                        str(ROOT / "tests/direct/demonware_datagram.cpp"),
                        str(ROOT / "enhanced/offline/demonware_datagram.cpp"), "-o", str(exe)], check=True)
        sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
