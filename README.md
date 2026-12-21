# Klanktuin

Standalone Dutch phonics firmware for the **Waveshare ESP32-S3-Touch-AMOLED-1.75**,
built with **ESP-IDF 5.5.5**. Boots directly into LUISTER, LEES, and BOUW.

## Implemented

- **37 letter sounds, 350 words, 350 pictures, and 350 whole-word recordings.**
  The vocabulary combines the original 250 words with 100 everyday Dutch words
  for ages 5–8. Whole-word clips use the ElevenLabs Dutch voice **Melanie**,
  model `eleven_v4`, and plain Dutch spelling.
- **466 × 466 native RGB565 graphics**, anti-aliased letter masks, and original
  72 × 72 pictures with full alpha. No shared 256-colour palette or 2× canvas.
  Word pictures and UI masks are individually zlib-compressed in flash. The
  renderer keeps up to 18 decoded images in PSRAM. Arcade games draw
  indexed pixel art from flash at 2× scale.
- In-game cards have smooth corners and subtle depth. Reading letters share a
  consistent baseline/x-height, while BOUW tiles centre each glyph in its box.
  Pictures scale to 96–104 pixels with
  premultiplied-alpha filtering. BOUW marks the next slot, retains used-tile
  placeholders, and shows word progress; completed rounds get a brief visual
  reward. The menus use the Seaside Kiosk palette: sand and cream surfaces,
  navy lettering, and sea-glass, coral, and yellow activity wedges with custom
  headphones, open-book, and building-block activity icons.
- Phonics assets, graphics, and sound effects are mapped from a **read-only flash partition**.
  Arcade music is flashed separately and loaded into PSRAM at startup.
- Fixed-memory speech decoding: word and letter clips are native **22.05 kHz
  PCM16**, decoded into 220-sample blocks without resampling. The decoder still
  accepts legacy 16 kHz mu-law clips.
- Bounded, replaceable playback sequences. Success waits for the final phoneme,
  chime, whole word, and DMA drain before starting the next round.
- Eight ElevenLabs sound effects and six looping instrumental tracks (11.025 kHz
  G.711 µ-law) stored in flash for offline play.
- Partial display transfers: a shadow framebuffer identifies changed bands.
- Volume, brightness, and timing settings in NVS; touch/swipe controls; sleep/wake;
  automatic dim/off. The motion sensor is used only for Knikkers and Grand Prix.
- After the active phonics practice timer reaches its limit, wait for the current
  round's audio and feedback to finish, then open the next arcade game.
  Timed breaks cycle through all six games in menu order, starting over after the last.
  When the break timer runs out, the player can finish the level or attempt already in
  progress. The same phonics activity then resumes with its next word. Swipe
  right or press the upper button to return to practice early.
- Host tests using the **same model, audio decoder, and renderer** as the firmware.

**Status:** the initial standalone firmware has been confirmed working on the
watch. The expanded vocabulary uses 22.05 kHz PCM16, the device's output rate.
Pronunciation, graphics, and animation timing can be reviewed on the watch after
installation. Installation uses **USB flashing**. The flash is
one large factory app partition with no OTA slots or rollback, so every update
also requires USB. The original Tilt-a-tron repository is untouched.

## Build

Install ESP-IDF 5.5.5 for the ESP32-S3, Python, and a C++ compiler for host tests.
The wrapper defaults to `~/esp/esp-idf`; set `IDF_PATH` if yours is elsewhere.

From this directory:

```sh
python3 -m venv .venv
.venv/bin/pip install -r tools/requirements.txt
bash idf.sh build
```

`idf.sh` generates the content with the pinned Pillow environment, then runs
ESP-IDF using its own Python environment. Builds go into `build-idf/`.
Dependencies are pinned in `dependencies.lock`. No Tilt-a-tron checkout,
ElevenLabs key, network speech service, or runtime filesystem is needed to play.

Artifacts:

