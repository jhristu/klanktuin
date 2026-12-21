#!/usr/bin/env python3
"""Generate flash-native images, glyph masks, audio, and typed indexes."""
import argparse
import array
import hashlib
import json
import math
from pathlib import Path
import struct
import sys
import wave
import zlib
from PIL import Image, ImageDraw, ImageEnhance, ImageFont

ROOT = Path(__file__).resolve().parents[1]
LABEL_FONT = ROOT / "content/fonts/Nunito[wght].ttf"
PICKER = {"KNIKKERS": "maze", "ECHO": "echo", "HOOPS": "hoops", "FLAPPY BIRD": "flappy",
          "GRAND PRIX": "race", "SPRINGEN": "horse"}
LABELS = ["KLANKTUIN", "LUISTER", "LEES", "BOUW", "GELUID", "OPNIEUW",
          "KIES SPEL", "SLAPEN", "VERDER", "GELUID UIT", "GEEN GELUID", "PROBEER OPNIEUW", "LICHT",
          "SPEELTUIN", *PICKER, "SPEELPAUZE",
          "TIJD VOOR EEN", "SPELLETJE!"]


def label_font(size):
    font = ImageFont.truetype(str(LABEL_FONT), size)
    font.set_variation_by_axes([800])
    return font


def echo_pressed(dial, light):
    """Recess the pad within its original footprint and lower its face."""
    bounds = light.getbbox()
    face = dial.crop(bounds)
    note = light.crop(bounds)
    mask = note.getchannel("A")
    # Keep a little of the pad's color in the exposed well and on the lowered face.
    pressed = ImageEnhance.Brightness(face).enhance(0.38)
    cap = Image.composite(Image.blend(face, note, 0.26), face, mask)
    cap.putalpha(mask)
    width, height = cap.size
    cap = cap.resize((round(width * 0.90), round(height * 0.90)), Image.Resampling.NEAREST)
    pressed.paste(cap, ((width - cap.width) // 2, (height - cap.height) // 2 + 3), cap)
    pressed.putalpha(mask)
    overlay = Image.new("RGBA", dial.size)
    overlay.paste(pressed, bounds[:2])
    return overlay


def validate(m):
    if m["version"] != 1 or not 0 < len(m["words"]) < 65535:
        raise ValueError("unsupported manifest")
    if len(m["letters"]) != len(m["tile_sounds"]) or len(m["letters"]) > 255:
        raise ValueError("invalid tile table")
    if any(not 0 <= s < len(m["sounds"]) for s in m["tile_sounds"]):
        raise ValueError("invalid sound mapping")
    seen = set()
    for word in m["words"]:
        if word["id"] in seen or not 0 <= word["id"] < 65535:
            raise ValueError("duplicate/out of range word ID")
        seen.add(word["id"])
        tiles = word["tiles"]
        if not 1 <= len(tiles) <= 8 or any(not 0 <= t < len(m["letters"]) for t in tiles):
            raise ValueError(f"invalid tiles: {word}")
        if "".join(m["letters"][t] for t in tiles) != word["word"]:
            raise ValueError(f"spelling mismatch: {word['word']}")
        if word.get("voice", m.get("word_voice", "clip")) not in ("clip", "letters"):
            raise ValueError(f"invalid voice: {word}")
        for name in (word["picture"], word["audio"]):
            if Path(name).name != name:
                raise ValueError("asset names must be basenames")


def mask(text, size):
    # One fixed cap height per label class, then a tight crop. Text keeps the same
    # optical size regardless of string length.
    scale = 4
    font = label_font(size * scale)
    probe = Image.new("L", (1, 1))
    box = ImageDraw.Draw(probe).textbbox((0, 0), text, font=font)
    pad = 3
    result = Image.new("L", (box[2] - box[0] + 2 * pad, box[3] - box[1] + 2 * pad))
    ImageDraw.Draw(result).text((pad - box[0], pad - box[1]), text, font=font, fill=255)
    return result.resize((max(1, round(result.width / scale)),
                          max(1, round(result.height / scale))),
                         Image.Resampling.LANCZOS)


def icon_headphones(size=80):
    s, scale = size * 4, 4
    result = Image.new("L", (s, s))
    draw = ImageDraw.Draw(result)
    draw.arc([int(s * .16), int(s * .14), int(s * .84), int(s * .78)],
             180, 360, fill=255, width=int(s * .085))
    for x0 in (.14, .71):
        draw.rounded_rectangle([int(s * x0), int(s * .46), int(s * (x0 + .15)), int(s * .76)],
                               radius=int(s * .055), fill=255)
    return result.resize((size, size), Image.Resampling.LANCZOS)


def icon_book(size=80):
    s, scale = size * 4, 4
    result = Image.new("L", (s, s))
    draw = ImageDraw.Draw(result)
    gap = s * .035
    draw.polygon([(s * .12, s * .26), (s * .47, s * .33),
                  (s * .47 - gap, s * .80), (s * .12, s * .72)], fill=255)
    draw.polygon([(s * .88, s * .26), (s * .53, s * .33),
                  (s * .53 + gap, s * .80), (s * .88, s * .72)], fill=255)
    for k in range(3):
        y = int(s * (.42 + k * .11))
        draw.line([int(s * .18), y, int(s * .41), y + int(s * .015)],
                  fill=0, width=int(s * .03))
        draw.line([int(s * .59), y + int(s * .015), int(s * .82), y],
                  fill=0, width=int(s * .03))
    return result.resize((size, size), Image.Resampling.LANCZOS)


def icon_blocks(size=80):
    s, scale = size * 4, 4
    result = Image.new("L", (s, s))
    draw = ImageDraw.Draw(result)

    def block(cx, cy):
        draw.rounded_rectangle([int(s * (cx - .13)), int(s * (cy - .11)),
                                int(s * (cx + .13)), int(s * (cy + .11))],
                               radius=int(s * .045), fill=255)
    block(.5, .30)
    block(.29, .68)
    block(.71, .68)
    return result.resize((size, size), Image.Resampling.LANCZOS)


def letter_mask(text, size, baseline=True):
    """Rasterise a glyph at the shared reading size.

    baseline=True keeps the reading row on a common baseline/x-height;
    baseline=False centres each glyph's own ink for single-letter tiles.
    """
    scale = 3
    result = Image.new("L", (size * scale, size * scale))
    draw = ImageDraw.Draw(result)
    for height in range(size * scale * 2, 1, -1):
        font = ImageFont.load_default(size=height)
        reference = draw.textbbox((0, 0), "bgjp", font=font)
        box = draw.textbbox((0, 0), text, font=font)
        if (reference[3] - reference[1] <= (size - 8) * scale and
                box[2] - box[0] <= (size - 6) * scale):
            break
    anchor = reference if baseline else box
    x = (size * scale - box[2] + box[0]) / 2 - box[0]
    y = (size * scale - anchor[3] + anchor[1]) / 2 - anchor[1]
    draw.text((x, y), text, font=font, fill=255)
    return result.resize((size, size), Image.Resampling.LANCZOS)


def validate_pronunciations(m):
    """Every word must be documented as a Dutch ElevenLabs request."""
    pronunciations = json.loads((ROOT / "content/pronunciations.json").read_text())
    words = {word["word"] for word in m["words"]}
    missing = sorted(words - set(pronunciations))
    extra = sorted(set(pronunciations) - words)
    if missing or extra:
        raise ValueError(f"pronunciation entries: missing={missing}, extra={extra}")
    for word, entry in pronunciations.items():
        if entry.get("language") != "nl":
            raise ValueError(f"{word}: expected language nl, got {entry.get('language')!r}")
        if entry.get("model") != "eleven_v4":
            raise ValueError(f"{word}: expected model eleven_v4, got {entry.get('model')!r}")
        if not entry.get("text"):
            raise ValueError(f"{word}: empty pronunciation text")
    return pronunciations


OUTPUT_RATE = 22050  # main/audio_decode.h OutputRate


def word_clip_format(path):
    """Words are either legacy 16 kHz mu-law or native 22.05 kHz PCM16."""
    return (16000, "Mulaw") if path.suffix == ".pcm8" else (OUTPUT_RATE, "Pcm16")


def mulaw(value):
    value = (~value) & 0xFF
    sample = (((value & 15) << 3) + 132) << ((value >> 4) & 7)
    return 132 - sample if value & 128 else sample - 132


def _divide(value, divisor):
    # Match C++ integer division (truncate toward zero), not Python floor.
    return value // divisor if value >= 0 else -((-value) // divisor)


def decode_samples(data, rate, encoding):
    """Decode a packed clip to 22050 Hz mono, as the firmware does."""
    if encoding == "Mulaw":
        source = [mulaw(byte) for byte in data]
    else:
        source = list(struct.unpack("<" + "h" * (len(data) // 2), data))
    count = (len(source) * OUTPUT_RATE + rate - 1) // rate
    result = array.array("h")
    for index in range(count):
        position = index * rate
        first = min(position // OUTPUT_RATE, len(source) - 1)
        fraction = position % OUTPUT_RATE
        second = min(first + 1, len(source) - 1)
        result.append(_divide(source[first] * (OUTPUT_RATE - fraction) +
                              source[second] * fraction, OUTPUT_RATE))
    return result


def word_samples(word, m, sound_cache):
    """The audible word plan the model builds, at the output rate."""
    if word.get("voice", m.get("word_voice", "clip")) == "clip":
        path = ROOT / "content/audio" / word["audio"]
        if path.exists():
            return decode_samples(path.read_bytes(), *word_clip_format(path))
    result = array.array("h")
    for index, tile in enumerate(word["tiles"]):
        if index:
            result.extend(array.array("h", [0]) * (OUTPUT_RATE * 140 // 1000))
        sound = m["sounds"][m["tile_sounds"][tile]]
        if sound not in sound_cache:
            sound_cache[sound] = decode_samples(
                (ROOT / "content/audio" / (sound + ".pcm")).read_bytes(),
                OUTPUT_RATE, "Pcm16")
        result.extend(sound_cache[sound])
    return result


def write_review_wavs(out, m):
    """Write one reviewable WAV per word, mirroring device playback exactly."""
    directory = out / "wav"
    directory.mkdir(parents=True, exist_ok=True)
    sound_cache = {}
    for word in m["words"]:
        samples = word_samples(word, m, sound_cache)
        if sys.byteorder != "little":
            samples.byteswap()
        path = directory / f"w{word['id']:03d}-{word['word']}.wav"
        with wave.open(str(path), "wb") as wav:
            wav.setnchannels(1)
            wav.setsampwidth(2)
            wav.setframerate(OUTPUT_RATE)
            wav.writeframes(samples.tobytes())
    for old in directory.glob("w*.wav"):
        if not any(old.name == f"w{w['id']:03d}-{w['word']}.wav" for w in m["words"]):
            old.unlink()
    print(f"review WAVs: {directory}")


def build(out, review_wavs=False):
    from springen import horse_frames, hurdle, hay, logs, water, star, landscape
    m = json.loads((ROOT / "content/manifest.json").read_text())
    validate(m)
    validate_pronunciations(m)
    out.mkdir(parents=True, exist_ok=True)
    blob = bytearray()
    music_blob = bytearray()
    def pack(store, data):
        store.extend(b"\0" * (-len(store) % 4))
        offset = len(store)
        store.extend(data)
        return offset
    def append(data):
        return pack(blob, data)
    def load_arcade_art(name):
        return Image.open(ROOT / "content/arcade_art" / f"{name}.png").convert("RGBA")
    def arcade_art(name, masked=False, art=None):
        if art is None:
            art = load_arcade_art(name)
        if art.size != (233, 233):
            raise ValueError(f"{name}: expected 233×233 arcade artwork")
        bounds = art.getbbox() if masked else (0, 0, *art.size)
        if not bounds:
            raise ValueError(f"{name}: empty arcade artwork")
        x, y, right, bottom = bounds
        palette = [0] if masked else []
        indices = {}
        pixels = bytearray()
        for r, g, b, a in art.crop(bounds).getdata():
            if masked and not a:
                pixels.append(0)
                continue
            color = ((r & 248) << 8) | ((g & 252) << 3) | (b >> 3)
            if color not in indices:
                indices[color] = len(palette)
                palette.append(color)
            if len(palette) > 256:
                raise ValueError(f"{name}: more than 256 RGB565 palette entries")
            pixels.append(indices[color])
        packed = struct.pack(">256H", *(palette + [0] * (256 - len(palette))))
        return f"{{{append(packed + pixels)}, {x}, {y}, {right-x}, {bottom-y}, {str(masked).lower()}}}"
    def arcade_art_set(names):
        return "{" + ",".join(arcade_art(name, True) for name in names) + "}"
    mask_offsets = {}
    max_image_bytes = 0
    def image(im, is_mask=False):
        nonlocal max_image_bytes
        if is_mask:
            data = im.tobytes()
        else:
            rgba = list(im.convert("RGBA").getdata())
            # RGB565 in display wire order, followed by full 8-bit coverage.
            data = b"".join(struct.pack(">H", ((r & 248) << 8) | ((g & 252) << 3) | (b >> 3))
                            for r, g, b, a in rgba) + bytes(a for r, g, b, a in rgba)
        max_image_bytes = max(max_image_bytes, len(data))
        if is_mask and data in mask_offsets:
            offset, length = mask_offsets[data]
        else:
            packed = zlib.compress(data, 9)
            offset, length = append(packed), len(packed)
            if is_mask:
                mask_offsets[data] = offset, length
        return f"{{{offset}, {length}, {im.width}, {im.height}, {'true' if is_mask else 'false'}}}"
    clips = []
    music_clips = []
    def clip(data, rate, encoding, max_seconds=10, table=None, store=None):
        if not data or (encoding == "Pcm16" and len(data) % 2):
            raise ValueError("empty or malformed audio")
        if len(data) > rate * (2 if encoding == "Pcm16" else 1) * max_seconds:
            raise ValueError(f"clip longer than {max_seconds} seconds")
        table = clips if table is None else table
        storage_flag = ", true" if store is not None else ""
        table.append(f"{{{pack(blob if store is None else store, data)}, {len(data)}, "
                     f"{rate}, Encoding::{encoding}{storage_flag}}}")
        return len(table) - 1
    for sound in m["sounds"]:
        clip((ROOT / "content/audio" / (sound + ".pcm")).read_bytes(), 22050, "Pcm16")
    word_clips = []
    for word in m["words"]:
        path = ROOT / "content/audio" / word["audio"]
        # "letters" deliberately reads the word from its Dutch human phoneme
        # recordings, avoiding a TTS clip with English phonology.
        spoken = word.get("voice", m.get("word_voice", "clip")) == "clip" and path.exists()
        rate, encoding = word_clip_format(path)
        word_clips.append(clip(path.read_bytes(), rate, encoding) if spoken else 65535)
    samples = []
    for frequency, duration in ((659.25, .09), (987.77, .15)):
        count = round(duration * 22050)
        samples += [round(math.sin(2 * math.pi * frequency * i / 22050) * 10000 *
                          min(1, i / 80) * (1 - i / count) ** 2) for i in range(count)]
    chime = clip(struct.pack("<" + "h" * len(samples), *samples), 22050, "Pcm16")
    beep_count = round(.08 * 22050)
    beep_samples = [round(math.sin(2 * math.pi * 880 * i / 22050) * 9000 *
                          min(1, i / 60) * (1 - i / beep_count) ** 2) for i in range(beep_count)]
    beep = clip(struct.pack("<" + "h" * len(beep_samples), *beep_samples), 22050, "Pcm16")
    echo_notes = []
    for hz in (523.25, 392, 329.63, 261.63):
        count = round(.16 * 22050)
        note = [round(math.sin(2 * math.pi * hz * i / 22050) * 9500 *
                      min(1, i / 110, (count - i) / 550)) for i in range(count)]
        echo_notes.append(clip(struct.pack("<" + "h" * count, *note), 22050, "Pcm16"))
    effects = (("arcadeSuccessClip", "success"), ("arcadeMissClip", "miss"),
               ("hoopsShotClip", "shot"), ("hoopsBonkClip", "hoops_bonk"),
               ("birdFlapClip", "flap"),
               ("arcadeScoreClip", "score"), ("birdCrashClip", "bird_crash"),
               ("marbleDropClip", "marble_drop"), ("raceGoClip", "race_go"),
               ("raceLapClip", "race_lap"), ("raceFinalLapClip", "race_final_lap"),
               ("raceFinishClip", "race_finish"))
    announcements = (("breakAnnouncementClip", "break_announcement"),
                     ("mazeAnnouncementClip", "announce_maze"),
                     ("echoAnnouncementClip", "announce_echo"),
                     ("hoopsAnnouncementClip", "announce_hoops"),
                     ("flappyAnnouncementClip", "announce_flappy"),
                     ("grandPrixAnnouncementClip", "announce_grand_prix"))
    audio_dir = ROOT / "content/game_audio"
    effect_limits = {"race_lap": 1.5, "race_final_lap": 3, "race_finish": 1.5}
    game_clips = {symbol: clip((audio_dir / f"{name}.pcm").read_bytes(),
                               OUTPUT_RATE, "Pcm16", max_seconds=effect_limits.get(name, 1))
                  for symbol, name in effects}
    # Stagger two hoof strikes, with a hollow knock and a short hard attack.
    hoof = []
    for i in range(round(.15 * OUTPUT_RATE)):
        sample = 0
        for delay, pitch, volume in ((0, 265, .82), (.078, 195, .72)):
            t = i / OUTPUT_RATE - delay
            if t >= 0:
                phase = math.tau * pitch * t
                sample += volume * min(1, t * 1600) * (
                    8000 * math.exp(-62*t) * math.sin(phase)
                    + 6000 * math.exp(-110*t) * math.sin(phase*2.7)
                    + 5000 * math.exp(-290*t) * math.sin(phase*6.4))
        hoof.append(round(sample))
    game_clips["hoofClip"] = clip(struct.pack(f"<{len(hoof)}h", *hoof), OUTPUT_RATE, "Pcm16")
    # A short rubber squeal: two close, wavering pitches with a soft release.
    skid = []
    phase = 0.0
    count = round(.24 * OUTPUT_RATE)
    for i in range(count):
        t = i / OUTPUT_RATE
        progress = i / (count - 1)
        hz = 1050 - 310 * progress + 48 * math.sin(math.tau * 28 * t)
        phase += math.tau * hz / OUTPUT_RATE
        envelope = min(1, t / .025) * (1 - progress) ** 1.4
        skid.append(round(envelope * (4200 * math.sin(phase) + 2300 * math.sin(1.09 * phase)
                                      + 950 * math.sin(3 * phase))))
    game_clips["raceSkidClip"] = clip(struct.pack(f"<{count}h", *skid), OUTPUT_RATE, "Pcm16")
    # Turbo spool: rising exhaust harmonics, turbine whistle and a rush of air.
    rev = []
    phase = air = 0.0
    noise = 17
    count = round(.94 * OUTPUT_RATE)
    for i in range(count):
        t = i / OUTPUT_RATE
        p = i / (count - 1)
        phase += math.tau * (125 + 345 * (1 - math.exp(-4*p))) / OUTPUT_RATE
        noise = (1664525 * noise + 1013904223) & 0xffffffff
        air += .45 * (noise / 2147483648 - 1 - air)
        engine = 6000 * math.sin(phase) + 3600 * math.sin(2*phase) + 1800 * math.sin(3*phase)
        whistle = 2600 * math.sin(phase*4.25)
        envelope = min(1, t/.015, (1-p)/.42)
        rev.append(round(envelope * (engine + whistle + 10000 * air * (1-p))))
    game_clips["raceTurboClip"] = clip(struct.pack(f"<{count}h", *rev), OUTPUT_RATE, "Pcm16")
    # A bright pickup arpeggio over a rising, fluttering rocket whoosh.
    turbo = []
    phase = 0.0
    count = round(1.15 * OUTPUT_RATE)
    for i in range(count):
        t = i / OUTPUT_RATE
        progress = i / (count - 1)
        hz = 105 + 790 * progress ** .65
        phase += math.tau * hz / OUTPUT_RATE
        envelope = min(1, t / .035) * (1 - progress) ** 1.5
        flutter = .78 + .22 * math.sin(math.tau * 25 * t)
        whoosh = flutter * (5400 * math.sin(phase) + 2300 * math.sin(2 * phase)
                            + 1200 * math.sin(3 * phase))
        note_time = t % .075
        note_index = int(t / .075)
        arpeggio = 0
        if note_index < 4:
            hz = (523.25, 659.25, 783.99, 1046.50)[note_index]
            arpeggio = (6800 * min(1, note_time / .006) * (1 - note_time / .075) ** 2
                        * math.sin(math.tau * hz * note_time))
        turbo.append(round(envelope * whoosh + arpeggio))
    game_clips["birdTurboClip"] = clip(struct.pack(f"<{count}h", *turbo), OUTPUT_RATE, "Pcm16")
    game_clips["hoopsAirballClip"] = clip((audio_dir / "airball.pcm").read_bytes(),
                                        OUTPUT_RATE, "Pcm16", max_seconds=2)
    music = (("mazeMusicClip", "maze_loop"), ("echoMusicClip", "echo_loop"),
             ("hoopsMusicClip", "hoops_loop"), ("flappyMusicClip", "flappy_loop"),
             ("raceMusicClip", "race_loop"), ("horseMusicClip", "horse_loop"))
    music_seconds = {}
    music_symbols = []
    music_rate = OUTPUT_RATE // 2
    for symbol, name in music:
        data = (audio_dir / f"{name}.ulaw").read_bytes()
        index = clip(data, music_rate, "Mulaw", max_seconds=20,
                     table=music_clips, store=music_blob)
        music_symbols.append((symbol, index))
        music_seconds[name] = round(len(data) / music_rate, 2)
    for symbol, name in announcements:
        game_clips[symbol] = clip((audio_dir / f"{name}.pcm").read_bytes(),
                                  OUTPUT_RATE, "Pcm16", max_seconds=2.6, store=music_blob)
    pics = [image(Image.open(ROOT / "content/pictures" / (w["picture"] + ".png")).convert("RGBA")
                  .resize((72, 72), Image.Resampling.LANCZOS)) for w in m["words"]]
    glyphs = ["{" + ",".join(image(letter_mask(text, s, baseline=False), True) for s in (48, 64, 80)) + "}"
              for text in m["letters"]]
    game_glyphs = ["{" + ",".join(image(letter_mask(text, s), True) for s in (48, 64, 96)) + "}"
                   for text in m["letters"]]
    titles = ("KLANKTUIN", "SPEELTUIN", "SPEELPAUZE", "SPELLETJE!")
    labels = [image(mask(text, 36 if text in titles else 18 if text in PICKER else 26), True)
              for text in LABELS]
    previews = [image(load_arcade_art(f"picker-{name}")) for name in PICKER.values()]
    icons = [image(icon_headphones(), True), image(icon_book(), True), image(icon_blocks(), True)]
    echo_dial = load_arcade_art("echo")
    echo_pad_names = [f"echo-{color}" for color in ("green", "red", "blue", "amber")]
    echo_pressed_art = [
        arcade_art(f"{name}-pressed", True, echo_pressed(echo_dial, load_arcade_art(name)))
        for name in echo_pad_names
    ]
    weather = ("day", "rain", "sunset")
    fields = [arcade_art(scene, art=landscape(scene)) for scene in weather]
    arcade_plates = [
        ("horseFieldArt[3]", "{" + ",".join(fields) + "}"),
        ("hoopsCourtArt", arcade_art("court")),
        ("hoopsBallArt", arcade_art("ball", True)),
        ("hoopsShooters[3]", arcade_art_set(f"shooter{i}" for i in range(3))),
        ("echoDialArt", arcade_art("echo", art=echo_dial)),
        ("echoLights[4]", arcade_art_set(echo_pad_names)),
        ("echoPressedArt[4]", "{" + ",".join(echo_pressed_art) + "}"),
        ("echoGoodArt", arcade_art("echo-good", True)),
        ("mazeBackArt", arcade_art("maze-back")),
        ("mazeFloorArt", arcade_art("maze-floor", True)),
        ("mazeGoalArt", arcade_art("maze-goal", True)),
        ("mazeRailRows[2]", arcade_art_set(f"maze-row-{n}" for n in (27, 35))),
        ("mazeRailColumns[2]", arcade_art_set(f"maze-column-{n}" for n in (27, 35))),
        ("mazeTraps[2]", arcade_art_set(f"maze-trap-{n}" for n in (8, 11))),
        ("mazeStarts[2]", arcade_art_set(f"maze-start-{n}" for n in (7, 9))),
        ("mazeMarbles[7]", arcade_art_set(f"maze-marble-{n}" for n in range(1, 8))),
    ]
    horse_images = [arcade_art(f"horse-{i}", True, frame) for i, frame in enumerate(horse_frames())]
    obstacles = [arcade_art(draw.__name__, True, draw()) for draw in (hurdle, hay, logs, water)]
    arcade_plates.append(("horseStar", arcade_art("star", True, star())))
    rows = []
    for index, w in enumerate(m["words"]):
        tiles = ",".join(map(str, w["tiles"]))
        rows.append(f'{{{w["id"]}, {index}, {word_clips[index]}, {len(w["tiles"])}, {{{tiles}}}, {json.dumps(w["word"])}}}')
    cpp = '#include "content.h"\nnamespace kt {\n'
    for type_, name, values in (("Clip", "clips[]", clips), ("Word", "words[]", rows),
                                ("ArcadeArt", "horseArt[]", horse_images),
                                ("ArcadeArt", "horseObstacles[]", obstacles),
                                ("Image", "pictures[]", pics), ("Image", "letters[][3]", glyphs),
                                ("Image", "gameLetters[][3]", game_glyphs),
                                ("Image", "pickerPreviews[]", previews),
                                ("Image", "labels[]", labels), ("Image", "icons[]", icons)):
        cpp += f"const {type_} {name} = {{\n" + ",\n".join(values) + "\n};\n"
    cpp += "const uint8_t tileSounds[] = {" + ",".join(map(str, m["tile_sounds"])) + "};\n"
    cpp += "const uint8_t tileSpellings[] = {" + ",".join(
        str(m["letters"].index(text)) for text in m["letters"]) + "};\n"
    cpp += "const uint8_t tileLetterCounts[] = {" + ",".join(str(len(text)) for text in m["letters"]) + "};\n"
    # Review slots follow the content order. Reject older saves if those slots change meaning.
    for name, items in (("soundReviewCrc", m["sounds"]),
                        ("wordReviewCrc", [(w["id"], w["word"]) for w in m["words"]])):
        cpp += f"const uint32_t {name} = 0x{zlib.crc32(json.dumps(items).encode()):08x};\n"
    for name, value in arcade_plates:
        cpp += f"const ArcadeArt {name} = {value};\n"
    for name, value in (("assetBytes", len(blob)), ("maxImageBytes", max_image_bytes),
                        ("clipCount", len(clips)), ("wordCount", len(rows)),
                        ("soundCount", len(m["sounds"])), ("tileCount", len(glyphs))):
        cpp += f"const size_t {name} = {value};\n"
    cpp += f"const uint16_t chimeClip = {chime};\n"
    cpp += f"const uint16_t beepClip = {beep};\n"
    springen = next(i for i, word in enumerate(m["words"]) if word["word"] == "springen")
    cpp += f"const uint16_t horseAnnouncementClip = {word_clips[springen]};\n"
    cpp += "const uint16_t echoClips[4] = {" + ", ".join(map(str, echo_notes)) + "};\n"
    for symbol, index in game_clips.items():
        cpp += f"const uint16_t {symbol} = {index};\n"
    cpp += "}\n"
    music_cpp = ('#include "content.h"\nnamespace kt {\n'
                 "const Clip musicClips[] = {\n" + ",\n".join(music_clips) + "\n};\n"
                 f"const size_t musicClipCount = {len(music_clips)};\n"
                 f"const size_t musicBytes = {len(music_blob)};\n"
                 f"const uint32_t musicCrc = 0x{zlib.crc32(music_blob):08x};\n")
    for symbol, index in music_symbols:
        music_cpp += f"const uint16_t {symbol} = {index};\n"
    music_cpp += "}\n"
    # Arcade loops and announcements share a partition above the 16 MiB boot window.
    if len(music_blob) > 2 * 1024 * 1024:
        raise ValueError("arcade audio exceeds the 2 MiB music partition")
    # The second-stage bootloader reads flash with 24-bit addresses, so the image
    # must end below 0x1000000. Leave 512 KiB for code and metadata here and let
    # tools/check_image.py enforce the exact limit after linking.
    if len(blob) > 16 * 1024 * 1024 - 0x10000 - 512 * 1024:
        raise ValueError("content leaves no room below the 16 MiB boot limit")
    def write_if_changed(path, data):
        if not path.exists() or path.read_bytes() != data:
            path.write_bytes(data)
    write_if_changed(out / "content.bin", blob)
    write_if_changed(out / "content.cpp", cpp.encode())
    write_if_changed(out / "music.bin", music_blob)
    write_if_changed(out / "music.cpp", music_cpp.encode())
    report = dict(bytes=len(blob), sha256=hashlib.sha256(blob).hexdigest(),
                  music_bytes=len(music_blob), music_sha256=hashlib.sha256(music_blob).hexdigest(),
                  words=len(rows),
                  sounds=len(m["sounds"]), word_clips=sum(c != 65535 for c in word_clips),
                  letter_words=[w["word"] for w in m["words"]
                                if w.get("voice", m.get("word_voice", "clip")) == "letters"],
                  pronunciations=dict(entries=len(m["words"]), language="nl", model="eleven_v4"),
                   pictures=len(pics), game_effects=len(game_clips) - len(announcements),
                   arcade_music_seconds=music_seconds)
    write_if_changed(out / "report.json", (json.dumps(report, indent=2) + "\n").encode())
    print(json.dumps(report, indent=2))
    if review_wavs:
        write_review_wavs(out, m)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--output", type=Path, default=ROOT / "generated")
    ap.add_argument("--wav", action="store_true",
                    help="write reviewable per-word WAVs to <output>/wav")
    args = ap.parse_args()
    build(args.output, args.wav)
