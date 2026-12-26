"""Check each block address and its order. The block constructor itself returns its argument unchanged."""

CASES = [
    {"symbol": "?sub_142658B90@@YAPEAUsd_mix_pair_a@@PEAU1@@Z", "ret": "int64",
     "observe": {"sub_141D9C4E0": "q"}, "inputs": [[bytes(0x6250)], [b"\x5A" * 0x6250]]},
    {"symbol": "?sub_142658C00@@YAPEAUsd_mix_pair_b@@PEAU1@@Z", "ret": "int64",
     "observe": {"sub_141D9C4E0": "q"}, "inputs": [[bytes(0xA660)], [b"\x5A" * 0xA660]]},
]
