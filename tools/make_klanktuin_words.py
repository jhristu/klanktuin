#!/usr/bin/env python3
"""Synthesize Klanktuin's optional whole-word clips with ElevenLabs.

The 37 letter sounds stay human recordings. A whole-word clip plays when the
child taps a picture in LEES/BOUW; if a clip is missing, or a manifest entry sets
"voice": "letters", the game reads the word from its letter sounds instead.

Output is headerless 22050 Hz mono signed 16-bit little-endian PCM
(`content/audio/wNNN.pcm`), the same rate the firmware already outputs, so words
play without resampling. The flash-only build has room for the larger files;
the earlier package loader stored 16 kHz G.711 mu-law to stay under 4 MiB.

    export ELEVENLABS_API_KEY=...
    export ELEVENLABS_VOICE_ID=...       # a Dutch voice
    ./tools/make_klanktuin_words.py

The same names may be put in `.env` in the repository root, which is ignored by
git. The model defaults to eleven_v4 with language_code "nl"; override it with
 ELEVENLABS_MODEL_ID or --model. Each synthesized word has its own request in
 content/pronunciations.json. A word can be synthesized at the end of a natural
 Dutch sentence; clip_start_seconds and clip_end_seconds bound the desired
 word in the original recording.
The language must still be forced: models such as eleven_multilingual_v2 ignore
language_code and are rejected. ElevenLabs' MP3s are cached under
build/klanktuin_words so a rerun only pays for words that are new or changed. A
 word can be corrected in pronunciations.json by changing its text, model,
 language, seed or voice_settings. `--only WORD` re-synthesizes one word. The exact
curl command sent for every clip is written to content/word.log, so a correction
can be audited or reproduced. The cache path includes CACHE_VERSION and a digest
of the request; bump CACHE_VERSION when the request changes in a way the digest
does not capture, or pass --force. `--check` reports cache and output coverage
without spending anything.

Needs ffmpeg. The key is read from the environment and never written to disk.
Voice Library voices are not available to free-tier API keys; pick a voice your
plan allows or add credit. `--list-voices` needs the key's voices_read
permission. Check your ElevenLabs plan and voice terms before committing
generated clips to a public repository.
"""
import argparse
import array
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
CONTENT = ROOT / "content"
MANIFEST = CONTENT / "manifest.json"
PRONUNCIATIONS = CONTENT / "pronunciations.json"
AUDIO = CONTENT / "audio"
WORD_LOG = CONTENT / "word.log"

MODEL = "eleven_v4"
LANGUAGE = "nl"
LANGUAGE_MODELS = {
    "eleven_turbo_v2_5", "eleven_flash_v2_5",
    "eleven_v4", "eleven_v4_turbo", "eleven_v3",
}
ENDPOINT = "https://api.elevenlabs.io/v1/text-to-speech/{voice_id}"
VOICES_ENDPOINT = "https://api.elevenlabs.io/v1/voices"
CACHE = ROOT / "build" / "klanktuin_words"

# The default request. A word may override any of these in pronunciations.json.
DEFAULT_VOICE_SETTINGS = {
    "stability": 0.5,
    "similarity_boost": 0.75,
    "style": 0.0,
    "use_speaker_boost": True,
}

RATE = 22050
MAX_SAMPLES = 10 * RATE
BUDGET = 10_500_000
# Bump when the request changes but the voice, model and language in the cache
# path do not: a rerun must not reuse clips made with different settings.
CACHE_VERSION = 2


def load_env_file():
    path = ROOT / ".env"
    if not path.exists():
        return
    for line in path.read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        name, value = line.split("=", 1)
        name = name.strip()
        if name.startswith("export "):
            name = name[len("export "):].strip()
        value = value.strip().strip("'\"")
        if name and name not in os.environ:
            os.environ[name] = value


def load_manifest():
    try:
        data = json.loads(MANIFEST.read_text())
    except FileNotFoundError:
        sys.exit(f"{MANIFEST} is missing")
    except json.JSONDecodeError as error:
        sys.exit(f"{MANIFEST}: {error}")
    words = data.get("words")
    if not isinstance(words, list) or not words:
        sys.exit(f"{MANIFEST}: expected a non-empty words list")
    return words


def load_pronunciations():
    if not PRONUNCIATIONS.exists():
        return {}
    try:
        data = json.loads(PRONUNCIATIONS.read_text())
    except json.JSONDecodeError as error:
        sys.exit(f"{PRONUNCIATIONS}: {error}")
    if not isinstance(data, dict):
        sys.exit(f"{PRONUNCIATIONS}: expected an object keyed by word")
    return data