| File | Purpose |
| --- | --- |
| `build-idf/klanktuin.bin` | Application and asset metadata |
| `generated/content.bin` | Phonics, graphics, and sound effects |
| `build-idf/klanktuin.elf` | Symbols for debugging |
| `build-idf/bootloader/bootloader.bin` | Bootloader |
| `build-idf/partition_table/partition-table.bin` | Factory app, content and music partition layout |
| `build-idf/flash_args` | Generated flash offsets and image filenames |
| `generated/report.json` | Content counts, size, and SHA-256 |
| `generated/music.bin` | Six arcade loops and six spoken cues for the music data partition |

Each build also writes one review WAV per word to `generated/wav/` (for example
`w011-koe.wav`). These are decoded exactly as the firmware plays them, so the
files can be auditioned in VLC without flashing. The WAVs are
review-only and are never packed into the firmware. Regenerate them without an
ESP-IDF build:

```sh
.venv/bin/python tools/build_content.py --wav
```

## First installation

**This replaces Tilt-a-tron and changes its flash layout.** Back up any console
games/settings you want to keep. Use a complete USB flash for the first install,
not Tilt-a-tron's Wi-Fi app-only update endpoint. An app binary alone cannot
migrate the partition table.

This layout requires **32 MiB flash**. The factory app occupies `0x10000`
through `0x7FFFFF` (7.94 MiB). The 20 MiB content partition starts at
`0x800000` and the 2 MiB music partition at `0x1C00000`. Use a full USB
flash to install the new partition table, app and both matching data images.
The app checks both images against their compiled CRCs at startup.

1. Connect a USB data cable. If necessary, hold **BOOT** while connecting, then
   release it after two seconds to enter the ROM download mode.
2. Substitute the actual serial port:

   ```sh
   bash idf.sh -p /dev/cu.usbmodem1101 flash monitor
   ```

3. Verify the log shows `content: verified`, `music: verified 6 clips` and `klanktuin: ready: 350 words`,
   and the chooser appears.
   Exit the serial monitor with **Ctrl+]**.

### Installer

`install.sh` flashes an existing build without starting ESP-IDF. It needs only
Python and `esptool`, and installs `esptool` automatically the first time.

```sh
./install.sh --build               # build with ESP-IDF first, then flash
./install.sh --port /dev/cu.usbmodem1101
./install.sh --erase               # wipe all flash, then flash
./install.sh --monitor             # open the serial monitor afterwards
```

Without `--build` it flashes the newest `build-idf/` artifacts, or a prebuilt
`firmware/` directory when present. `./install` is a shortcut for `./install.sh`.
Rebuild after editing sources or content; the installer does not detect stale
builds.

No automatic erase is performed. Klanktuin uses its own NVS namespace. If NVS
initialization reports incompatible/corrupt old data, an explicit `erase-flash`
followed by `flash` is a recovery option; it removes all flash-stored settings.
BOOT-based USB flashing remains the recovery path even if the app cannot start.

## Controls

| Action | Result |
| --- | --- |
| Tap a chooser wedge | Start LUISTER, LEES, or BOUW |
| Tap the speaker or BOUW picture | Replay the sound/word |
| Tap a LEES tile or a placed BOUW tile | Hear its sound |
| Two wrong answers | Gold outline hint; BOUW also speaks the next sound |
| Wait quietly in BOUW | Hear the next needed sound after 4.5 seconds |
| Back arrow or swipe right | Return to chooser |
| Swipe left | Open settings/pause menu |
| Short press upper button (PWR), while awake | Cycle game → settings → main chooser → current game; skip the game if none has started |
| Wi-Fi icon beside the battery | Settings has joined the saved network and obtained an IP address |
| Hold PWR for half a second in practice, chooser or settings | Talk to the optional Gemini Dutch tutor |
| GELUID / LICHT | Cycle volume / brightness |
| Three dots in settings | Set the practice time before Speeltuin and the break length |
| Lower button (BOOT) or SLAPEN | Screen off / sleep |
| Either button while sleeping | Wake; return to the previous screen, or open the chooser after deep sleep |

The screen dims after 110 seconds without user input and sleeps after 120
seconds, allowing current speech to finish. Hints do not reset inactivity.
The screen, audio codec, and amplifier turn off during sleep. On USB power the
serial port remains available. On battery the firmware enters light sleep and
switches to deep sleep after five minutes, or sooner if light sleep fails.
Either button wakes the watch on USB or battery.

