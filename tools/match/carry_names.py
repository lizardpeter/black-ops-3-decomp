#!/usr/bin/env python3
"""Carry a reference build's recorded names to a target build through the matcher's pairs.

    python3 tools/match/carry_names.py <target-build> [--write]

For every pair in analysis/<target>/match/functions.tsv whose reference function has a name in records/names.tsv
(e.g. the Steam build's BOIII names), writes a names.tsv row for the target function. The row keeps the trail:
method `<reference method>+match:<match method>`, confidence the lower of the two, and evidence naming the
reference function, how it was named and how it was matched.

A reference build with its own symbols (the PS4 ELFs' analysis/<ref>/pdb/functions.tsv) gives its names too, method
`<ref> symbols+match:<match method>`. Such a name is the original one, so it wins over a name carried from a
reference named only by identification (the Steam build's community names) for the same target function. A target function that already has a name in names.tsv from any
other method keeps it. Rows this tool wrote before for the target are replaced.

Without --write, prints the counts only.
"""
import csv
import math
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COLUMNS = ["build", "va", "kind", "symbol", "name", "source", "method", "confidence", "evidence"]
csv.field_size_limit(1 << 30)


def read_tsv(path):
    if not Path(path).exists():
        return []
    with open(path, newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def carried(row):
    return "+match:" in row["method"]


def main():
    target = sys.argv[1]
    write = "--write" in sys.argv
    path = ROOT / "records" / "names.tsv"
    names = read_tsv(path)
    pairs = read_tsv(ROOT / "analysis" / target / "match" / "functions.tsv")

    ref_name = {}
    for r in names:
        if r["kind"] == "function" and not r["name"].startswith("sub_"):
            ref_name[(r["build"], r["va"])] = r
    already = {r["va"] for r in names if r["build"] == target and not carried(r)}
    # a name an authored identification gives to another address in the target wins over a carried one: the
    # match behind the carried name is then wrong (e.g. callee propagation pairing a neighbour)
    authored_names = {r["name"] for r in names if r["build"] == target and not carried(r)}

    # names from reference builds' own symbol tables
    sym_refs = {p["ref_build"] for p in pairs}
    for ref in sym_refs:
        table = ROOT / "analysis" / ref / "pdb" / "functions.tsv"
        if not (ROOT / "analysis" / ref / "pdb" / "inputs.tsv").exists() or not table.exists():
            continue
        by_va = {}
        for r in read_tsv(table):
            by_va.setdefault(r["va"], []).append(r)
        for va, rs in by_va.items():
            plain = {r["name"] for r in rs}
            if len(plain) != 1:
                continue  # one body under several names (folded): no single name to carry
            r = rs[0]
            ref_name[(ref, va)] = {"symbol": "", "name": r["name"], "source": r["module_source"] or r["line_source"],
                                   "method": f"{ref} symbols", "confidence": "1.0"}

    # several references may pair the same target function: an original symbol beats an identification, then the
    # higher confidence, then the reference function closest in size. Two symbol builds differ in what they inline
    # (Release keeps CG_AddPlayerWeapon_ViewModel separate, Ship inlines it into CG_AddPlayerWeapon), and a string
    # then pairs the target with whichever function holds it; the one of similar size is the same function.
    sizes = {}

    def size(build, va):
        if build not in sizes:
            sizes[build] = {r["va"]: int(r["size"] or 0) for r in read_tsv(ROOT / "analysis" / build / "functions.tsv")}
        return sizes[build].get(va, 0)

    def closeness(p):
        a, b = size(target, p["target_va"]), size(p["ref_build"], p["ref_va"])
        return -abs(math.log(a / b)) if a and b else -99.0

    best = {}
    for p in pairs:
        n = ref_name.get((p["ref_build"], p["ref_va"]))
        if n is None:
            continue
        rank = (n["method"].endswith(" symbols"), float(p["confidence"] or 0), closeness(p))
        if p["target_va"] not in best or rank > best[p["target_va"]][0]:
            best[p["target_va"]] = (rank, p, n)
    disagree = sum(1 for p in pairs if p["target_va"] in best and ref_name.get((p["ref_build"], p["ref_va"]))
                   and ref_name[(p["ref_build"], p["ref_va"])]["name"] != best[p["target_va"]][2]["name"])
    if disagree:
        print(f"{target}: {disagree} pair(s) name a function differently from the name kept for it")

    rows, stats = [], Counter()
    for _, p, n in sorted(best.values(), key=lambda x: x[1]["target_va"]):
        if p["target_va"] in already:
            stats["target already named"] += 1
            continue
        if n["name"] in authored_names:
            stats["name given elsewhere by an authored identification"] += 1
            continue
        stats[p["method"]] += 1
        conf = min(float(n["confidence"] or 0), float(p["confidence"] or 0))
        rows.append({"build": target, "va": p["target_va"], "kind": "function", "symbol": n["symbol"],
                     "name": n["name"], "source": n["source"],
                     "method": f"{n['method']}+match:{p['method']}", "confidence": f"{conf:.2f}",
                     "evidence": f"matched to {p['ref_build']} {p['ref_va']} ({n['name']}, named by {n['method']}) "
                                 f"by {p['method']}: {p['evidence']}"})

    print(f"{target}: {len(rows)} names carried by match method {dict(stats)}")
    if not write:
        return
    kept = [r for r in names if not (r["build"] == target and carried(r))]
    with open(path, "w", newline="\n") as f:
        f.write("\t".join(COLUMNS) + "\n")
        for r in sorted(kept + rows, key=lambda r: (r["build"], r["va"], r["kind"])):
            f.write("\t".join(r.get(c, "") for c in COLUMNS) + "\n")
    print(f"wrote {len(rows)} rows to records/names.tsv ({len(kept)} other rows kept)")


if __name__ == "__main__":
    main()
