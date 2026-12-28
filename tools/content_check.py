#!/usr/bin/env python3
"""Content check: fails if game data or generated (recompiled) code is about to be committed or released.

  python -I tools/content_check.py --staged            files staged for commit (pre-commit hook)
  python -I tools/content_check.py --tracked           every file git tracks
  python -I tools/content_check.py <dir|file>...       a folder, e.g. an unpacked release
  --repo DIR    repository for --staged / --tracked (default: the one holding this script)
  --allow NAME  folder mode only: this Windows program (path inside the folder) is our own build

Exit 0 = clean, 1 = blocked, 2 = usage or git error. Fails closed: what cannot be read is blocked.
Adapted from Kessen II tools/content-check.sh. It recognises known shapes; it cannot prove a file is clean.
"""
import argparse
import hashlib
import json
import os
import re
import subprocess
import sys

MAX_BYTES = 5 * 1024 * 1024

# Our own pictures, allowed in git only at this exact path with these exact bytes (user-approved 2026-12-28).
OWN_PICTURES = {"docs/banner.png": "07fede554d1dfc4360ce7e7667af78ed9ab5e378f8cc184bc7d2caced934312f"}

GAME_EXT = set(("iso bin cue img mdf chd cso nrg elf irx erx bns cns ans pss m2v mp4 mcd mc2 ps2 psu vag adx tm2 "
                "kzm kzs sdf dat ico sys hd bd sq raw gs wav ogg mp3 png jpg jpeg bmp dds gif webp").split())
BUILD_EXT = {"exe", "dll", "lib", "obj", "o", "pdb"}
ARCHIVE_EXT = {"zip", "7z", "rar", "gz", "tar", "xz", "zst"}
NAMES = re.compile(r"(slus|sles|slpm|slps|scus|scps)_\d|linkdata|alldata|^(koeiads|kessound)(\.|$)|system\.cnf|baslus|beslus"
                   r"|k1_game|k1_switch_tables")
# Git mode only: folders that never hold anything to commit. analysis/ and work/ have the .gitignore exceptions.
FOLDERS = re.compile(r"(^|/)(game|generated|out|mc0|mc1|textures|movies|screenshots)/")
ANALYSIS_OK = {"analysis/recomp_overrides.json", "analysis/k1_extra_targets.txt"}
WORK_OK = re.compile(r"^work/([^/]+\.(ps1|sh|py|bat)|s44\.txt|b0/[^/]+\.bat)$")

# Function rows and jump tables the player-side build needs (analysis/rows/, shipped as compiler/rows/): addresses and names
# only, user-approved route 2026-12-21 (as Kessen II's rows, 2026-12-11). Every line must match its schema exactly.
ROWS_FILES = {"resident.csv", "jumptables.toml", "jumptables_heuristic.toml", "manifest.json"}
ROW_LINE = re.compile(rb"[A-Za-z0-9_.@]+,0x[0-9A-Fa-f]{8},0x[0-9A-Fa-f]{8},[0-9]+")
JT_LINES = [re.compile(x) for x in (rb"# K1 jump tables recovered by tools/k1_jumptables\.py \([A-Za-z0-9 :=,.-]{1,120}\)", rb"\[jump_tables\]",
            rb"\[\[jump_tables\.table\]\]", rb'address = "0x[0-9A-F]{8}"', rb"base_register = [0-9]+", rb"entries = \[", rb"\]",
            rb'  \{ index = [0-9]+, target = "0x[0-9A-F]{8}" \},')]


def _no_duplicates(pairs):
    d = dict(pairs)
    if len(d) != len(pairs):
        raise ValueError("duplicate key")
    return d


