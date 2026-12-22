"""Builds the release zip from the Release build folder (SOP section 6, docs/first-start-build-k1.md) and runs the content
check over it.

  python -I tools/package-release.py [--build-dir out/k1] [--out DIR] [--clang-dir DIR] [--resource-dir DIR]
      [--recomp-dir DIR] [--expected-dll FILE] [--plant FILE:NAME]

Ships only: kessen1.exe, the runtime DLLs, resources/ (shaders), compiler/ (what the player's PC needs to build the game
code from their disc: our recompiler and analyzer, clang and lld-link with LLVM's licence, clang's resource headers, the
runtime include tree, the guest support source, the committed function rows and jump tables, the overrides, and
manifest.txt with every compiler/ file's SHA-256), recomplauncher.json, LICENSE, THIRD_PARTY_NOTICES.md, README.md.
Never: game code (k1_game.dll or any DLL naming a k1Register* function), anything under game/, settings, saves, logs,
movies, textures, tools/, dev exes, .lib/.pdb/.map files.
The version comes from CMakeLists.txt (project VERSION). The zip name is the one the updater looks for.
--plant (test only) adds one more file to the inventory, to prove the guards refuse it; nothing is published then.
"""
import hashlib
import os
import re
import subprocess
import sys
import zipfile
from pathlib import Path

root = Path(__file__).resolve().parent.parent


def arg(name, default):
    return Path(sys.argv[sys.argv.index(name) + 1]) if name in sys.argv else default


rel = arg("--build-dir", root / "out" / "k1") / "Release"
out = arg("--out", root / "work" / "release")
# The compiler comes from the pinned official LLVM release: python -I tools/fetch-llvm.py (fills work/llvm).
clang_dir = arg("--clang-dir", root / "work" / "llvm" / "clang-dir")
resource_dir = arg("--resource-dir", root / "work" / "llvm" / "clang-res")
if not (clang_dir / "clang.exe").is_file() or not (resource_dir / "include").is_dir():
    sys.exit("no compiler to ship: run  python tools/fetch-llvm.py  first (or pass --clang-dir and --resource-dir)")
_FETCH = (root / "tools" / "fetch-llvm.py").read_text(encoding="utf-8")
for _n in ("clang.exe", "lld-link.exe"):
    _m = re.search(r'"%s": "([0-9a-f]{64})"' % re.escape(_n), _FETCH)
    _h = hashlib.sha256((clang_dir / _n).read_bytes()).hexdigest()
    if not _m or _m.group(1) != _h:
        sys.exit(f"{clang_dir / _n} is not the pinned official LLVM build (tools/fetch-llvm.py EXPECTED)")
# Our recompiler and analyzer: Kessen II's build of the same fork commit (read only; the files are identical to the ones
# Kessen II ships). The tool never writes there.
recomp_dir = arg("--recomp-dir", Path(r"D:\Kessen II\out\ps2recomp"))
runtime_inc = root / "external" / "PS2Recomp" / "ps2xRuntime" / "include"
guest_dir = root / "external" / "PS2Recomp" / "ps2xRuntime" / "guest"

version = re.search(r"project\(Kessen1PC VERSION ([0-9.]+)", (root / "CMakeLists.txt").read_text()).group(1)
cache = (rel.parent / "CMakeCache.txt")
if not cache.is_file():
    sys.exit(f"{rel.parent} is not a CMake build folder")
# A build type switches the runtime to /fp:fast (the fork's ReleaseMode.cmake): not the tested float behaviour.
if re.search(r"^CMAKE_BUILD_TYPE:[A-Z]+=.+$", cache.read_text(errors="replace"), re.M):
    sys.exit(f"{rel.parent} sets CMAKE_BUILD_TYPE (runtime built with /fp:fast): reconfigure with -U CMAKE_BUILD_TYPE")

files = [(rel / "kessen1.exe", "kessen1.exe")]
# Explicit inventory: the DLLs the build copied next to the exe (no links), and shader sources only under resources/.
ALLOWED_DLLS = set("""Iex-3_3 IlmThread-3_3 Imath-3_1 OpenEXR-3_3 OpenEXRCore-3_3 OpenEXRUtil-3_3 SDL2 avcodec-61 avdevice-61
avfilter-10 avformat-61 avutil-59 brotlicommon brotlidec brotlienc dxcompiler freetype harfbuzz jpeg62 jxl jxl_cms
jxl_threads libpng16 libsharpyuv libwebp libwebpdecoder libwebpdemux libwebpmux shaderc_shared swresample-5
swscale-8 z zlib1 zstd""".split())
RUNTIME_DLLS = sorted(p for p in rel.glob("*.dll") if not p.is_symlink())
unknown = [p.name for p in RUNTIME_DLLS if p.stem not in ALLOWED_DLLS]
if unknown:
    sys.exit(f"DLLs next to the exe that are not on the allowlist (add them here after checking their licence): {unknown}")
