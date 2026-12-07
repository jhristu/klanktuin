#!/usr/bin/env python3
"""Audit that every Klanktuin word is configured as a Dutch ElevenLabs request.

The pronunciation manifest is the source of truth. If an upstream `word.log` is
provided, its exact API payloads are cross-checked too. A mismatch there is a
warning: the log records a past generation and may predate a deliberate rename
or text change.
"""
import argparse
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]


def load_words():
    manifest = json.loads((ROOT / "content/manifest.json").read_text())
    pronunciations = json.loads((ROOT / "content/pronunciations.json").read_text())
    return manifest, pronunciations


def parse_log(path):
    text = path.read_text()
    parts = re.split(r"^## w(\d+) (\S+)\s*$", text, flags=re.M)
    entries = []
    for i in range(1, len(parts), 3):
        match = re.search(r"--data '(\{.*?\})'", parts[i + 2], re.S)
        payload = json.loads(match.group(1)) if match else {}
        entries.append(dict(id=int(parts[i]), word=parts[i + 1], **payload))
    return entries


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--log", type=Path, help="word.log to cross-check")
    args = ap.parse_args()
    manifest, pronunciations = load_words()
    words = [w["word"] for w in manifest["words"]]
    fallback = {w["word"] for w in manifest["words"] if w.get("voice") == "letters"}
    errors = []
    if len(words) != len(set(words)):
        errors.append("duplicate words in manifest")
    missing = sorted(set(words) - set(pronunciations))
    extra = sorted(set(pronunciations) - set(words))
    if missing:
        errors.append(f"missing pronunciation entries: {missing}")
    if extra:
        errors.append(f"pronunciation entries without a manifest word: {extra}")
    for word, entry in pronunciations.items():
        if entry.get("language") != "nl":
            errors.append(f"{word}: language is {entry.get('language')!r}, expected 'nl'")
        if entry.get("model") != "eleven_v4":
            errors.append(f"{word}: model is {entry.get('model')!r}, expected 'eleven_v4'")
        if not entry.get("text"):
            errors.append(f"{word}: empty pronunciation text")
    print(f"pronunciations: {len(pronunciations)} entries, "
          f"{sum(e.get('language') == 'nl' for e in pronunciations.values())} with language=nl")
    if args.log:
        log = parse_log(args.log)
        print(f"generation log: {len(log)} requests, "
              f"{sum(e.get('language_code') == 'nl' for e in log)} with language_code=nl")
        for entry in log:
            if entry.get("language_code") != "nl":
                errors.append(f"log {entry['word']}: language_code {entry.get('language_code')!r}")
            if entry.get("model_id") != "eleven_v4":
                errors.append(f"log {entry['word']}: model_id {entry.get('model_id')!r}")
        by_word = {e["word"]: e for e in log}
        for word in sorted(set(words) & set(by_word)):
            recorded, configured = by_word[word], pronunciations[word]
            for field, logged, wanted in (("text", recorded.get("text"), configured.get("text")),
                                          ("seed", recorded.get("seed", 0), configured.get("seed", 0))):
                if logged != wanted:
                    print(f"warning: {word}: log {field}={logged!r}, manifest={wanted!r}")
        only_log = sorted(set(by_word) - set(words))
        only_manifest = sorted(set(words) - set(by_word) - fallback)
        if only_log:
            print(f"warning: in log but not manifest (renamed/removed?): {only_log}")
        if only_manifest:
            print(f"warning: in manifest but not log (new/renamed?): {only_manifest}")
    if errors:
        print("\n".join("ERROR: " + error for error in errors))
        return 1
    print("PASS: every word is configured for Dutch (nl) ElevenLabs generation")
    return 0


if __name__ == "__main__":
    sys.exit(main())
