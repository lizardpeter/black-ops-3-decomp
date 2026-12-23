#!/usr/bin/env python3
"""Copy the pinned open-source libraries into external/, or check that external/ still is what upstream published.

    python3 tools/external/vendor.py            # copy every library (needs git and the network)
    python3 tools/external/vendor.py --check    # every file against external/manifest.tsv (no network)

external/manifest.tsv lists each copied file with its git blob id at the pinned upstream commit, so the check proves the
files are upstream's, unmodified. external/config/ holds the build configuration and is this repo's own.
"""
import csv
import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXTERNAL = ROOT / "external"
sys.path.insert(0, str(Path(__file__).resolve().parent))
from libraries import ENHANCED, LIBRARIES  # noqa: E402


def git(repo, *args):
    return subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True).stdout


def blob_id(path):
    data = path.read_bytes()
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def vendor():
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        for lib in LIBRARIES + ENHANCED:
            repo = Path(tmp) / lib["name"]
            subprocess.run(["git", "init", "-q", str(repo)], check=True)
            git(repo, "fetch", "-q", "--depth", "1", lib["url"], lib["commit"])
            out = EXTERNAL / lib["dir"]
            subprocess.run(["rm", "-rf", str(out)], check=True)
            keep = [f for f in lib["files"] if not f.startswith(":!")]
            drop = [":(exclude,glob)" + f[2:] for f in lib["files"] if f.startswith(":!")]
            # a directory or file name, or a glob that does not cross directories
            specs = [f if "*" not in f else ":(glob)" + f for f in keep] + drop
            git(repo, "read-tree", "FETCH_HEAD")
            entries = git(repo, "ls-files", "-s", "-z", "--", *specs).decode().split("\0")
            n = 0
            for entry in filter(None, entries):
                meta, name = entry.split("\t", 1)
                mode, blob, _ = meta.split()
                if mode not in ("100644", "100755"):
                    continue
                dest = out / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(git(repo, "cat-file", "blob", blob))
                dest.chmod(int(mode[-3:], 8))
                rows.append((f"{lib['dir']}/{name}", blob))
                n += 1
            print(f"{lib['name']} {lib['version']}: {n} files")
    with open(EXTERNAL / "manifest.tsv", "w", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(("path", "blob"))
        w.writerows(sorted(rows))


def check():
    with open(EXTERNAL / "manifest.tsv", newline="") as f:
        want = {r["path"]: r["blob"] for r in csv.DictReader(f, delimiter="\t")}
    have = {p.relative_to(EXTERNAL).as_posix() for lib in LIBRARIES + ENHANCED
            for p in (EXTERNAL / lib["dir"]).rglob("*") if p.is_file()}
    bad = [f"missing: {p}" for p in sorted(want.keys() - have)]
    bad += [f"not upstream's: {p}" for p in sorted(have - want.keys())]
    bad += [f"modified: {p}" for p in sorted(have & want.keys()) if blob_id(EXTERNAL / p) != want[p]]
    if bad:
        sys.exit("\n".join(bad))
    print(f"external/: {len(want)} files are upstream's, unmodified")


if __name__ == "__main__":
    check() if "--check" in sys.argv else vendor()
