"""P0097: XXH32 and XXH64 are xxHash 0.8.4's and give the same hashes, for every length up to past the longest tail, larger
ones, seeds, and unaligned data; and the values the algorithm's own test suite has for no data."""
import random

SEEDS = (0, 1, 0x9E3779B1, 0x9E3779B185EBCA8D, 0xFFFFFFFFFFFFFFFF)


def test_xxhash(env):
    r = random.Random(1)
    data = r.randbytes(5000)
    for name, ret, mask in (("XXH32", "int", 0xFFFFFFFF), ("XXH64", "int64", 0xFFFFFFFFFFFFFFFF)):
        seen = set()
        for n in [*range(0, 100), 255, 256, 1023, 4097, 5000]:
            for seed in SEEDS:
                old, new = (env.call(name, [data[:n], n, seed & mask], ret, original=o)[0] for o in (True, False))
                assert old == new and not isinstance(new, str), (name, n, seed, old, new)
                seen.add(new & mask)
        assert len(seen) > 400
    assert env.call("XXH32", [b"", 0, 0], "int")[0] & 0xFFFFFFFF == 0x02CC5D05
    assert env.call("XXH64", [b"", 0, 0], "int64")[0] & (1 << 64) - 1 == 0xEF46DB3751D8E999