SHADER_EXT = {".h", ".fx", ".hlsl", ".glsl", ".txt", ".json", ".ini"}
files += [(p, p.name) for p in RUNTIME_DLLS]
# Microsoft's shader compiler (Windows SDK redistributable) beside the exe: under Proton/Wine (Steam Deck, Linux) the
# exe folder's copy is loaded before Wine's own d3dcompiler_47, which failed on Crimson Skies' shaders (black screen).
# kzgs and PCSX2's DX11 device call D3DCompile. Taken from the SDK's redist folder, never from System32.
_d3dc = sorted(Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")).glob(
    "Windows Kits/10/Redist/D3D/x64/d3dcompiler_47.dll"))
if not _d3dc:
    sys.exit("d3dcompiler_47.dll not found in the Windows SDK's Redist\\D3D\\x64 folder (install the Windows 10/11 SDK)")
files.append((_d3dc[0], "d3dcompiler_47.dll"))
for p in sorted((rel / "resources").rglob("*")):
    if p.is_symlink():
        sys.exit(f"refusing a link in resources: {p}")
    if p.is_file():
        if p.suffix.lower() not in SHADER_EXT:
            sys.exit(f"unexpected file in resources (not a shader/text file): {p}")
        files.append((p, "resources/" + p.relative_to(rel / "resources").as_posix()))
for _lp in sorted((root / "licenses").glob("*.txt")):
    files.append((_lp, "licenses/" + _lp.name))
for name in ("recomplauncher.json", "LICENSE", "THIRD_PARTY_NOTICES.md"):
    files.append((root / name, name))
# The repository's README says "not released yet"; the zip's own README is that text with the zip wording (the status
# block), so the repository stays truthful until a zip exists.
_readme = (root / "README.md").read_text(encoding="utf-8").replace("\r\n", "\n")
_m = re.search(r"> \*\*Status: (?:not released yet|released).*?\n\n(?=## Features)", _readme, re.S)
if not _m:
    sys.exit("README.md no longer has the status block this packager rewrites")
_zip_status = (
    "> **Status.** This zip contains no game code. The game's code is translated to native code on **your own PC,\n"
    "> from your own disc**, the first time you start it: the zip carries our recompiler and a compiler (Clang/LLD,\n"
    "> Apache-2.0 with LLVM exception; licence text in `compiler\\LLVM-LICENSE.txt`), and the program uses them with your\n"
    "> disc image. The source, and how to build everything yourself, is at https://github.com/nacholuver1/Kessen1-Recomp.\n\n")
_zip_readme = _readme[:_m.start()] + _zip_status + _readme[_m.end():]
out.mkdir(parents=True, exist_ok=True)
_readme_path = out / "README.zip.md"
_readme_path.write_text(_zip_readme, encoding="utf-8", newline="\n")
files.append((_readme_path, "README.md"))


def tree(src, dest, suffixes=None):
    """Every file under SRC (sorted, no links) as DEST/<relative path>."""
    got = []
    for p in sorted(src.rglob("*")):
        if p.is_symlink():
            sys.exit(f"refusing a link: {p}")
        if p.is_file():
            if suffixes and p.suffix.lower() not in suffixes:
                sys.exit(f"unexpected file {p} (allowed: {sorted(suffixes)})")
            got.append((p, dest + "/" + p.relative_to(src).as_posix()))
    if not got:
        sys.exit(f"nothing in {src}")
    return got


# compiler/: the player-side build's inputs (app/first_start_build.cpp reads exactly these paths).
compiler = [
    (recomp_dir / "ps2xRecomp" / "Release" / "ps2_recomp.exe", "compiler/ps2_recomp.exe"),
    (recomp_dir / "ps2xAnalyzer" / "Release" / "ps2_analyzer.exe", "compiler/ps2_analyzer.exe"),
    (clang_dir / "clang.exe", "compiler/clang.exe"),
    (clang_dir / "lld-link.exe", "compiler/lld-link.exe"),
    (clang_dir / "LLVM-LICENSE.txt", "compiler/LLVM-LICENSE.txt"),
    (root / "analysis" / "recomp_overrides.json", "compiler/recomp_overrides.json"),
]
compiler += tree(resource_dir / "include", "compiler/lib/clang/23/include", {".h", ".modulemap", ".inc", ".tcc", ""})
compiler += tree(runtime_inc, "compiler/include", {".h", ".hpp", ".inl"})
compiler += [(guest_dir / "ps2_guest_dll_support.cpp", "compiler/guest/ps2_guest_dll_support.cpp")]
compiler += tree(root / "analysis" / "rows", "compiler/rows", {".csv", ".json", ".toml"})
# The rows folder must be exactly the committed inventory, and every file must match the manifest's hash.
_rows = root / "analysis" / "rows"
_want = {"manifest.json", "resident.csv", "jumptables.toml", "jumptables_heuristic.toml"}
if {p.name for p in _rows.iterdir()} != _want:
    sys.exit(f"analysis/rows must hold exactly {sorted(_want)}")
import json as _json
def _nodup(pairs):
    if len({k for k, _ in pairs}) != len(pairs):
        sys.exit("analysis/rows/manifest.json has a duplicate key")
    return dict(pairs)
