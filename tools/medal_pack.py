#!/usr/bin/env python3
"""Makes a mod of your own medal icons from a folder of SVG or PNG files,
one per medal, named after the medal's key (docs/mod-assets.md lists them):

    python3 tools/medal_pack.py MY_SVGS DATA_FOLDER/mods/my_medals

Each SVG is drawn into a PNG (rsvg-convert, from librsvg) of --size pixels
on its longer side, its shape kept, and written to
<mod>/assets/medals/<key>.png; a PNG is copied as it is. A mod.toml is
written if the mod has none. The game fits each icon into its medal's
place, so any size works; 256 keeps them sharp on any screen.

Names are matched loosely: "Double Kill.svg", "double-kill.svg" and
"DOUBLE_KILL.svg" are all double_kill. A file that is no medal's name is
listed with the closest names, and left out. A medal you have no file for
keeps the game's own.

    python3 tools/medal_pack.py --keys     # the medals' keys and names
    python3 tools/medal_pack.py --docs     # docs/mod-assets.md's key list, made again
"""

import argparse
import difflib
import json
import re
import shutil
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from medal_assets import ASSETS, require_rsvg, rsvg_convert  # noqa: E402

DOCS = ROOT / "docs" / "mod-assets.md"
KEYS_START = "<!-- medal keys: tools/medal_pack.py --docs -->"
KEYS_END = "<!-- end of medal keys -->"


def medals() -> list:
    """medals.json's medals, in the atlas's order."""
    return json.loads((ASSETS / "medals.json").read_text(encoding="utf-8"))["medals"]


def medal_keys() -> list:
    return [medal["key"] for medal in medals()]


def key_for(stem: str, keys: list):
    """The medal key a file's name means, or None."""
    name = re.sub(r"[\s\-]+", "_", stem.strip().lower())
    return name if name in keys else None


def docs_table() -> str:
    lines = ["| Key | Medal | Earned for |", "| --- | --- | --- |"]
    lines += [f"| `{medal['key']}` | {medal['name']} | {medal['desc']} |" for medal in medals()]
    return "\n".join(lines)


def write_docs() -> int:
    text = DOCS.read_text(encoding="utf-8")
    start, end = text.index(KEYS_START) + len(KEYS_START), text.index(KEYS_END)
    DOCS.write_text(text[:start] + "\n\n" + docs_table() + "\n\n" + text[end:], encoding="utf-8")
    print(f"{DOCS.relative_to(ROOT)}: {len(medals())} medals")
    return 0


def pack(source: Path, mod: Path, size: int) -> int:
    keys = medal_keys()
    files = sorted(path for path in source.iterdir() if path.suffix.lower() in (".svg", ".png") and path.is_file())
    if not files:
        sys.exit(f"{source}: no .svg or .png files")
    if any(path.suffix.lower() == ".svg" for path in files):
        require_rsvg()
    out = mod / "assets" / "medals"
    out.mkdir(parents=True, exist_ok=True)
    done, skipped = {}, []
    with tempfile.TemporaryDirectory() as scratch:
        for path in files:
            key = key_for(path.stem, keys)
            if not key:
                close = difflib.get_close_matches(re.sub(r"[\s\-]+", "_", path.stem.lower()), keys, n=3)
                skipped.append(f"  {path.name}: not a medal's name" + (f" (did you mean {', '.join(close)}?)" if close else ""))
                continue
            if key in done:
                skipped.append(f"  {path.name}: {done[key]} is {key} already")
                continue
            target = out / f"{key}.png"
            if path.suffix.lower() == ".png":
                shutil.copyfile(path, target)
            else:
                drawn = Path(scratch) / f"{key}.png"
                try:
                    rsvg_convert(path, drawn, size, size, keep_aspect=True)
                except Exception as error:  # (a bad SVG: said, the rest made)
                    skipped.append(f"  {path.name}: rsvg-convert could not draw it ({error})")
                    continue
                shutil.copyfile(drawn, target)
            done[key] = path.name
    toml = mod / "mod.toml"
    if not toml.exists():
        toml.write_text(f'name = "{mod.name}"\ndescription = "Medal icons"\n', encoding="utf-8")
    print(f"{len(done)} of the {len(keys)} medals written to {out}")
    if skipped:
        print("left out:\n" + "\n".join(skipped))
    missing = [key for key in keys if key not in done]
    if missing and len(missing) < len(keys):
        print(f"{len(missing)} keep the game's own: {', '.join(missing)}")
    print("Start the game (or run mods_reload at the console) to see them.")
    return 0 if done else 1


def main() -> int:
    parser = argparse.ArgumentParser(description="A mod of your own medal icons from SVG or PNG files named by key.")
    parser.add_argument("source", nargs="?", type=Path, help="the folder of .svg or .png files, one per medal")
    parser.add_argument("mod", nargs="?", type=Path, help="the mod's folder: <data folder>/mods/<name>")
    parser.add_argument("--size", type=int, default=256, help="pixels on an SVG's longer side (default 256)")
    parser.add_argument("--keys", action="store_true", help="list the medals' keys and names")
    parser.add_argument("--docs", action="store_true", help="make docs/mod-assets.md's key list again")
    arguments = parser.parse_args()
    if arguments.keys:
        for medal in medals():
            print(f"{medal['key']:<24} {medal['name']}")
        return 0
    if arguments.docs:
        return write_docs()
    if not arguments.source or not arguments.mod:
        parser.error("give the folder of files and the mod's folder")
    if not arguments.source.is_dir():
        sys.exit(f"{arguments.source}: not a folder")
    if not 16 <= arguments.size <= 4096:
        sys.exit("--size: 16 to 4096")
    return pack(arguments.source, arguments.mod, arguments.size)


if __name__ == "__main__":
    sys.exit(main())