def check_rows(base, data):
    """Reason to block a file under analysis/rows or compiler/rows, or None when it is exactly a row-file shape."""
    lines = data.replace(b"\r\n", b"\n").split(b"\n")
    if lines and lines[-1] == b"":
        lines.pop()
    if base == "manifest.json":
        try:
            m = json.loads(data, object_pairs_hook=_no_duplicates)
        except ValueError:
            return "rows manifest is not JSON"
        ok = isinstance(m, dict) and set(m) == {"format", "game", "boot_elf_sha256", "rows_sha256"} and \
            type(m["format"]) is int and m["format"] == 1 and isinstance(m["game"], str) and \
            isinstance(m["boot_elf_sha256"], str) and isinstance(m["rows_sha256"], dict) and \
            all(isinstance(v, str) for v in m["rows_sha256"].values()) and \
            re.fullmatch(r"[A-Za-z0-9 ()-]{1,60}", m["game"]) and \
            set(m["rows_sha256"]) == ROWS_FILES - {"manifest.json"} and \
            re.fullmatch(r"[0-9a-f]{64}", str(m["boot_elf_sha256"])) and isinstance(m["rows_sha256"], dict) and \
            all(re.fullmatch(r"[0-9a-f]{64}", str(v)) and k in ROWS_FILES for k, v in m["rows_sha256"].items())
        return None if ok else "rows manifest has an unexpected shape"
    if base == "resident.csv":
        if not lines or lines[0] != b"Name,Start,End,Size" or not all(ROW_LINE.fullmatch(l) for l in lines[1:]):
            return "function-row file does not match the Name,Start,End,Size schema"
        return None
    if base in ("jumptables.toml", "jumptables_heuristic.toml"):
        if not all(any(r.fullmatch(l) for r in JT_LINES) for l in lines):
            return "jump-table file does not match the schema"
        return None
    return "unexpected file in rows"


# Patterns are assembled so that this script does not match itself.
MARKERS = [b"PS2_GUEST_" + b"FACADE", b"g_ps2Recompiled" + b"FunctionTable[", b"K1-GENERATED" + b"-CODE"]
GEN_INSN = re.compile(rb"^[ \t]*// 0x[0-9a-f]{5,8}" + rb": 0x[0-9a-f]{1,8} ", re.MULTILINE)
MAGIC = [(0, b"\x7fELF", "ELF executable"), (0x8001, b"CD001", "ISO 9660 disc image"),
         (0, b"\x00\x00\x01\xba", "MPEG/PSS movie"), (0, b"Sony PS2 Memory Card Format", "PS2 memory card"),
         (0, b"IECSsreV", "PS2 sound bank")]


def check(name, data, folder_mode, allow):
    """The reason to block this file, or None."""
    if not folder_mode and name in OWN_PICTURES and hashlib.sha256(data).hexdigest() == OWN_PICTURES[name]:
        return None
    path = name.replace("\\", "/").lower()
    base = path.rsplit("/", 1)[-1]
    ext = base.rsplit(".", 1)[-1] if "." in base else ""
    if re.search(r"(^|/)(analysis|compiler)/rows/", path) or path.startswith("rows/"):
        if base not in ROWS_FILES or "/" in path.split("rows/", 1)[1]:
            return "unexpected file in rows"
        why = check_rows(base, data)
        if why:
            return why
        if not data.isascii() or b"\0" in data:
            return "rows file is not plain ASCII text"
        # fall through: the size, marker and generated-code checks below apply to rows files too
    if NAMES.search(base):
        return "named like game data or generated code"
    if ext in GAME_EXT:
        return "game-data, image, audio or video file type"
    if not folder_mode:
        if FOLDERS.search(path):
            return "inside a game-data, generated or output folder"
        if path.startswith("analysis/") and path not in ANALYSIS_OK and not path.startswith("analysis/rows/"):
            return "analysis/ file not on the allowed list"
        if path.startswith("work/") and not WORK_OK.match(path):
            return "work/ file that is not a test or build script"
        if ext in BUILD_EXT or ext in ARCHIVE_EXT:
            return "compiled or archive file"
    for offset, magic, what in MAGIC:
        if data[offset:offset + len(magic)] == magic:
            return what
    if folder_mode and name.replace("\\", "/") in allow and data[:2] == b"MZ":
        return None
    if len(data) > MAX_BYTES:
        return "larger than 5 MB (%d bytes)" % len(data)
    # The runtime's own guest header defines the facade macro the generated code uses: it holds the marker, not game code.
    # The runtime's guest header holds the facade macro name and nothing else: only that marker is exempt.
    exempt = MARKERS[0] if (folder_mode and path == "compiler/include/ps2_guest_abi.h") else None
    if any(m in data for m in MARKERS if m != exempt):
        return "contains a generated-code marker"
    if GEN_INSN.search(data):
        return "looks like PS2Recomp generated code (per-instruction comments)"
    if not folder_mode and b"\0" in data:
        return "binary file"
    return None


