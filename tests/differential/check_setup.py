"""Check the differential harness's rollback without a game image. Run with python tests/differential/check_setup.py."""
import unittest

from harness import Machine, TLS_BLOCK


class SetupTest(unittest.TestCase):
    def test_overlapping_writes(self):
        m = Machine()
        code = TLS_BLOCK + 0x1000
        # mov byte ptr [rcx], 0x21; mov eax, [rcx]; ret; ud2
        m.mu.mem_write(code, b"\xc6\x01\x21\x8b\x01\xc3\x0f\x0b")
        initial = b"original"
        m.mu.mem_write(TLS_BLOCK, initial)

        def setup(w):
            w.write(TLS_BLOCK, b"abcdefgh")
            w.write(TLS_BLOCK + 1, b"1234")
            w.write(TLS_BLOCK + 1, b"XY")
            w.write(TLS_BLOCK + 2, b"Z")

        value, _, writes, _ = m.call(code, [TLS_BLOCK], setup=setup)
        self.assertEqual(value, int.from_bytes(b"!XZ3", "little"))
        self.assertEqual(b"".join(writes[TLS_BLOCK + i] for i in range(8)), b"!XZ34fgh")
        self.assertEqual(m.mu.mem_read(TLS_BLOCK, 8), initial)

        fault, _, _, _ = m.call(code + 6, [], setup=setup)
        self.assertTrue(fault.startswith("fault"))
        self.assertEqual(m.mu.mem_read(TLS_BLOCK, 8), initial)


if __name__ == "__main__":
    unittest.main()