def clip_words(words):
    """Manifest entries that want a synthesized whole-word clip."""
    result = []
    for word in words:
        name = word.get("word")
        audio = word.get("audio")
        if not isinstance(name, str) or not name:
            sys.exit(f"{MANIFEST}: every word needs a non-empty word field")
        if not isinstance(audio, str) or Path(audio).name != audio:
            sys.exit(f"{MANIFEST}: {name!r} needs a basename audio field")
        if word.get("voice", "clip") == "clip":
            result.append(word)
    return result


def cache_dir(voice, model, language):
    tag = language or "auto"
    return CACHE / "elevenlabs" / f"{voice}-{model}-{tag}-v{CACHE_VERSION}"


def cache_path(voice, model, language, word):
    return cache_dir(voice, model, language) / f"w{int(word['id']):03d}.mp3"


def request_payload(word, override, default_model=MODEL, default_language=LANGUAGE):
    """The exact JSON body sent to ElevenLabs for one word."""
    if not isinstance(override, dict):
        sys.exit(f"{PRONUNCIATIONS}: the entry for {word!r} must be an object")
    text = override.get("text", word)
    model = override.get("model", default_model)
    language = override.get("language", default_language)
    payload = {"text": text, "model_id": model}
    if language:
        payload["language_code"] = language
    if "seed" in override:
        payload["seed"] = override["seed"]
    payload["voice_settings"] = override.get("voice_settings", DEFAULT_VOICE_SETTINGS)
    return payload


def request_digest(payload):
    body = json.dumps(payload, sort_keys=True, ensure_ascii=False)
    return hashlib.sha1(body.encode("utf-8")).hexdigest()[:12]


def list_voices(key):
    request = urllib.request.Request(
        VOICES_ENDPOINT,
        headers={"xi-api-key": key, "Accept": "application/json",
                 "User-Agent": "klanktuin"},
    )
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            payload = json.load(response)
    except urllib.error.HTTPError as error:
        body = error.read().decode("utf-8", "replace")[:300]
        hint = ""
        if error.code in (401, 403):
            if "missing_permissions" in body or "voices_read" in body:
                hint = " (enable voices_read on the API key, or use the dashboard)"
            else:
                hint = " (check ELEVENLABS_API_KEY)"
        sys.exit(f"cannot list ElevenLabs voices: HTTP {error.code}{hint}\n{body}")
    except urllib.error.URLError as error:
        sys.exit(f"cannot reach ElevenLabs: {error.reason}")
    voices = payload.get("voices", [])
    if not voices:
        print("the API returned no voices")
        return 0
    for voice in voices:
        labels = voice.get("labels") or {}
        language = labels.get("language", "")
        if not language:
            codes = {item.get("language") for item in voice.get("verified_languages", [])}
            language = ",".join(sorted(code for code in codes if code))
        print(f"{voice.get('voice_id', '')}  {voice.get('name', ''):24s} "
              f"{voice.get('category', ''):10s} {language}")
    return 0


def synthesize(word, voice, payload, key):
    body = json.dumps(payload, ensure_ascii=False).encode("utf-8")
    request = urllib.request.Request(
        ENDPOINT.format(voice_id=voice) + "?output_format=mp3_44100_128",
        data=body,
        headers={
            "xi-api-key": key,
            "Content-Type": "application/json",
            "Accept": "audio/mpeg",
            "User-Agent": "klanktuin",
        },
        method="POST",
    )
    for attempt in range(3):
        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                return response.read()
        except urllib.error.HTTPError as error:
            body = error.read().decode("utf-8", "replace")[:300]
            if error.code in (429, 500, 502, 503, 504) and attempt < 2:
                time.sleep(2 ** attempt)
                continue
            hint = ""
            if error.code in (401, 403):
                hint = " (check ELEVENLABS_API_KEY and its text_to_speech permission)"
            elif error.code == 402:
                hint = " (this voice is not available on the current ElevenLabs plan)"
            elif error.code == 422:
                hint = " (check ELEVENLABS_VOICE_ID and --model)"
            sys.exit(f"ElevenLabs TTS failed for {word!r}: HTTP {error.code}{hint}\n{body}")
        except urllib.error.URLError as error:
            sys.exit(f"cannot reach ElevenLabs TTS: {error.reason}")


def decode(path):
    if not shutil.which("ffmpeg"):
        sys.exit("ffmpeg is needed: brew install ffmpeg")
    raw = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", str(path), "-ar", str(RATE), "-ac", "1",
         "-f", "s16le", "-acodec", "pcm_s16le", "-"],
        check=True, capture_output=True).stdout
    samples = array.array("h")
    samples.frombytes(raw)
    if sys.byteorder != "little":
        samples.byteswap()
    return samples


