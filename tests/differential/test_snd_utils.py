"""Sound asset ids: no name, case folding, embedded terminators and the signed char passed to tolower."""

CASES = [{"symbol": "?SND_HashName@@YAIPEBD@Z", "ret": "int", "inputs": [
    [0], [b"\0"], [b"Gunshot\0"], [b"GUNSHOT\0"], [b"gunshot\0ignored\0"], [b"Stinger_01/End\0"], [b"A" * 1024 + b"\0"],
    *[[bytes([c, 0])] for c in range(1, 256)],
]}]

# The cutoff sits just above -96.32 dB.
CASES.append({"symbol": "?SND_dBToLinear@@YAMM@Z", "ret": "float",
              "inputs": [[("f", db)] for db in (-200, -120, -97, -96.32, -96.315, -96.313, -96.31,
                                                -96, -80, -30, -12, -6, -3, 0, 1, 3, 6, 12, 20)]})
