"""A small C function compiled for Windows x64 and run in the emulator, to act as the exe's own caller of several
functions in one run (Machine.call clears memory between calls). Put it in place with Writer.code."""
import subprocess
import tempfile
from pathlib import Path

_built = {}


def build(source, function, limit=0x1000):
    """(position-independent code, offset of the function in it). The source has no globals and calls nothing by name."""
    if (source, function) not in _built:
        with tempfile.TemporaryDirectory() as tmp:
            src, obj, dll = (Path(tmp) / n for n in ("d.c", "d.obj", "d.dll"))
            src.write_text(source)
            subprocess.run(["clang", "--target=x86_64-pc-windows-msvc", "-O1", "-ffreestanding", "-fno-builtin",
                            "-fno-stack-protector", "-w", "-c", str(src), "-o", str(obj)], check=True)
            subprocess.run(["lld-link", "/dll", "/noentry", "/nodefaultlib", f"/export:{function}", f"/out:{dll}",
                            str(obj)], check=True)
            import pefile
            pe = pefile.PE(str(dll))
            text = next(s for s in pe.sections if s.Name.startswith(b".text"))
            code = text.get_data()[:text.Misc_VirtualSize]
            _built[source, function] = code, pe.DIRECTORY_ENTRY_EXPORT.symbols[0].address - text.VirtualAddress
    code, entry = _built[source, function]
    assert len(code) <= limit, len(code)
    return code, entry
