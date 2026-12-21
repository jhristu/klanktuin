#!/usr/bin/env python3
"""Generate Klanktuin's offline arcade audio."""
import argparse
import array
from itertools import zip_longest
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import time
from urllib.error import HTTPError
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[1]
DEST = ROOT / "content/game_audio"
RATE = 22050
# Music is packed into its own flash partition above the bootloader's 16 MiB
# window, so it can keep the half-rate G.711 quality.
MUSIC_RATE = RATE // 2
EFFECTS = {
    "success": ("A cheerful ascending two-note wooden marimba and bell reward, "
                "crisp onset, warm and gentle, immediately recognizable. One isolated game cue.", .65),
    "miss": ("A soft descending two-note hollow wood bloop, playful and encouraging. "
             "One isolated short cartoon game cue, no harsh buzzer.", .5),
    "shot": ("A single quick basketball swoosh leaving the player's hands, with a soft rubber flick. "
             "Dry isolated cartoon game sound, immediate onset.", .5),
    "hoops_bonk": ("One basketball hitting a backboard hard: a playful, hollow cartoon bonk "
                   "with a crisp rubber smack and a short low resonance. Immediate impact, "
                   "quick decay, dry and isolated. No second bounce, voices, crowd or music.", .5),
    "airball": ("An American basketball crowd in the bleachers chanting the classic taunt "
                "'AIR-ball! AIR-ball!' in unison. Start with the voices right away. "
                "Two clear repetitions, stressing AIR high and drawing BALL out lower, "
                "with a steady rhythm. Close enough to understand every word. "
                "No announcer, music, whistles, clapping or ball sounds.", 1.8),
    "flap": ("A tiny bird's single quick wing flap, soft flutter and a bright airy tick. "
             "Dry isolated cartoon game sound, immediate onset, no chirping.", .5),
    "score": ("A single short bright glassy plink, like collecting one point in a cozy arcade game. "
              "Immediate onset, fast decay, no background.", .5),
    "bird_crash": ("A tiny cartoon bird's quick surprised descending squeak with a soft feather poof. "
                   "Playful, not loud, one isolated sound, no music.", .6),
    "marble_drop": ("One small glass marble dropping into a wooden hole, a quick hollow clack "
                    "and soft descending rattle. Dry isolated game cue.", .55),
    "race_go": ("A bright short ascending electronic 'go' chirp for a toy kart race. "
                "One isolated cue, no voice, engine or ambience.", .55),
    "race_lap": ("Raw outdoor field recording from the edge of a small kart track. A group in "
                 "the nearby bleachers reacts to a pass with a brief burst of lively, uneven "
                 "handclaps and a few soft, overlapping wordless cheers. The claps start and "
                 "stop at different times. Medium distance, open air, natural dynamics. "
                 "No chanting, screams, whistles, engines, music or dramatic effects.", 1.35),
}
RACE_MIXES = ("race_final_lap", "race_finish")
MUSIC = {
    "maze_loop": (
        "Original dreamy underwater exploration music for a 16-bit video game. Slow 64 BPM pulse, "
        "soft floating synth pads with warm suspended chords, a sparse glassy bell arpeggio with "
        "long watery stereo echoes, gentle filtered bass, and a barely audible brushed pulse. "
        "Peaceful, spacious and wistful, like sunlight through deep water. Keep the texture "
        "continuous and even, repeated four-bar phrase, no opening swell or ending.", 15000),
    "echo_loop": (
        "Original cozy electronic puzzle-game title loop, soft rounded analog plucks answering "
        "one another over a mellow chord bed, finger snaps and airy echoes, a calm midtempo "
        "groove. Sparse, playful and curious. Start straight in the groove, no ending.", 12000),
    "hoops_loop": (
        "Instrumental cozy garden arcade background loop, simple repeating four-bar groove, "
        "around 100 BPM, playful wooden marimba ostinato, mellow pizzicato bass and light brushed "
        "percussion. Steady dynamics, sparse arrangement, no lead solo, no dramatic changes, "
        "no intro or ending, same groove from first beat to last, no vocals.", 12000),
    "flappy_loop": (
        "Original breezy cartoon flying game loop, light bossa nova rhythm, staccato ukulele, "
        "small bouncy upright bass and soft shakers. An airy flute plays a simple playful answer "
        "phrase. Bright, relaxed and buoyant, steady groove with no intro, fills or ending.", 12000),
    "race_loop": (
        "Original upbeat 16-bit toy kart racing loop, tight bright chiptune arpeggios, "
        "warm syncopated synth bass and punchy but soft electronic drums. Easy-to-follow "
        "four-bar melody, around 124 BPM, kinetic and playful. Start immediately at full groove, "
        "steady level, no dramatic build, final hit, vocals or engine sounds.", 12000),
    "horse_loop": (
        "Original instrumental loop for a children's alpine horse jumping game. Lilting 6/8 "
        "at 96 dotted-quarter beats per minute, a light rolling canter. Warm acoustic guitar "
        "and plucked upright bass keep the stride, soft brushed percussion underneath. A sweet "
        "fiddle leaps up a fifth, floats for a beat and skips back down, answered by a mellow "
        "wooden flute. Sunny mountain meadow folk dance, playful and unhurried. Repeat an "
        "eight-bar phrase twice, start on the downbeat, steady dynamics, no intro, ending, "
        "fade, voices, hoof sounds or animal noises.", 20000),
}


