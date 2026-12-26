"""P0109: quitting goes on only when the sound system's threads have ended (enhanced/sound/snd_quit.cpp, B0159)."""
import struct

from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

QUIT = "?SND_Shutdown@@YAXXZ"
MIXER, STREAMS, WAKE, GO_ON = 0x159804780, 0x159804790, 0x14D509790, 0x14D509780


def test_quit_waits_for_the_sound_threads(env):
    for mixer, streams in ((0x111, 0x222), (0, 0), (0x111, 0)):
        calls = []

        def note(name):
            return lambda mu: calls.append(name)

        def wait(mu):
            calls.append(("wait", mu.reg_read(UC_X86_REG_RCX)))
            assert 0 < mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF < 10000  # never for good
            return 0

        def wake(mu):
            going = struct.unpack("<I", bytes(mu.mem_read(GO_ON, 4)))[0]
            calls.append(("wake", mu.reg_read(UC_X86_REG_RCX), going))
            return 1

        def setup(w):
            w.u64(MIXER, mixer)
            w.u64(STREAMS, streams)
            w.u64(WAKE, 0x333)
            w.u32(GO_ON, 1)

        value, _, _, _ = env.call(QUIT, [], "void", setup, {
            "SND_ProcessCLQueue": note("client's queue"), "SND_QueueAdd": lambda mu: calls.append(("command", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF)),
            "SND_UpdateWait": note("run"), "KERNEL32.dll!WaitForSingleObject": wait, "KERNEL32.dll!SetEvent": wake})
        assert not isinstance(value, str), value
        want = ["client's queue", ("command", 0x2F), "run", ("wait", mixer), ("wake", 0x333, 0), ("wait", streams), "run"]
        assert calls == [c for c in want if c not in (("wait", 0),)], calls
