"""PreToolUse guard for Claude Code in the Kessen I project (adapted from Kessen II's, 2026-12-19).

Reads the hook payload (JSON on stdin) and enforces the rules of CLAUDE.md that a tool call can show:
- blocks writes to E:\\ (failing drive), F:\\Backup... (the backup) and D:\\Kessen II (read-only for this project);
- blocks running a script that still has E: paths inside;
- blocks hand edits of generated code and of the runtime headers compiled into it, and `git commit --no-verify`;
- adds the launch and build rules to commands that start the game or a build.
A guard against accidents, not a security boundary: it reads command text and cannot follow variables.
Silent (exit 0, no output) for everything else. Run with: python -I tools/hooks/sop_guard.py
"""
import json
import os
import re
import sys


def out(decision=None, reason=None, context=None):
    hso = {"hookEventName": "PreToolUse"}
    if decision:
        hso["permissionDecision"] = decision
        hso["permissionDecisionReason"] = reason
    if context:
        hso["additionalContext"] = context
    print(json.dumps({"hookSpecificOutput": hso}))
    sys.exit(0)


def norm(path):
    """Lower case, forward slashes, Git Bash /e/ style turned into e:/, '..' resolved."""
    p = path.strip().strip("\"'").replace("\\", "/").lower()
    p = re.sub(r"^//\?/", "", p)
    p = re.sub(r"^(/cygdrive|/mnt)?/([def])(/|$)", r"\2:/", p)
    if re.match(r"^[a-z]:", p):
        drive, rest = p[:2], p[2:]
        p = drive + os.path.normpath("/" + rest.lstrip("/")).replace("\\", "/")
    return p


def protected(path, cwd=""):
    p = norm(path)
    if cwd and p and not re.match(r"^([a-z]:|/|\$|%|~|-)", p):
        p = norm(cwd.rstrip("\\/") + "/" + p)
    if p.startswith("e:"):
        return "E: is failing and must not be written (user, 2026-12-19)."
    if p.startswith("f:/backup"):
        return "F:\\Backup of E is the only good copy and is read-only. Copy from it, never into it."
    if p.startswith("d:/kessen ii"):
        return "D:\\Kessen II is read-only for this project: copy from it, never change it."
    return None


ABI_HEADERS = re.compile(r"ps2xruntime/include/")
GENERATED = re.compile(r"(^|/)k1proj/generated/|^generated/")

TOKEN = re.compile(r"\"[^\"]*\"|'[^']*'|>>?|[^\s\"'<>]+")
ANY_ARG = {"rm", "del", "rmdir", "rd", "mv", "move", "ren", "mkdir", "md", "touch", "tee", "truncate", "chmod",
           "remove-item", "ri", "move-item", "mi", "rename-item", "rni", "new-item", "ni", "set-content", "sc",
           "add-content", "ac", "out-file", "clear-content", "set-itemproperty", "export-csv"}
TO_LAST = {"cp", "copy", "copy-item", "cpi", "xcopy", "ln", "install", "rsync", "expand-archive", "compress-archive"}
GIT_WRITES = {"add", "commit", "checkout", "switch", "reset", "restore", "clean", "stash", "merge", "rebase", "pull",
              "apply", "am", "rm", "mv", "init", "gc", "config", "cherry-pick", "revert", "fetch"}


def write_targets(cmd, cwd):
    """The reason to deny a shell command that writes into a protected place, or None."""
    here = cwd
    for segment in re.split(r"&&|\|\||[;|\n&(){}]", cmd):
        toks = TOKEN.findall(segment)
        for i, t in enumerate(toks[:-1]):
            if t in (">", ">>"):
                why = protected(toks[i + 1], here)
                if why:
                    return why
        words = [t for t in toks if t not in (">", ">>")]
        while words and re.match(r"^\w+=", words[0]):
            words.pop(0)
        if not words:
            continue
        verb = norm(words[0]).rsplit("/", 1)[-1].removesuffix(".exe")
        args = words[1:]
        plain = [a for a in args if not re.match(r"^(-|/[a-z]{1,3}(:|$))", a, re.IGNORECASE)]
        targets = []
        if verb in ("cd", "pushd", "set-location", "sl") and plain:
            here = plain[-1].strip("\"'")
        elif verb in ANY_ARG:
            targets = plain or ["."]
        elif verb in TO_LAST:
            named = [args[i + 1] for i, a in enumerate(args[:-1]) if a.lower().startswith(("-dest", "-literaldest"))]
            targets = named or plain[-1:]
        elif verb == "robocopy":
            targets = plain[1:2] + (plain[:1] if re.search(r"/(move|mov)\b", segment, re.IGNORECASE) else [])
        elif verb == "sed" and any(a.startswith("-i") for a in args):
            targets = plain
        elif verb == "git":
            where, rest = here, list(args)
            while rest and rest[0] in ("-C", "-c"):
                if rest[0] == "-C" and len(rest) > 1:
                    where = rest[1].strip("\"'")
                rest = rest[2:]
            if rest and rest[0] in GIT_WRITES:
                targets = [where]
        elif verb == "cmake" and "--build" in args:
            targets = args[args.index("--build") + 1:][:1]
        elif verb == "cmake" and "-B" in args:
            targets = args[args.index("-B") + 1:][:1]
        for t in targets:
            why = protected(t, here)
            if why:
                return why
    return None


