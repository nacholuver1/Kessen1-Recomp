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
import os
import re
import subprocess
import sys

MAX_BYTES = 5 * 1024 * 1024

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

# Patterns are assembled so that this script does not match itself.
MARKERS = [b"PS2_GUEST_" + b"FACADE", b"g_ps2Recompiled" + b"FunctionTable[", b"K1-GENERATED" + b"-CODE"]
GEN_INSN = re.compile(rb"^[ \t]*// 0x[0-9a-f]{5,8}" + rb": 0x[0-9a-f]{1,8} ", re.MULTILINE)
MAGIC = [(0, b"\x7fELF", "ELF executable"), (0x8001, b"CD001", "ISO 9660 disc image"),
         (0, b"\x00\x00\x01\xba", "MPEG/PSS movie"), (0, b"Sony PS2 Memory Card Format", "PS2 memory card"),
         (0, b"IECSsreV", "PS2 sound bank")]


def check(name, data, folder_mode, allow):
    """The reason to block this file, or None."""
    path = name.replace("\\", "/").lower()
    base = path.rsplit("/", 1)[-1]
    ext = base.rsplit(".", 1)[-1] if "." in base else ""
    if NAMES.search(base):
        return "named like game data or generated code"
    if ext in GAME_EXT:
        return "game-data, image, audio or video file type"
    if not folder_mode:
        if FOLDERS.search(path):
            return "inside a game-data, generated or output folder"
        if path.startswith("analysis/") and path not in ANALYSIS_OK:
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
    if any(m in data for m in MARKERS):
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
            yield os.path.basename(root), root
            continue
        if not os.path.isdir(root):
            yield root, None
            continue
        for d, _dirs, files in os.walk(root):
            for f in files:
                full = os.path.join(d, f)
                yield os.path.relpath(full, root).replace("\\", "/"), full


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
