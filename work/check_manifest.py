"""Asserts recomplauncher.json is valid and that every settings key it names is read by app/settings.cpp's parser.
Run: python -I work/check_manifest.py"""
import json, re, sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
m = json.loads((root / "recomplauncher.json").read_text(encoding="utf-8"))
src = (root / "app" / "settings.cpp").read_text(encoding="utf-8")
parsed = set(re.findall(r'\bk == "([a-z0-9_]+)"', src))
fail = []
for need in ("name", "inputs", "start", "config", "exit_codes", "saves", "folders", "settings"):
    if need not in m:
        fail.append("missing top-level " + need)
game = m["inputs"][0]
if game["check"].get("iso9660") != "SLUS_200.98":
    fail.append("game check is not SLUS_200.98")
if "--no-update-check" not in m["start"]["args"]:
    fail.append("start args lack --no-update-check")
if "logs" not in m["folders"]:
    fail.append("folders.logs missing")
ids = set()
keys = set()
for s in m["settings"]:
    if s["id"] in ids:
        fail.append("duplicate setting id " + s["id"])
    ids.add(s["id"])
    for c in s["choices"]:
        keys.update(c["set"].keys())
    keys.update(s["defaults"].keys())
for k in sorted(keys):
    if k not in parsed:
        fail.append("settings key not in the parser: " + k)
# each default must be one of the choices of its setting
for s in m["settings"]:
    for dk, dv in s["defaults"].items():
        if not any(c["set"].get(dk) == dv for c in s["choices"]):
            fail.append("default %s=%s is not a choice" % (dk, dv))
# the default values must equal defaultSettings() in settings.h where it is a plain field (spot check by key)
# CLI flags: each new setting needs its flag in app/main.cpp
mainsrc = (root / "app" / "main.cpp").read_text(encoding="utf-8")
for key, flag in (("button_icons", "--button-icons"), ("battle_hud", "--battle-hud"), ("hd_pictures", "--hd-pictures"), ("hd_movies", "--hd-movies"), ("dithering", "--dithering")):
    if key in keys and '"' + flag + '"' not in mainsrc:
        fail.append("CLI flag missing in main.cpp: " + flag)
for o in m.get("prepare", {}).get("options", []):
    for a in o["args"]:
        if a.startswith("--") and '"' + a + '"' not in mainsrc:
            fail.append("prepare option flag missing in main.cpp: " + a)
print("settings:", len(m["settings"]), "keys:", len(keys), "parser keys:", len(parsed))
if fail:
    print("\n".join("FAIL: " + f for f in fail))
    sys.exit(1)
print("OK")