ANNOUNCEMENTS = {
    "break_announcement": "Tijd voor een spelletje!",
    "announce_maze": "Knikkers!",
    "announce_echo": "Echo!",
    "announce_hoops": "Hoops!",
    "announce_flappy": "Flappy Bird!",
    "announce_grand_prix": "Grand Prix!",
    "announce_horse": "Galop!",
}


def generate(key, name):
    if name in MUSIC:
        endpoint = "music"
        prompt, duration = MUSIC[name]
        body = dict(prompt=prompt, music_length_ms=duration, model_id="music_v1", force_instrumental=True)
    elif name in ANNOUNCEMENTS:
        endpoint = "text-to-speech/SXBL9NbvTrjsJQYay2kT"  # Melanie
        body = dict(text=f"[excited] {ANNOUNCEMENTS[name]}", model_id="eleven_v3",
                    language_code="nl", voice_settings=dict(stability=.5))
    elif name == "race_announce":
        endpoint = "text-to-speech/JBFqnCBsd6RMkjVDRZzb"  # George
        body = dict(text="Final lap!", model_id="eleven_multilingual_v2",
                    voice_settings=dict(stability=.42, similarity_boost=.75, speed=1.06))
    else:
        endpoint = "sound-generation"
        prompt, duration = EFFECTS[name]
        body = dict(text=prompt, duration_seconds=duration, prompt_influence=.4)
        if name in ("hoops_bonk", "airball", "race_lap"):
            body["model_id"] = "eleven_text_to_sound_v3"
    request = Request(f"https://api.elevenlabs.io/v1/{endpoint}?output_format=mp3_44100_128",
                      data=json.dumps(body).encode(),
                      headers={"xi-api-key": key, "Content-Type": "application/json"})
    for delay in (5, 12, 25, None):
        try:
            with urlopen(request, timeout=180) as response:
                return response.read()
        except HTTPError as error:
            if error.code != 429 or delay is None:
                raise
            retry_after = error.headers.get("Retry-After", "")
            if retry_after.isdecimal() and int(retry_after) > delay:
                if int(retry_after) > 60:
                    raise
                delay = int(retry_after)
            error.close()
            print(f"{name}: ElevenLabs is rate limiting; retrying in {delay}s", flush=True)
            time.sleep(delay)