_m = _json.loads((_rows / "manifest.json").read_text(encoding="utf-8"), object_pairs_hook=_nodup)
if set(_m["rows_sha256"]) != _want - {"manifest.json"} or any(
        hashlib.sha256((_rows / k).read_bytes()).hexdigest() != v for k, v in _m["rows_sha256"].items()):
    sys.exit("analysis/rows does not match its manifest: run tools/make_rows_manifest.py")
files += compiler

if "--plant" in sys.argv:  # test only: prove the guards below refuse a file
    src, name = sys.argv[sys.argv.index("--plant") + 1].rsplit(":", 1)
    files.append((Path(src), name))

missing = [str(src) for src, _ in files if not src.is_file()]
if missing:
    sys.exit("missing: " + ", ".join(missing))
names = [n for _, n in files]
if len(set(n.lower() for n in names)) != len(names):
    sys.exit("two files would land on the same name in the zip")

# Guards: no game code and nothing from a game folder, whatever the build folder holds.
GAME_DLL = re.compile(r"^k1_game.*\.dll$", re.I)
for src, name in files:
    parts = name.lower().split("/")
    if "game" in parts[:-1] or parts[0] == "game":
        sys.exit(f"refusing {name}: a file under game/ (the player's built code, disc files and cards)")
    if GAME_DLL.match(parts[-1]):
        sys.exit(f"refusing {name}: game code is built on the player's PC, never shipped")
    if name.lower().endswith(".dll") and b"k1Register" in src.read_bytes():
        sys.exit(f"refusing {name}: it names a k1Register* function (game code)")

# The player exe links no game code (about 7 MB); an exe with the game code linked in is over 60 MB.
if (rel / "kessen1.exe").stat().st_size > 30 * 1024 * 1024:
    sys.exit("refusing kessen1.exe: over 30 MB, so it links game code")

# compiler/expected_dlls.txt: the SHA-256 of k1_game.dll as the developer tool builds it from these inputs with the
# SHIPPED compiler and headers (hash only, no game code), so every player's build checks it made the same bytes
# (logs\\build-game-code.log). Made by: python -I tools/k1_build_clang.py --dll --out work/clang-dll-pinned
# --clang-dir work/llvm/clang-dir --resource-dir work/llvm/clang-res --runtime-include external/PS2Recomp/ps2xRuntime/include.
# It must be newer than every generated file and than the committed rows.
expected_dll = arg("--expected-dll", root / "work" / "clang-dll-pinned" / "k1_game.dll")
if not expected_dll.is_file():
    sys.exit(f"{expected_dll} is missing: build the developer DLL with the shipped compiler first (see tools/package-release.py)")
newest = max(p.stat().st_mtime for p in [*(root / "generated").glob("*.cpp"), *(root / "analysis" / "rows").glob("*")])
if expected_dll.stat().st_mtime < newest:
    sys.exit(f"{expected_dll} is older than the generated code or the rows: rebuild it")
expected = "%s k1_game.dll\n" % hashlib.sha256(expected_dll.read_bytes()).hexdigest()
expected_src = out / "expected_dlls.txt"
out.mkdir(parents=True, exist_ok=True)
expected_src.write_text(expected, encoding="utf-8", newline="\n")
compiler.append((expected_src, "compiler/expected_dlls.txt"))
files.append((expected_src, "compiler/expected_dlls.txt"))

# compiler/manifest.txt: what the build checks before it starts and what built.txt is tied to.
manifest = "".join("%s %s\n" % (hashlib.sha256(src.read_bytes()).hexdigest(), name[len("compiler/"):])
                   for src, name in sorted(compiler, key=lambda f: f[1]))

out.mkdir(parents=True, exist_ok=True)
zip_path = out / f"Kessen1PC-{version}-Windows-x64.zip"
final_path = zip_path
zip_path = out / (final_path.name + ".candidate")   # published under the final name only after the check passes
if zip_path.exists():
    zip_path.unlink()
with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for src, name in files:
        z.write(src, name)
    z.writestr("compiler/manifest.txt", manifest)
print(f"{zip_path} ({zip_path.stat().st_size / 1e6:.1f} MB, {len(files) + 1} files)")

check = out / f"unpacked-{version}"
if check.exists():
    sys.exit(f"remove {check} first (the check never deletes a folder)")
with zipfile.ZipFile(zip_path) as z:
    z.extractall(check)
# Programs allowed through the content check's size and marker rules (it still requires an MZ header): our exe, the
# runtime DLLs and compiler tools above 5 MB, and our recompiler (it holds the code templates the check looks for).
big = [n for src, n in files if n.endswith((".exe", ".dll")) and (src.stat().st_size > 5 * 1024 * 1024 or n.endswith("ps2_recomp.exe"))]
print("allowed above 5 MB:", ", ".join(big))
cmd = [sys.executable, "-I", str(root / "tools" / "content_check.py")] + [x for n in big for x in ("--allow", n)] + [str(check)]
r = subprocess.run(cmd)
if r.returncode == 0 and "--plant" not in sys.argv:
    if final_path.exists():
        final_path.unlink()
    zip_path.rename(final_path)
    print(f"published {final_path}")
else:
    print(f"BLOCKED: kept as {zip_path}, not published")
sys.exit(r.returncode or ("--plant" in sys.argv))
