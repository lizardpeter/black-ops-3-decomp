"""Store blend commands. The original notify helper resets each affected node's notify index."""
from xanim_fixture import trees


def blend_time(seed):
    return ("f", (0.0, 0.1, 0.5, 1.0, 2.0)[seed % 5])


def clearing():
    return trees(lambda tree, i, seed: [tree, i, blend_time(seed), seed % 2], 24)


def knobs():
    return trees(lambda tree, i, seed: [tree, i, ("f", i / 7), blend_time(seed), seed % 2], 24)


CASES = [
    {"symbol": "?XAnimClearEmptyBlendNodes_Internal@@YAXPEAUXAnimTree@@I@Z", "ret": "void",
     "inputs": trees(lambda tree, i, seed: [tree, i])},
    {"symbol": "?XAnimClearGoalWeightInternal@@YAXPEAUXAnimTree@@IMH@Z", "ret": "void", "inputs": clearing()},
    {"symbol": "?XAnimClearTreeGoalWeightsInternal@@YAXPEAUXAnimTree@@IMH@Z", "ret": "void", "inputs": clearing()},
    {"symbol": "?XAnimClearTreeGoalWeightsStrict@@YAXPEAUXAnimTree@@HM@Z", "ret": "void",
     "inputs": trees(lambda tree, i, seed: [tree if seed % 7 else 0, i % 7, blend_time(seed)])},
    {"symbol": "?XAnimClearGoalWeightKnobInternal@@YAXPEAUXAnimTree@@IMM_N@Z", "ret": "void", "inputs": knobs()},
]
