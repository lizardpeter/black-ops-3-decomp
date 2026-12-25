"""The table the enhanced console completes dvars from (enhanced/universal/dvar_names.inc): hash -> name."""
import re

from harness import ROOT

NAMES = {int(h, 16): name for h, name in
         re.findall(r'^\{(0x\w+), "([\w.]+)"\},$', (ROOT / "enhanced" / "universal" / "dvar_names.inc").read_text(), re.M)}


def dvar_hash(name):
    value = 0x4B9ACE2F
    for byte in name.lower().encode() + b"\0":
        value = ((value ^ byte) * 0x1000193) & 0xFFFFFFFF
    return value
