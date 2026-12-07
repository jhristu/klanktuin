#!/usr/bin/env python3
"""Audition a few ElevenLabs candidates for one problematic word.

Writes WAVs and an HTML page under build/audition-<word>/; never changes
content/. The current clip is included for comparison.
"""
import argparse
import json
import os
from pathlib import Path
import sys
import urllib.error
import wave

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import make_klanktuin_words as mk  # noqa: E402

MELANIE = "SXBL9NbvTrjsJQYay2kT"
LEONIE = "7kJ33vnB1HkX76L4U5km"


def candidates(word):
    return [
        ("current", None, None, None),
        ("melanie-plain-v4", MELANIE, "eleven_v4", word),
        ("melanie-ipa-v4", MELANIE, "eleven_v4", "/ˈœyl/"),
        ("melanie-plain-v3", MELANIE, "eleven_v3", word),
        ("melanie-turbo-v2.5", MELANIE, "eleven_turbo_v2_5", word),
        ("leonie-plain-v4", LEONIE, "eleven_v4", word),
        ("leonie-ipa-v4", LEONIE, "eleven_v4", "/ˈœyl/"),
    ]


def load_env(path):
    for line in path.read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        name, value = line.split("=", 1)
        name = name.strip().removeprefix("export ").strip()
        value = value.strip().strip("'\"")
        os.environ.setdefault(name, value)


def write_wav(samples, path, rate):
    if sys.byteorder != "little":
        samples.byteswap()
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(rate)
        out.writeframes(samples.tobytes())


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--env", type=Path)
    parser.add_argument("--word", default="uil")
    args = parser.parse_args()
    if args.env:
        load_env(args.env)
    key = os.environ.get("ELEVENLABS_API_KEY", "").strip()
    if not key:
        sys.exit("set ELEVENLABS_API_KEY or pass --env")
    manifest = json.loads((ROOT / "content/manifest.json").read_text())
    word = next(w for w in manifest["words"] if w["word"] == args.word)
    out = ROOT / "build" / f"audition-{args.word}"
    cache = out / "cache"
    cache.mkdir(parents=True, exist_ok=True)
    rows = []
    for name, voice, model, text in candidates(args.word):
        wav = out / f"{name}.wav"
        if voice is None:
            data = (ROOT / "content/audio" / word["audio"]).read_bytes()
            samples = __import__("array").array("h")
            samples.frombytes(data)
            write_wav(samples, wav, 16000)
            detail = f"current {word['audio']} (16 kHz PCM16)"
        else:
            payload = {"text": text, "model_id": model, "language_code": "nl",
                       "seed": 0, "voice_settings": mk.DEFAULT_VOICE_SETTINGS}
            mp3 = cache / f"{name}.mp3"
            if not mp3.exists():
                try:
                    mp3.write_bytes(mk.synthesize(args.word, voice, payload, key))
                except SystemExit as error:
                    print(f"{name}: {error}", file=sys.stderr)
                    continue
            write_wav(mk.decode(mp3), wav, mk.RATE)
            detail = f"{voice} · {model} · text {text!r}"
        rows.append((name, detail, wav.name))
        print(f"{wav}  ({detail})")
    html = ["""<!doctype html><meta charset="utf-8">
<title>Klanktuin word audition</title>
<style>
body{font:15px system-ui,sans-serif;margin:2rem;background:#0f2228;color:#fff7dd}
h1{font-size:1.3rem}table{border-collapse:collapse}
th,td{padding:.6rem 1rem;border-bottom:1px solid #2f4d52;text-align:left;vertical-align:middle}
th{color:#6fdbad}.detail{font-size:.8rem;opacity:.8}audio{width:260px;height:34px}
</style>""", f"<h1>{args.word}: choose the correct Dutch pronunciation</h1>",
            "<table><tr><th>candidate</th><th>sounds like</th><th>listen</th></tr>"]
    for name, detail, filename in rows:
        html.append(f"<tr><th>{name}</th><td class='detail'>{detail}</td>"
                    f"<td><audio controls preload='none' src='{filename}'></audio></td></tr>")
    html.append("</table><p>Tell me the candidate name; I’ll regenerate only this word.</p>")
    page = out / "index.html"
    page.write_text("\n".join(html))
    print(f"page: {page}")


if __name__ == "__main__":
    main()