### Gemini Live voice tutor

The watch connects directly to `gemini-live-1` over a TLS WebSocket. The
ordinary exercises and arcade work offline. Install the full build once
before configuring voice: it adds a `voice` NVS partition at `0x1E00000`.

To change the tutor's instructions, edit the text between `R"prompt(` and
`)prompt"` in [main/system_prompt.h](main/system_prompt.h), then rebuild and
flash the firmware. The watch appends the current practice word when available.

With the ESP-IDF 5.5 Python environment active, connect USB, close any
serial monitor, and run:

```sh
python tools/setup_voice.py --port /dev/cu.usbmodem1101
```

The tool asks privately for the 2.4 GHz network name, passphrase and a
[Gemini API key](https://aistudio.google.com/apikey). It also accepts
`WIFI_SSID`, `WIFI_PASSWORD` and `GEMINI_API_KEY` from a secret manager.
It verifies the installed partition table before writing just the voice
partition. Credentials are separate from builds and survive normal updates.
The default flash configuration stores them **unencrypted** on the watch.
Use a key restricted to the Gemini API. Run the same command with `--clear`
to remove them. A full flash erase also removes them.

1. Turn up the volume. Hold the upper button for half a second, then let go
   when the tutor opens. Ask in Dutch or English at **SPREEK NU**. In LEES
   and BOUW the tutor also receives the current word.
2. **IK LUISTER** means the watch has heard you. About 1.6 seconds of
   quiet sends your question automatically (24 seconds maximum per turn).
3. After each answer, speak again at **SPREEK NU** without pressing anything.
   The watch closes after ten seconds without a first question, six seconds
   without a follow-up, or five answers. Tap the screen or press the lower
   button to cancel at any time. After
   a successful chat, Wi-Fi stays connected for **two minutes** so another
   question can reuse the connection. Outside Settings, cancellation or
   an error turns it off immediately. Wi-Fi also stays on while Settings
   is open; leaving Settings or putting the watch to sleep always turns
   it off, including during the keep-alive window.

The chat screen uses a solid coral indicator while it listens and a
pulsing sea-glass indicator while the assistant
speaks. Connection errors still appear as text so they can be corrected.

The microphone is active during listening windows, never during playback.
The firmware buffers 16 kHz mono PCM in PSRAM, uploads only when it detects
speech locally, and streams 24 kHz replies
through the existing 22.05 kHz speaker path. Recordings and conversation
history are not written to flash by the assistant. **USB SETUP NODIG**
means credentials are missing. **GEEN WIFI** means the network could not
be joined. **GEEN TIJDSIGNAAL** means the watch could not set its clock
for TLS. **LIMIET BEREIKT** means the API quota is exhausted.

Run `bash tools/test_voice.sh` for offline protocol and audio framing tests.

### Practice and arcade

Practice time carries across LUISTER, LEES, and BOUW. Only unmuted rounds
count, and the clock pauses after 30 seconds without input. **OEFENTIJD TOT PAUZE**
defaults to five minutes and **PAUZEDUUR** to two minutes. Both offer **KORT**
(30 sec), **MIDDEL** (2 min), and **LANG** (5 min). To test the transition,
set **OEFENTIJD TOT PAUZE** to **KORT** and finish a round after 30 seconds
of active practice. In the maze,
tilt the watch to roll the marble to the flag. Falling in a hole resets the
marble; reaching the flag generates a new board.

For the hidden **SPEELTUIN**, open settings and tap the blank area below
**VERDER** three times quickly. The games in this menu are untimed:

- **KNIKKERS**: tilt the watch to roll the marble to the flag.
- **ECHO**: watch and listen, then tap the wedges in the same order.
- **HOOPS**: press when the moving tick enters the green zone to lock your
  position. Keep holding, then release when the power meter reaches its green
  zone. Releasing too early or too late misses. Each attempt brings a random
  shooter from the three-man squad: 7, 10 or 23. As you score, the shooter moves
  faster and the position window narrows.
- **FLAPPY BIRD**: tap anywhere to start, flap, or retry. Each round flies
  through one of three skies — day, sunset, or night — picked at random.
- **GRAND PRIX**: tap to start, then turn the watch like a steering wheel.
  Speed is automatic. Race five rivals over three laps, then tap to generate a
  new circuit. Tap during the race to pause or resume.
- **GALOP!**: every ride starts with a random horse and continues until a miss,
  including during timed breaks.
  The gallop speeds up after every clear, reaching triple speed after 30.
  The first background is random. Each ride advances through day, rain and sunset.
  Tap to leap over rails, hay bales, logs and water. A jump that peaks over
  the obstacle earns a gold star. Earn one point per clear and one extra per
  star. Tap anywhere to retry.

Swipe right or press the upper button to return to the game picker. Do the
same from the picker to open settings. Playing in the Speeltuin doesn't affect
the practice timer.

The soundtracks are dreamy underwater synths for KNIKKERS
(including the timed break), soft electronic plucks for ECHO, a marimba groove
for HOOPS and GALOP!, breezy bossa nova for FLAPPY BIRD, and chiptune for GRAND PRIX.
ECHO plays its loop while waiting to start or retry, so the memory tones stay clear.
**GELUID** controls the volume of both effects and music.

Timed breaks open with a short **TIJD VOOR EEN SPELLETJE!** splash before the
break timer starts. A Dutch ElevenLabs voice announces the game when it appears,
both during timed breaks and when selected from **SPEELTUIN**.

KNIKKERS, ECHO, and HOOPS use [Pixelcore-baked artwork](tools/pixelcore/README.md)
rendered by the watch's native arcade engine.

## Host verification and screenshots

```sh
.venv/bin/python tools/test_host.py
```

This compiles a native C++ executable with AddressSanitizer and UBSan and checks:

- Every word can be built, including repeated tiles and single-digraph words.
- Every word has a whole-word clip, and the win plan ends with that clip.
- Win screens wait for speech completion, including delayed submission.
- Wrong-answer hints, menu cancellation, mute, and idle hints.
- Break timing, return to practice, and native maze rendering.
- Flappy Bird's day, sunset, and night skies rotate on a new game or retry.
- Mu-law reference values and interpolation across block boundaries for every clip.
- Rendering and tile touch targets for all 350 words.

Screenshots from the real renderer are written to `build-host/`:
`choose.png`, `listen.png`, `read.png`, `build.png`, `build-six.png`, and `menu.png`.
Additional feedback previews are `listen-hint.png`, `listen-win.png`,
`build-progress.png`, and `build-win.png`; `build-seven.png` covers the seven-tile
`trommel` layout. `maze.png` shows the break screen, and `flappy.png`,
`flappy-sunset.png`, and `flappy-night.png` preview the three flight skies.
These are software-rendered previews, not photographs of the panel. The test
runner is not an interactive desktop emulator.

## Architecture

| Location | Responsibility |
| --- | --- |
| `components/board/` | Reused panel, touch, buttons, PMU, and IMU drivers |
| `components/engine/` | Reused RGB565 primitives and diagnostic bitmap font |
| `main/model.*` | Hardware-independent activity state machine and speech plans |
| `main/ui.*` | Native-resolution layout, glyph compositing, hit testing |
| `main/display.*` | Changed-band detection and internal-RAM DMA transfers |
| `main/speech.*`, `main/audio_decode.h` | ES8311/I2S service and streaming decode |
| `main/main.cpp` | Startup, input task, settings, power, and service wiring |
| `content/manifest.json` | Stable word IDs, tiles, picture names, clip references |
| `tools/build_content.py` | Asset validation and flash-native content generation |
| `tools/make_klanktuin_words.py` | ElevenLabs whole-word synthesis and PCM16 conversion |
| `tools/audit_pronunciations.py` | Check Dutch pronunciation configuration and generation log |
| `install.sh` | USB flashing without opening ESP-IDF |
| `STANDALONE_DESIGN.md` | Original architecture proposal and migration rationale |

The UI runs on core 1. Speech and the small input task run on core 0. Display
transfers are synchronous on the UI core; they cannot block speech through a
shared UI lock. Audio commands use a one-slot overwrite queue, so new interaction
supersedes stale queued speech. Already queued I2S samples can take about one
DMA-ring duration to drain after cancellation.

Memory strategy:

- Two RGB565 buffers in PSRAM: drawing + panel shadow, **868,624 bytes** total.
- One internal display DMA band: **14,912 bytes**.
- Speech output block: **440 bytes**, plus four 220-frame I2S DMA buffers,
  task stacks, and codec/driver allocations.
- Word clips and arcade effects are read directly from mapped flash. The six arcade
  loops and seven announcements share the separate 2 MiB music partition.

This deliberately uses a shadow framebuffer instead of implementing per-widget
invalidation in the first version. It makes unchanged pixels cheap to transmit
and keeps UI state/rendering straightforward. Runtime free heap and timing still
need measurement on the device.

## Content maintenance

Edit `content/manifest.json` (word list, tiles, pictures) and
`content/pronunciations.json` (generation text, model, seed), then rebuild. The
generator validates ID uniqueness, tile bounds, displayed spelling, clip lengths,
image inputs, and the content size budget. Missing required letter audio or
images fails the build.

Word IDs are 16-bit; layouts support up to eight tiles. Expanding the vocabulary
requires reviewing pronunciation and layout, not just adding images.
The import corrects `ui` to one digraph tile; other phonics mappings retain the
existing game's content and need linguistic review before treating them as a
complete reading curriculum. The picture previously labelled `drum` is now the
Dutch word **`trommel`** (seven tiles); `drum` is a Dutch loanword but not the
usual word for the object.

**Word voice.** Every entry uses its ElevenLabs whole-word clip.
`"word_voice": "clip"` is the default. Setting it to `"letters"` (or an entry's
`"voice": "letters"`) falls back to the human Dutch phoneme recordings. That
fallback is still supported, but no current word uses it; the report's
`letter_words` list is empty.

**Why plain text.** The original synthesized clips used inline IPA with the same voice.
Some words (`koe`, `bij`, `brug`, `roos`, `thee`) were rendered with English
phonology despite `language: "nl"` and correct IPA. All 250 clips were therefore
regenerated with plain Dutch spelling, the Dutch voice **Melanie**
(`SXBL9NbvTrjsJQYay2kT`), and `eleven_v4`. The old IPA requests are preserved in
`content/pronunciations-ipa.json` and `content/word-ipa.log` for reference; they
are not used by the build. `content/word.log` records the current plain-text
requests. Melanie speaks `peer` and `kwal` at the end of ordinary Dutch
sentences. The generator trims the lead-in using `clip_start_seconds` so only
the target word plays. After resynthesizing either sentence, review its cut in
`generated/wav/`.

**Generation-language audit.** `content/pronunciations.json` records the exact
ElevenLabs text, model, language, and seed for every word. The build rejects any
entry that is not `language: "nl"` / `model: "eleven_v4"`. Cross-check the log:

```sh
.venv/bin/python tools/audit_pronunciations.py --log content/word.log
```

The current audit reports **350/350 manifest entries with `language: nl`** and
**350/350 logged API requests with `language_code: nl`**, with no log/manifest
mismatches. This confirms the requests were configured for Dutch; it does not
prove every clip sounds right. Listen to `generated/wav/` before shipping.

**Regenerating whole-word clips.** `tools/make_klanktuin_words.py` synthesizes
the clips with ElevenLabs, using the per-word request in
`content/pronunciations.json`. Put the key and the Dutch voice ID in `.env`
(ignored by git) or the environment:

```sh
export ELEVENLABS_API_KEY=...
export ELEVENLABS_VOICE_ID=SXBL9NbvTrjsJQYay2kT
export ELEVENLABS_MODEL_ID=eleven_v4
./tools/make_klanktuin_words.py --check        # cache/output coverage, no spend
./tools/make_klanktuin_words.py                # synthesize what is missing
./tools/make_klanktuin_words.py --list-voices  # voices available to the key
./tools/make_klanktuin_words.py --only koe     # redo one word
./tools/make_klanktuin_words.py --force        # redo every synthesized clip
```

It needs `ffmpeg`. MP3s are cached under `build/klanktuin_words`; changing a
word's text, model, language, seed or voice settings makes only that word stale.
`--check` verifies both the MP3 cache and `content/audio` coverage. Output is
written to `content/audio/wNNN.pcm` as 22.05 kHz mono signed 16-bit PCM, and the
exact request for each synthesized clip is logged to `content/word.log`. The key is never written
to disk. After generating, `build_content.py --wav` writes reviewable WAVs that
match device playback.

`content/voices/` preserves the original letter recordings; `content/audio/`
contains the playback-ready audio. Original pictures are in `content/pictures/`.
Changing source audio alone does not reconvert it automatically: regenerate the
corresponding PCM playback file as part of the content edit.

**Regenerating arcade audio.** `tools/make_game_audio.py` keeps the exact
ElevenLabs Sound Effects and Music prompts. With `ffmpeg` installed and
`ELEVENLABS_API_KEY` set to a key with those permissions, run:

```sh
.venv/bin/python tools/make_game_audio.py                          # generate missing assets
.venv/bin/python tools/make_game_audio.py --only maze_loop --force   # replace the KNIKKERS loop
.venv/bin/python tools/make_game_audio.py --only horse_loop --force  # replace the Galop! loop
```

The script writes 22.05 kHz mono PCM16 effects and 11.025 kHz mono µ-law music
to `content/game_audio/`. It levels the effects and crossfades the tracks'
loop points. The firmware build uses these files directly and needs no
ElevenLabs credentials.

The Grand Prix lap cues use ElevenLabs Sound Effects for the crowd and
ElevenLabs Text to Speech for the announcer. To replace the crowd and rebuild
the mixes with the existing announcer:

```sh
.venv/bin/python tools/make_game_audio.py --only race_lap --only race_final_lap --only race_finish --force
```

Include `--only race_announce` to regenerate the voice as well.

Use `.venv/bin/python tools/make_game_audio.py --announcements --force` to
regenerate the Dutch break announcement and six game names with ElevenLabs.

## Provenance

Board and renderer code originate in Tilt-a-tron. `UPSTREAM.json` records the
upstream revision and hashes of imported code; `LICENSE.upstream` retains its
MIT license. Some imported game content may come from local changes on top of
that revision. `tools/import_upstream.py` documents the one-time extraction and
refuses to overwrite an already-imported manifest.

Pictures derive from Twemoji (CC-BY 4.0). Letter sounds come from *aap noot lees*
and, for `h`, from Koen Brandt's *Letterklanken* recording.
Whole-word speech was regenerated with ElevenLabs (Melanie,
`eleven_v4`, plain Dutch spelling); the earlier IPA-based requests are archived
in `content/pronunciations-ipa.json` and `content/word-ipa.log`. See
`content/PROVENANCE.md` and `content/pronunciations.json`. The old README's
paths/commands describe the original repository. Letter masks use Pillow's
bundled Aileron font; UI labels use Nunito (SIL Open Font License, see
`content/fonts/OFL.txt`). Preserve source attribution and existing
recording/voice permissions when distributing firmware.

## Device acceptance

Before calling this a hardware-validated release, check:

1. Cold boot on USB and battery; inspect internal/PSRAM free heap in the log.
2. Touch all wedges and outermost tiles in five-/six-tile words; confirm swipe
   and PWR behavior and that boot/wake presses do not select an activity.
3. Listen at each volume, especially `koe`, `bij`, `brug`, `roos`, `thee`, and
   `trommel`; verify Dutch pronunciation, consonant clarity, complete words,
   rapid replay, wrong-answer correction, mute, and no clicks/dropouts during
   animations.
4. Test settings persistence, automatic dim/sleep, USB nap, battery light sleep,
   timed deep sleep, and wake. Measure current and latency rather than assuming
   the design targets have been achieved.
5. Confirm BOOT-based recovery flashing and record serial logs from a prolonged
   play session. With the factory-only layout, recovery is always USB flashing;
   there is no OTA path to test.