def convert(audio, name):
    music = name in MUSIC
    filters = "highpass=f=90"
    if not music:
        filters += ",silenceremove=start_periods=1:start_threshold=-42dB:start_silence=0.005"
    if name == "race_lap":
        filters += ",lowpass=f=5500,afade=t=in:d=0.035,afade=t=out:st=0.96:d=0.29"
    elif name in ANNOUNCEMENTS or name == "race_announce":
        filters += ",lowpass=f=5200"
    duration = {"airball": "1.8", "race_lap": "1.25", "race_announce": "1.35"}.get(
        name, "2.6" if name in ANNOUNCEMENTS else "20" if music else "0.65")
    output = subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-i", "pipe:0", "-af", filters,
         "-t", duration, "-ac", "1", "-ar", str(RATE),
         "-f", "s16le", "pipe:1"],
        input=audio, capture_output=True, check=True).stdout
    samples = array.array("h")
    samples.frombytes(output)
    if sys.byteorder != "little":
        samples.byteswap()
    if len(samples) < RATE * (3 if music else .03) or max(map(abs, samples)) < 100:
        raise ValueError(f"{name}: generated audio is too short or silent")

    if music:
        # Join the tail to the head; the last sample then leads into the first.
        overlap = RATE * 120 // 1000
        blended = array.array("h")
        for i in range(overlap):
            weight = (1 - math.cos(math.pi * i / (overlap - 1))) / 2
            blended.append(round(samples[-overlap + i] * (1 - weight) + samples[i] * weight))
        samples = samples[overlap:-overlap] + blended
    else:
        fade = min(RATE * 20 // 1000, len(samples) // 2)
        for i in range(fade):
            samples[-1 - i] = round(samples[-1 - i] * i / fade)
        for i in range(RATE * 3 // 1000):
            samples[i] = round(samples[i] * i / (RATE * 3 // 1000))

    peak = 5000 if music else 11500 if name == "race_lap" else 14500
    gain = peak / max(map(abs, samples))
    samples = array.array("h", (round(value * gain) for value in samples))
    if sys.byteorder != "little":
        samples.byteswap()
    pcm = samples.tobytes()
    return encode_loop(pcm) if music else pcm


def encode_loop(pcm):
    """Pack music to half-rate G.711 μ-law for the music flash partition."""
    return subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-f", "s16le", "-ar", str(RATE),
         "-ac", "1", "-i", "pipe:0", "-ar", str(MUSIC_RATE), "-c:a", "pcm_mulaw",
         "-f", "mulaw", "pipe:1"],
        input=pcm, capture_output=True, check=True).stdout


def race_mix(name):
    cheer = (DEST / "race_lap.pcm").read_bytes()
    if name == "race_final_lap":
        lead = (DEST / "race_announce.pcm").read_bytes()
        # Give the announcer a clear entrance after the crowd fades out.
        delay_bytes = len(cheer) + 2 * round(.12 * RATE)
        crowd_gain, lead_gain = .38, 1
    else:
        lead = (DEST / "success.pcm").read_bytes()
        delay_bytes = 2 * round(.22 * RATE)
        crowd_gain, lead_gain = .72, .75

    delayed = bytes(delay_bytes) + lead
    pairs = zip_longest(struct.iter_unpack("<h", cheer), struct.iter_unpack("<h", delayed),
                        fillvalue=(0,))
    samples = [round(crowd * crowd_gain + foreground * lead_gain)
               for (crowd,), (foreground,) in pairs]
    return struct.pack(f"<{len(samples)}h", *samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    names = [*EFFECTS, "race_announce", *ANNOUNCEMENTS, *RACE_MIXES, *MUSIC]
    parser.add_argument("--only", choices=names, action="append")
    parser.add_argument("--announcements", action="store_true", help="generate only the arcade intro voice clips")
    parser.add_argument("--force", action="store_true", help="regenerate existing clips")
    args = parser.parse_args()
    if args.announcements:
        if args.only:
            parser.error("--announcements and --only are mutually exclusive")
        args.only = ANNOUNCEMENTS
    targets = {name: DEST / (name + (".ulaw" if name in MUSIC else ".pcm"))
               for name in names if not args.only or name in args.only}
    pending = [(name, path) for name, path in targets.items()
               if args.force or not path.exists()]
    if not pending:
        return
    key = os.environ.get("ELEVENLABS_API_KEY")
    if not key and any(name not in RACE_MIXES for name, _ in pending):
        parser.error("ELEVENLABS_API_KEY is required to generate ElevenLabs clips")
    DEST.mkdir(parents=True, exist_ok=True)
    failures = []
    for name, path in pending:
        try:
            if name in RACE_MIXES:
                lead = "race_announce" if name == "race_final_lap" else "success"
                if "race_lap" in failures or lead in failures:
                    raise ValueError(f"{name}: required source clip generation failed")
                audio = race_mix(name)
            else:
                audio = convert(generate(key, name), name)
            temp = path.with_suffix(".tmp")
            temp.write_bytes(audio)
            temp.replace(path)
            bytes_per_second = MUSIC_RATE if name in MUSIC else 2 * RATE
            print(f"{name}: {len(audio) / bytes_per_second:.2f}s", flush=True)
        except HTTPError as error:
            message = error.read(1000).decode(errors="replace")
            if key:
                message = message.replace(key, "[redacted]")
            print(f"{name}: HTTP {error.code}: {message}", file=sys.stderr)
            failures.append(name)
        except (OSError, ValueError, subprocess.CalledProcessError) as error:
            print(f"{name}: {error}", file=sys.stderr)
            failures.append(name)
    if failures:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