SCRIPT_RUN = re.compile(r"(?:^|[;&|(\n])\s*(?:(?:call|sh|bash|&|cmd\s+/+c|powershell(?:\.exe)?(?:\s+-\w+(?:\s+bypass)?)*?"
                        r"(?:\s+-file)?|python3?(?:\s+-\w)*)\s+)?[\"']?([^\s\"';&|]+\.(?:ps1|bat|cmd|sh|py))",
                        re.IGNORECASE)
E_PATH = re.compile(r"(?<![a-z0-9_])e:[\\/]", re.IGNORECASE)
OWN_TOOLS = ("sop_guard.py", "content_check.py")


def stale_script(cmd, cwd):
    """A script about to run that still has E: paths in it (the project was moved off E:)."""
    for m in SCRIPT_RUN.finditer(cmd):
        path = m.group(1)
        if path.lower().endswith(OWN_TOOLS):
            continue
        full = path if os.path.isabs(path) else os.path.join(cwd or ".", path)
        if protected(full) and norm(full).startswith("e:"):
            return path
        try:
            with open(full, encoding="utf-8", errors="ignore") as f:
                if E_PATH.search(f.read(200000)):
                    return path
        except OSError:
            pass
    return None


# Only at a command position, so notes and heredocs that merely mention a script do not trigger the reminder.
LAUNCH = re.compile(r"(^|[;&|(]\s*)(\S*=\S*\s+)*((sh|bash|&|Start-Process(\s+-FilePath)?|powershell[^;|&]*?-File)\s+)?"
                    r"[\"']?[^\s\"']*(kessen1\.exe|kessen2\.exe|pcsx2-qt(\.exe)?|(run|sfx|stripes|trace|hd|prehalve)"
                    r"[\w]*\.ps1)",
                    re.IGNORECASE | re.MULTILINE)
LAUNCH_RULES = (
    "SOP launch check (tools/hooks/sop_guard.py): this command starts the game or the emulator. "
    "(1) The user approved this kind of run and this many runs (or Auto Mode is running); otherwise ask first. "
    "(2) Tell the user whether to keep hands off the controller/keyboard and when they are free again. "
    "(3) Back up the memory card the run will use (mc0 beside the --elf; default "
    "out/k1/Release/game/disc/mc0) and put it back afterwards; check the script backs up that same folder."
)
BUILD = re.compile(r"cmake\s+--build|msbuild|k1_build_clang\.py", re.IGNORECASE)
LOW_PRIORITY = re.compile(r"start\s+(\"\"\s+)?/low|run_low\.bat|BelowNormal", re.IGNORECASE)


def main():
    try:
        payload = json.load(sys.stdin)
    except Exception:
        return  # never break a tool call on a malformed payload
    tool = payload.get("tool_name", "")
    tin = payload.get("tool_input", {}) or {}
    cwd = payload.get("cwd", "") or ""

    if tool in ("Edit", "Write", "MultiEdit", "NotebookEdit"):
        raw = tin.get("file_path", "") or tin.get("notebook_path", "")
        why = protected(raw, cwd)
        if why:
            out("deny", why)
        path = norm(raw)
        if ABI_HEADERS.search(path):
            out("deny", "CLAUDE.md: ps2xRuntime/include headers are compiled into all generated code (an ABI). Put "
                        "diagnostics in a .cpp. A real header change needs the user's OK and a clean full rebuild.")
        if GENERATED.search(path):
            out("deny", "CLAUDE.md hard rule: never hand-edit generated code. Fix the recompiler config, the runtime "
                        "or the override layer instead.")
        return

    if tool in ("Bash", "PowerShell"):
        cmd = tin.get("command", "") or ""
        why = write_targets(cmd, cwd)
        if why:
            out("deny", why)
        script = stale_script(cmd, cwd)
        if script:
            out("deny", "%s still has E: paths (or is on E:). Change them to the D: project first." % script)
        if re.search(r"(^|[;&|(]\s*)git(\s+-[cC]\s+\S+)*\s+commit\b[^\n`'\"]*--no-verify", cmd, re.MULTILINE):
            out("deny", "CLAUDE.md hard rule: never bypass the content-check hook with --no-verify.")
        notes = []
        if LAUNCH.search(cmd):
            notes.append(LAUNCH_RULES)
        if BUILD.search(cmd) and not LOW_PRIORITY.search(cmd):
            notes.append("SOP build check: while the user is at the PC, build at low priority on half the cores "
                         "(work/b0/run_low.bat). After the build, check the exe's time stamp.")
        if notes:
            out(context=" ".join(notes))


if __name__ == "__main__":
    main()