def encode_pcm(samples, word, clip_start_seconds=0, clip_end_seconds=None):
    """Trim to the spoken word, normalize, and encode as 16-bit PCM."""
    if (not isinstance(clip_start_seconds, (int, float))
            or not 0 <= clip_start_seconds < len(samples) / RATE):
        raise ValueError(f"{word}: clip_start_seconds is outside the synthesized audio")
    if clip_end_seconds is not None:
        if (not isinstance(clip_end_seconds, (int, float))
                or not clip_start_seconds < clip_end_seconds <= len(samples) / RATE):
            raise ValueError(f"{word}: clip_end_seconds is outside the synthesized audio")
        samples = samples[round(clip_start_seconds * RATE):round(clip_end_seconds * RATE)]
        # Fade the final 15 ms to avoid a click when cutting mid-utterance.
        fade = min(len(samples), round(0.015 * RATE))
        for i in range(fade):
            samples[-1 - i] = round(samples[-1 - i] * i / fade)
    else:
        samples = samples[round(clip_start_seconds * RATE):]
    peak = max((abs(value) for value in samples), default=0)
    if peak == 0:
        raise ValueError(f"{word}: silent audio")
    # Keep low thresholds and a long tail: quiet final consonants such as the
    # /t/ in pet and the /s/ in haas disappear if the trim is too eager.
    start_threshold = max(30, int(peak * 0.001))
    end_threshold = max(120, int(peak * 0.01))
    try:
        first = next(i for i, value in enumerate(samples) if abs(value) > start_threshold)
        last = next(i for i in range(len(samples) - 1, -1, -1)
                    if abs(samples[i]) > end_threshold)
    except StopIteration:
        raise ValueError(f"{word}: silent audio") from None
    if last < first:
        last = first
    start = max(0, first - RATE // 20)                  # 50 ms before the first sound
    end = min(len(samples), last + RATE * 400 // 1000)  # 400 ms after the last
    samples = samples[start:end]
    peak = max(abs(value) for value in samples) or 1
    values = [max(-32768, min(32767, round(value * 30000 / peak))) for value in samples]
    if not 0 < len(values) <= MAX_SAMPLES:
        raise ValueError(f"{word}: {len(values)} samples is outside the 10 s limit")
    out = array.array("h", values)
    if sys.byteorder != "little":
        out.byteswap()
    return out.tobytes()


def curl_command(voice, payload):
    """The exact request as a copy-pasteable curl command."""
    url = ENDPOINT.format(voice_id=voice) + "?output_format=mp3_44100_128"
    body = json.dumps(payload, ensure_ascii=False)
    return "\n".join([
        "curl -sS -X POST " + shlex.quote(url) + " \\",
        '  -H "xi-api-key: $ELEVENLABS_API_KEY" \\',
        "  -H 'Content-Type: application/json' \\",
        "  -H 'Accept: audio/mpeg' \\",
        "  --data " + shlex.quote(body),
    ])


def write_word_log(voice, entries, partial):
    lines = [
        "# Klanktuin whole-word clips",
        "# Generated by tools/make_klanktuin_words.py.",
        "# One entry per synthesized clip, in manifest order. Each curl command is",
        "# the exact request sent to ElevenLabs; the API key is read from",
        "# ELEVENLABS_API_KEY and is never written here. The cache digest changes",
        "# with the payload.",
        "",
    ]
    if partial:
        lines += ["# Partial run (--limit/--only); this file lists only those words.", ""]
    for word, payload, path, digest in entries:
        lines += [
            f"## w{int(word['id']):03d} {word['word']}",
            f"# cache: {path.relative_to(ROOT)}",
            f"# request-sha1: {digest}",
            curl_command(voice, payload),
            "",
        ]
    WORD_LOG.write_text("\n".join(lines))


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true",
                        help="report which clips are cached, without synthesizing")
    parser.add_argument("--list-voices", action="store_true",
                        help="list the voices this API key can use, then exit")
    parser.add_argument("--force", action="store_true",
                        help="re-synthesize every clip")
    parser.add_argument("--only", action="append", default=[], metavar="WORD",
                        help="re-synthesize this word only; may be repeated")
    parser.add_argument("--voice-id", default=None,
                        help="ElevenLabs voice ID (default: $ELEVENLABS_VOICE_ID)")
    parser.add_argument("--model", default=None,
                        help=f"ElevenLabs model for words without an override (default: {MODEL})")
    parser.add_argument("--limit", type=int, default=None, metavar="N",
                        help="only build the first N clips (for trying a key)")
    parser.add_argument("--budget", type=int, default=BUDGET, metavar="BYTES",
                        help="warn when the clips exceed this many bytes")
    return parser.parse_args()


def main():
    args = parse_args()
    load_env_file()
    key = os.environ.get("ELEVENLABS_API_KEY", "").strip()
    if args.list_voices:
        if not key:
            sys.exit("set ELEVENLABS_API_KEY to list voices")
        return list_voices(key)
    all_words = load_manifest()
    words = clip_words(all_words)
    if not words:
        sys.exit("no manifest words use a synthesized clip")
    pronunciations = load_pronunciations()
    missing_pronunciations = [w["word"] for w in words if w["word"] not in pronunciations]
    if missing_pronunciations:
        sys.exit("missing pronunciation entries for: " + ", ".join(missing_pronunciations[:12])
                 + " (run tools/audit_pronunciations.py)")
    voice = (args.voice_id or os.environ.get("ELEVENLABS_VOICE_ID", "")).strip()
    if not re.fullmatch(r"[A-Za-z0-9_-]+", voice):
        sys.exit("set ELEVENLABS_VOICE_ID (or --voice-id) to a Dutch ElevenLabs voice ID")
    model = (args.model or os.environ.get("ELEVENLABS_MODEL_ID", MODEL)).strip()
    if not re.fullmatch(r"[A-Za-z0-9_.-]+", model):
        sys.exit("invalid ElevenLabs model ID")
    if model not in LANGUAGE_MODELS:
        sys.exit(f"{model} cannot be told which language to speak; use one of "
                 f"{', '.join(sorted(LANGUAGE_MODELS))} so Dutch is enforced")
    if args.limit is not None and args.limit < 1:
        sys.exit("--limit must be at least 1")
    clip_names = {word["word"] for word in words}
    unknown = [word for word in args.only if word not in clip_names]
    if unknown:
        sys.exit("--only words have no synthesized clip in the manifest: "
                 + ", ".join(unknown))
    only = set(args.only)
    total_words = len(words)
    if only:
        words = [word for word in words if word["word"] in only]
    if args.limit is not None:
        words = words[:args.limit]
    count = len(words)

    entries = []
    missing = []
    cached = 0
    for word in words:
        payload = request_payload(word["word"], pronunciations[word["word"]], model)
        path = cache_path(voice, payload["model_id"],
                          payload.get("language_code", ""), word)
        sidecar = path.with_suffix(".json")
        digest = request_digest(payload)
        stale = False
        if path.exists() and sidecar.exists():
            try:
                stale = json.loads(sidecar.read_text()).get("digest") != digest
            except (json.JSONDecodeError, OSError):
                stale = True
        elif path.exists():
            stale = True
        cache_ok = path.exists() and not stale
        output = AUDIO / word["audio"]
        fetch = args.force or word["word"] in only or not cache_ok
        need = fetch or not output.exists()
        entries.append((word, payload, path, sidecar, digest, fetch, need))
        cached += cache_ok
        if need:
            missing.append(word)

    if args.check:
        ready = sum(1 for word, _, _, _, _, _, need in entries
                    if not need)
        print(f"{cached}/{count} MP3s cached for {voice} ({model}); "
              f"{ready}/{count} clips ready in {AUDIO.relative_to(ROOT)}")
        if missing:
            print("missing or stale: " + ", ".join(
                f"{word['word']} ({word['audio']})" for word in missing[:12]))
            return 1
        return 0

    if any(fetch for _, _, _, _, _, fetch, _ in entries) and not key:
        sys.exit("set ELEVENLABS_API_KEY to synthesize the missing clips "
                 "(or run --check to see the cache)")

    AUDIO.mkdir(parents=True, exist_ok=True)
    log_entries = []
    total = 0
    for word, payload, path, sidecar, digest, fetch, need in entries:
        if fetch:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(synthesize(word["word"], voice, payload, key))
        sidecar.parent.mkdir(parents=True, exist_ok=True)
        sidecar.write_text(json.dumps({"digest": digest, "payload": payload}, indent=2) + "\n")
        samples = decode(path)
        config = pronunciations[word["word"]]
        data = encode_pcm(samples, word["word"], config.get("clip_start_seconds", 0),
                          config.get("clip_end_seconds"))
        (AUDIO / word["audio"]).write_bytes(data)
        total += len(data)
        log_entries.append((word, payload, path, digest))
        print(f"{word['audio']} {word['word']:8s} {len(data):5d} bytes"
              + ("  [synthesized]" if fetch else ""))

    write_word_log(voice, log_entries, partial=count != total_words)

    if args.limit is None and not only:
        keep = {word["audio"] for word in all_words}
        for old in AUDIO.glob("w[0-9][0-9][0-9].pcm*"):
            if old.name not in keep:
                old.unlink()

    print(f"wrote {count} word clips, {total} bytes ({total / 1000:.0f} kB)")
    if count == total_words and total > args.budget:
        print(f"warning: over the {args.budget / 1000:.0f} kB budget; the generated "
              "content may no longer fit in the factory app partition", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