def git(repo, *args, stdin=None):
    env = dict(os.environ, GIT_OPTIONAL_LOCKS="0")
    return subprocess.run(["git", "-C", repo] + list(args), input=stdin, stdout=subprocess.PIPE,
                          check=True, env=env).stdout


def git_files(repo, staged):
    """(name, bytes or None) for the tracked or staged files, read from git's index, not the working folder."""
    index = {}
    for entry in git(repo, "ls-files", "-s", "-z").split(b"\0"):
        if entry:
            meta, name = entry.split(b"\t", 1)
            mode, sha, _stage = meta.split()
            index[name] = (mode, sha)
    names = list(index)
    if staged:
        out = git(repo, "diff", "--cached", "--name-only", "-z", "--diff-filter=ACMRT")
        names = [n for n in out.split(b"\0") if n]
    names = [n for n in names if index.get(n, (b"",))[0] != b"160000"]   # a submodule pointer is not a file
    batch = git(repo, "cat-file", "--batch", stdin=b"".join(index[n][1] + b"\n" for n in names if n in index))
    pos = 0
    for n in names:
        text = n.decode("utf-8", "surrogateescape")
        if n not in index:
            yield text, None
            continue
        end = batch.index(b"\n", pos)
        header = batch[pos:end].split()
        pos = end + 1
        if len(header) != 3:
            yield text, None
            continue
        size = int(header[2])
        yield text, batch[pos:pos + size]
        pos += size + 1


def folder_files(roots):
    for root in roots:
        if os.path.isfile(root):
            parent = os.path.basename(os.path.dirname(os.path.abspath(root)))
            # a single rows file keeps its folder name, or check_rows() would never see it
            yield ("rows/" if parent.lower() == "rows" else "") + os.path.basename(root), root
            continue
        if not os.path.isdir(root):
            yield root, None
            continue
        def _fail(e):
            raise e  # an unreadable folder must not drop out of the check
        prefix = "rows/" if os.path.basename(os.path.abspath(root)).lower() == "rows" else ""
        for d, _dirs, files in os.walk(root, onerror=_fail):
            for sub in _dirs:
                if os.path.islink(os.path.join(d, sub)):
                    _fail(OSError("a linked folder is never scanned or shipped: " + os.path.join(d, sub)))
            for f in files:
                full = os.path.join(d, f)
                # scanning the rows folder itself keeps its name, or check_rows() would never see its files
                yield prefix + os.path.relpath(full, root).replace("\\", "/"), full


def read(path):
    """The whole file up to just past the size limit: enough for every check."""
    try:
        with open(path, "rb") as f:
            return f.read(MAX_BYTES + 1)
    except (OSError, TypeError):
        return None


def main():
    ap = argparse.ArgumentParser(description="Block game data and generated code.")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--staged", action="store_true")
    mode.add_argument("--tracked", action="store_true")
    ap.add_argument("--repo", default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument("--allow", action="append", default=[])
    ap.add_argument("paths", nargs="*")
    a = ap.parse_args()
    in_git = a.staged or a.tracked
    if in_git == bool(a.paths):
        ap.error("give --staged, --tracked or one or more paths")
    blocked = count = 0
    try:
        files = git_files(a.repo, a.staged) if in_git else ((n, read(p)) for n, p in folder_files(a.paths))
        for name, data in files:
            count += 1
            why = "could not be read" if data is None else check(name, data, not in_git, set(a.allow))
            if why:
                blocked += 1
                print("content-check: BLOCKED %s: %s" % (name, why), file=sys.stderr)
    except (OSError, subprocess.CalledProcessError, ValueError) as e:
        print("content-check: could not check: %s" % e, file=sys.stderr)
        return 2
    if blocked:
        print("content-check: refusing, %d of %d files. Game data and generated code must never be committed or "
              "released." % (blocked, count), file=sys.stderr)
        return 1
    print("content-check: clean (%d files)" % count)
    return 0


if __name__ == "__main__":
    sys.exit(main())
