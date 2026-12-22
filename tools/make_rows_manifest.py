#!/usr/bin/env python3
"""Writes analysis/rows/ (the committed analysis results the player-side game-code build needs) and its manifest.

  python -I tools/make_rows_manifest.py [--elf game/SLUS_200.98]

Copies the three developer-pipeline results (analysis/kessen1_ghidra.merged.csv, k1_jumptables.toml,
k1_jumptables_heuristic.toml) to analysis/rows/{resident.csv,jumptables.toml,jumptables_heuristic.toml} and writes
analysis/rows/manifest.json: the SHA-256 of the boot ELF these rows belong to and of each row file. The rows hold
addresses, sizes, SDK/Ghidra function names and jump-table target addresses only, no game bytes. tools/content_check.py
accepts exactly these shapes under analysis/rows/. Run it again after every pipeline run (tools/run-pipeline.sh).
"""
import hashlib, json, os, re, shutil, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = os.path.join(ROOT, "analysis")
R = os.path.join(A, "rows")
FILES = {"resident.csv": "kessen1_ghidra.merged.csv", "jumptables.toml": "k1_jumptables.toml",
         "jumptables_heuristic.toml": "k1_jumptables_heuristic.toml"}


def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest()


def main():
    elf = os.path.join(ROOT, "game", "SLUS_200.98")
    if "--elf" in sys.argv:
        elf = sys.argv[sys.argv.index("--elf") + 1]
    os.makedirs(R, exist_ok=True)
    for dst, src in FILES.items():
        shutil.copyfile(os.path.join(A, src), os.path.join(R, dst))
    m = {"format": 1, "game": "Kessen (USA) SLUS-20098", "boot_elf_sha256": sha(elf),
         "rows_sha256": {k: sha(os.path.join(R, k)) for k in sorted(FILES)}}
    with open(os.path.join(R, "manifest.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(m, f, indent=1)
        f.write("\n")
    print(json.dumps(m, indent=1))


if __name__ == "__main__":
    main()
