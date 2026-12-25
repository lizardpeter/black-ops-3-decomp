"""P0104: a monitor without modes gets the desktop's (B0117), the gamma curve ends at 1 (B0116), and the game keeps its priority out
of the focus (B0119)."""
import struct

import syms
import test_r_cmdbuf as faithful
from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RCX, UC_X86_REG_RDX


def test_monitor_without_modes(env):
    for rate, want in ((144, 144), (1, 60), (0, 60), (None, 60)):
        def settings(mu):
            at = mu.reg_read(UC_X86_REG_R8)
            assert not mu.reg_read(UC_X86_REG_RCX) and mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF == 0xFFFFFFFF
            assert mu.mem_read(at + 36, 2) == b"\x9c\0"  # DEVMODEA's size
            mu.mem_write(at + 120, struct.pack("<I", rate or 0))
            return int(rate is not None)

        def setup(w):
            w.u32(syms.va("dx_desktopWidth"), 720)
            w.u32(syms.va("dx_desktopHeight"), 480)

        writes = env.call("?R_NoModes@@YAXI@Z", [1], "void", setup, {"user32.dll!EnumDisplaySettingsA": settings})[2]

        def read(at, form):  # what is left there, for what the call wrote
            return struct.unpack(form, b"".join(writes.get(at + i, b"\0") for i in range(struct.calcsize(form))))
        assert read(syms.va("dx_modeCount") + 4, "<I") == (1,)
        mode, = read(syms.va("dx_modes") + 8, "<Q")
        assert read(mode, "<7I") == (720, 480, want, 1, 28, 0, 0)
        counts, lists = (range(syms.va(name), syms.va(name) + size) for name, size in (("dx_modeCount", 32), ("dx_modes", 64)))
        assert sorted(at for at in writes if at in counts or at in lists) == [*counts[4:12], *lists[8:16]]  # noted by aligned eight bytes


def test_gamma_ends_at_one(env):
    for case, points in zip(faithful.gamma_inputs(), (None, 0, 1, 2, 7, 8, 9, 17, 255, 256, 1000, 1024, 1025)):
        curve = [c for c in env.call("?sub_141D46220@@YAXXZ", [], "void", case["setup"], {})[3] if c[0] == "gamma"]
        if points is None:
            assert not curve
            continue
        values = struct.unpack("<%df" % (3 * points), curve[0][1][24:])
        assert values[0::3] == values[1::3] == values[2::3]
        assert all(abs(v - i / max(points - 1, 1)) < 1e-6 for i, v in enumerate(values[::3]))
        if points > 1:
            assert values[0] == 0 and 1 - values[-1] < 1e-7


def test_priority_stays(env):
    for message in (7, 8):  # WM_SETFOCUS, WM_KILLFOCUS
        asked = []

        def priority(mu):
            asked.append(mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF)
            return 1
        fakes = {"KERNEL32.dll!SetPriorityClass": priority, "KERNEL32.dll!GetCurrentProcess": lambda mu: 0xFFFFFFFFFFFFFFFF}
        for original, want in ((False, []), (True, [0x20 if message == 7 else 0x40])):
            asked.clear()
            assert env.call("?sub_1423F3CE0@@YA_JPEAUHWND__@@I_K_J@Z", [0x1000, message, 0, 0], "int", fakes=fakes, original=original)[0] == 0
            assert asked == want, asked
