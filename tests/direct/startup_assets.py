#!/usr/bin/env python3
"""Original BO3 startup subset provenance test; does not download any binaries."""
import sys
import tempfile
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"tools/enhanced"))
from fetch_startup import load_manifest, DEFAULT_MANIFEST

items=load_manifest(DEFAULT_MANIFEST)
assert len(items)==51, len(items)
assert sum(x[2] for x in items)==1237670860
names={x[1] for x in items}
assert "zone/core_pre_gfx.ff" in names
assert "zone/core_frontend.ff" in names
assert "zone/core_ui.ff" in names
assert "zone/en_core_frontend.ff" in names
assert "localization_en.txt" in names
assert "zone/base.xpak" not in names
assert "zone/snd/all/core_ui.all.sabs" in names and "zone/snd/en/core_ui.en.sabl" in names
with tempfile.TemporaryDirectory() as root:
    bad=Path(root)/"bad.tsv"
    for name in ("bo3/DUMP/zone/../../malicious.ff", "bo3/DUMP/zone/base.xpak",
                 "wrong/place.ff", "bo3/DUMP/zone/snd/en/core_ui.all.sabs",
                 "bo3/DUMP/zone/snd/fr/core_ui.fr.sabs", "bo3/DUMP/zone/snd/en/../core_ui.en.sabs"):
        bad.write_text("key\tbytes\tetag\tsha256\n"+name+"\t4\t"+"0"*32+"\t"+"0"*64+"\n")
        try: load_manifest(bad)
        except ValueError: pass
        else: raise AssertionError("Unsafe/out-of-scope R2 startup key accepted: "+name)
print("PASS: 51 pinned BO3 original startup R2 objects (~1.15 GiB: fastfiles, xpaks, their sound banks), no base.xpak, no traversal")
