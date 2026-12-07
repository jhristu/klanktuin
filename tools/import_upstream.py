#!/usr/bin/env python3
"""One-time, explicit import of drivers and Klanktuin content; never edits upstream."""
import argparse
import ast
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("source", type=Path)
    args = ap.parse_args()
    src = args.source.resolve()
    if (ROOT / "content/manifest.json").exists():
        ap.error("content already imported; refusing to overwrite local work")
    files = list((src / "components/board").rglob("*"))
    files += [src / f"components/engine/{p}" for p in
              ("gfx.cpp", "font5x7.cpp", "include/engine/gfx.h")]
    files += [src / "LICENSE"]
    hashes = {}
    for path in files:
        if not path.is_file():
            continue
        rel = path.relative_to(src)
        target = ROOT / ("LICENSE.upstream" if str(rel) == "LICENSE" else rel)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)
        hashes[str(rel)] = hashlib.sha256(path.read_bytes()).hexdigest()
    game = src / "games/klanktuin"
    for folder in ("pictures", "voices"):
        shutil.copytree(game / folder, ROOT / "content" / folder)
    audio = ROOT / "content/audio"
    audio.mkdir()
    for path in (game / "assets").iterdir():
        if path.suffix in (".pcm", ".pcm8"):
            shutil.copyfile(path, audio / path.name)
    shutil.copyfile(game / "README.md", ROOT / "content/PROVENANCE.md")
    shutil.copyfile(game / "pronunciations.json", ROOT / "content/pronunciations.json")
    # Read constants without executing any upstream generator.
    tree = ast.parse((src / "tools/make_klanktuin.py").read_text())
    constants = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and isinstance(node.targets[0], ast.Name):
            name = node.targets[0].id
            if name in ("SOUNDS", "PICTURES_ORDER"):
                constants[name] = ast.literal_eval(node.value)
    sounds = constants["SOUNDS"]
    letters = sounds + ["th", "eeu", "a", "u"]
    identifiers = ["S_" + s.upper() for s in sounds] + ["S_TH", "S_EEU", "S_A_LONG", "S_U_LONG"]
    source = (game / "klanktuin.c").read_text()
    picture_enum = re.search(r"enum \{ (P_FISH.*?)P_COUNT \};", source, re.S)
    pictures = re.findall(r"P_\w+", picture_enum[1])
    table = source.split("static const word_t WORDS[] = {", 1)[1].split("};", 1)[0]
    words = []
    for index, (length, picture, values) in enumerate(re.findall(r"\{(\d+),\s*(P_\w+),\s*\{([^}]+)\}\}", table)):
        tiles = [identifiers.index(v.strip()) for v in values.split(",")[:int(length)]]
        spelling = "".join(letters[t] for t in tiles)
        # ui is one Dutch digraph, not the separate u and i sounds.
        if spelling == "ui":
            tiles = [sounds.index("ui")]
        words.append(dict(id=index, word=spelling, picture=constants["PICTURES_ORDER"][pictures.index(picture)],
                          tiles=tiles, audio=f"w{index:03d}.pcm8"))
    manifest = dict(version=1, sounds=sounds, letters=letters,
                    tile_sounds=list(range(len(sounds))) + [sounds.index(s) for s in ("t", "ee", "aa", "uu")],
                    words=words)
    (ROOT / "content/manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    revision = subprocess.check_output(["git", "-C", str(src), "rev-parse", "HEAD"], text=True).strip()
    (ROOT / "UPSTREAM.json").write_text(json.dumps(dict(repository="https://github.com/PartiallyFrozen/tilt-a-tron",
        revision=revision, imported_file_sha256=hashes), indent=2) + "\n")
    print(f"Imported board/renderer and {len(words)} words. Build no longer depends on {src}.")


if __name__ == "__main__":
    main()
