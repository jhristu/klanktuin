# Klanktuin standalone firmware design

> Implementation note: the first standalone ESP-IDF build now exists in this
> directory. See `README.md` for implemented features, build/flash commands, and
> hardware-verification status. The proposal below remains the longer-term
> design. The shipped layout uses a single ~15.94 MiB factory app partition for
> code and phonics content, plus a separate arcade music partition above the
> bootloader's 16 MiB read window. Wi-Fi updating and some
> power/performance targets are not yet verified or implemented.

## Recommendation

Build a dedicated ESP-IDF application for the existing Waveshare
ESP32-S3-Touch-AMOLED-1.75. Reuse Tilt-a-tron's board drivers and initially its
display pipeline. Statically link Klanktuin, replace the package loader with
flash-resident assets, and give speech its own streaming playback service.

The main benefits are content capacity, predictable audio, faster startup, and
control over presentation. Removing the launcher alone will not deliver these.
There is no reason to replace ESP-IDF, FreeRTOS, or the working panel driver.

This design is based on the source in `/Users/jhristu/workspace/tilt-a-tron`,
inspected on 2026-11-08. Sizes below are local artifact sizes or calculations,
not measurements of device performance. No firmware was built or flashed for
this assessment.

## 1. What is actually limiting the current game?

Paths in this section are relative to the Tilt-a-tron repository.

| Finding | Evidence | Consequence |
| --- | --- | --- |
| The current package exceeds the loader's hard limit | `build/klanktuin.tat` is **4,383,713 bytes**; `components/loader/loader.c:60` and `:140` reject files above **4,194,304 bytes** | This local package exceeds the limit by 189,409 bytes; the current loader cannot open it. The firmware currently on the device may differ. |
| All packaged content stays in PSRAM | `loader.c:49–76`, `:358–360` | Content growth consumes a large contiguous allocation on an 8 MiB PSRAM device, before decoded sprites, code, framebuffers, and audio copies. |
| Speech is adapted to a fixed game-audio API | `games/klanktuin/klanktuin.c:451–491`; `components/audio/audio.cpp:259–272` | Each word is expanded from 16 kHz mu-law to 22.05 kHz PCM in the game task, then copied again by the audio service. |
| Artwork uses a shared 256-entry palette | `components/engine/canvas.cpp:49–70`, `:170–204` | Later colours are matched to existing entries once the palette fills. Loading all pictures into one palette can compromise their colours; alpha is thresholded rather than blended. |
| Klanktuin draws at 233 × 233 and scales 2× | `klanktuin.c:23–25`, `:1086`; `canvas.cpp:256–280` | Small letter tiles and icons cannot use the panel's native detail. This is a game choice, not a hardware limit. |
| Dirty screens still use whole-canvas presentation | `klanktuin.c:1036–1076`; `canvas.cpp:256`; `presenter.cpp:158` | Idle screens already avoid drawing, but a small shake or highlight sends a full visible-screen update. |
| Input does unnecessary motion work | `components/engine/input.cpp:35–38`, `:111–116` | A task wakes every 2 ms and reads the IMU every 4 ms, although Klanktuin does not use tilt. |
| Audio completion is not output completion | `audio.cpp:116–130`, `:286–292` | `pcmBusy()` becomes false when samples have been consumed into an output block, before all queued I2S audio necessarily reaches the speaker. |

Two important qualifications:

- Only one packaged game is resident at a time. Removing the other games mostly
  saves flash, factory-install work, and launcher resources, rather than their
  combined runtime memory or CPU.
- The existing renderer already has DMA buffers, TE/vsync handling, circular
  clipping, backpressure, and dirty rectangles for its RGB565 framebuffer path.
  Preserve those optimizations rather than starting over.

### Game-level constraints that a firmware split does not automatically fix

- `WIN` advances after 1.3 seconds regardless of pending or active word speech
  (`klanktuin.c:1245–1251`). A long final phoneme, delayed whole word, or long word
  can be cut off by the next round. Make advancement depend on completion of the
  feedback sequence plus a minimum visual dwell.
- Picture IDs and selection arrays use `uint8_t`; there are already 250 pictures.
  Use stable `uint16_t` content IDs before expanding beyond 256 pictures. Do not
  use array positions as permanent save identifiers.
- Words are limited to six tiles. Replace this with a validated content limit
  and a layout policy for longer words rather than simply increasing the array.
- Phonics content needs explicit spelling-to-sound mappings. For example, the
  current `ui` entry is `{S_U, S_I}` even though `S_UI` exists. Doubled consonants,
  unstressed vowels, and contextual pronunciations also need editorial review.
  Firmware optimization cannot correct the curriculum by itself.

## 2. Proposed component boundaries

```text
main/                    startup and service wiring
components/
  board/                 panel, touch, buttons, PMU, shared I2C bus
  display/               RGB565 drawing, dirty regions, DMA presenter
  speech/                asset reader, decoder, output queue, codec/I2S
  content/               generated word/sound/image index and validation
  learning/              rounds, answer evaluation, hints, sequencing
  ui/                    chooser, three activities, pause/parent settings
  settings/              versioned NVS settings and optional progress
  system/                power, boot health, recovery, update mode
tools/
  build_content.py       source manifest -> checked binary assets/index
tests/                   host state-machine/content tests
```

### Reuse and adapt

- Copy the small board component with its dependency versions and license
  notices. Keep CO5300 panel initialization, touch transforms, ES8311 setup,
  PMU behavior, and button polarity. Record the upstream revision.
- Split peripheral initialization so the IMU can remain asleep and a failure of
  an unused peripheral cannot prevent a phonics session.
- Reuse `Gfx`, `Presenter`, and gesture logic initially. Remove their dependency
  on app switching and themes as the standalone UI takes over.
- Keep power-off, USB-powered screen-off behavior, crash reporting, and rollback.
  These contain useful hardware-specific experience.
- Preserve the source audio, pictures, pronunciation manifest, and reproducible
  generation tools. Carry existing attribution and provenance into the new tree.

### Replace

- `.tat` loading, ELF relocation, factory-game installation, launcher, clock,
  theme loading, and package-management protocol.
- The global `tat_api_t` table with small interfaces for input, drawing, speech,
  and persistence. A temporary statically linked compatibility adapter is useful
  for the first port; it should not retain whole-package allocation.
- Hand-maintained parallel arrays with one content manifest generating C tables,
  asset identifiers, and validation reports.

Retain a small diagnostics interface for logs, screenshots, and scripted input;
the existing emulator workflow is valuable even without game packages.

## 3. Speech-first runtime

### Playback interface

Use commands such as `play(clip_id, sequence_id)`, `cancel(sequence_id)`, and
`play_sequence(clips, gaps)`. Return `started`, `finished`, `cancelled`, or
`failed` events tagged with the sequence ID. Ignore stale events after navigation.

The speech service owns its buffers and codec. The learning state machine owns
the meaning of sequences: wrong choice -> pause -> target; final tile -> chime
-> whole word -> next round. Queues are bounded and rapid taps have an explicit
replace/coalesce policy, so repeated taps cannot accumulate seconds of playback.

`finished` must account for output already queued to I2S, using driver completion
information/sample accounting. Reading the last source sample is insufficient.

### Bounded streaming

Read flash in blocks, decode/resample into a fixed ring, and write short PCM
blocks to I2S. No whole-clip allocation or decoding in the UI task.

- Start with the current fixed **22,050 Hz mono output** to preserve letter
  recordings and codec configuration. Stream-decode existing 16 kHz mu-law words
  with a phase-continuous resampler across block boundaries.
- An alternative for new content is offline conversion to one common rate,
  trading flash for simpler playback. Upsampling cannot restore source detail.
- Evaluate PCM16 versus IMA ADPCM from the original recordings. ADPCM is roughly
  four bits/sample plus headers, but approve it by listening to consonants on
  the actual speaker. Keep PCM16 for phonemes if compression hurts intelligibility.
- Keep MP3/Opus out of the first port unless content size measurements justify
  their decoder complexity. The board has 32 MiB of flash.
- Initially keep 10 ms output blocks; explicitly choose and measure I2S DMA
  queue depth. A 10 ms mixer block does not imply 10 ms end-to-end latency.

At present, a one-second mu-law word has approximately 16,000 bytes of source
plus two simultaneous 44,100-byte decoded buffers at playback startup: about
104,200 bytes, excluding any previous audio copy. A streaming implementation
can instead use a fixed 8–16 KiB working budget, plus driver buffers, independent
of word length. Its source stays in flash.

### Scheduling

- Core 0: high-priority speech output service; short input work; display worker
  below speech priority. Keep ISRs short and move reads/decoding into tasks.
- Core 1: learning state machine and rendering, yielding when idle.
- Prefetch/decode at a priority that keeps the output ring supplied. Avoid
  flash writes and network updates during interactive playback.
- Block on input/audio events or the next animation/hint deadline. Render active
  animations at roughly 30 fps initially, and static screens only on change.

These priorities are a starting design, not a claim that the current priorities
cause audible underruns. Measure worst-case display transfers and audio supply.

## 4. Flash and content layout

**First release recommendation:** link a generated read-only asset blob and
index into the application image, accessed from flash. Configure/link it so it
is not automatically copied into PSRAM. Check the linker map and effective
ESP-IDF configuration, not just `sdkconfig.defaults`.

This gives atomic firmware-plus-content updates and simple rollback. An index
contains stable ID, format, sample rate/dimensions, offset, length, and checksum.
Assets must be accessible independently; do not wrap the entire collection in
one compression stream requiring whole-collection decompression.

Suggested initial **budget**, to be finalized from the built image:

| Allocation | Budget |
| --- | ---: |
| OTA app A, including content | 12 MiB |
| OTA app B, including content | 12 MiB |
| NVS, OTA metadata, PHY data, coredump | Explicit small partitions |
| Remaining space | Reserve, approximately 7 MiB after metadata/alignment |

Use an ESP-IDF-generated, alignment-checked partition table. This is a budget,
not a flash-ready CSV. The existing 6 MiB slots and 16 MiB FAT allocation are
aimed at a multi-game console and need not be carried over.

If content later needs independent updates, introduce asset A/B banks and a
versioned compatibility manifest. Activate a fully verified firmware/content
pair atomically and retain the old pair for rollback. A single overwritten
asset partition would make firmware rollback unreliable.

The first transition from Tilt-a-tron requires a USB flash with the new partition
layout and an explicit settings migration/reset policy. Subsequent updates can
use normal app-slot OTA. Enable Wi-Fi only in a parent-invoked update mode.

## 5. Graphics and memory

First preserve the current visual layout for behavioral comparison. Then move
to native **466 × 466 RGB565**, with letter glyphs rasterized offline at their
actual display sizes. Use alpha masks for smooth text and RGB565/alpha or
per-image palettes for pictures. Higher screen resolution does not add detail
to the existing 48 × 48 sprites; regenerate from the best available sources.

Avoid loading all 250 pictures at startup. Use independently indexed images and
a bounded cache for the current round and likely next round. Offline conversion
removes runtime PNG decoding and palette construction.

Useful calculated budgets:

| Buffer | Size |
| --- | ---: |
| Existing 233 × 233 indexed canvas | 54,289 bytes |
| One 466 × 466 RGB565 framebuffer | 434,312 bytes (~424 KiB) |
| Two existing 466 × 34 RGB565 DMA bands | 63,376 bytes (~62 KiB), internal RAM |
| 250 raw 48 × 48 indexed pictures | 576,000 bytes, before sheet padding |
| 250 raw 96 × 96 RGB565 pictures | 4,608,000 bytes, before alpha/compression |

The engine already allocates a native framebuffer alongside the small canvas.
A native renderer therefore need not add a second native framebuffer. Keep one
PSRAM framebuffer and internal DMA bands initially. Use invalidation regions for
changed cards, including both old and new bounds for a shaking card, with full
redraw on scene changes. Respect panel even-alignment and circular clipping.

Set an initial working-PSRAM budget below 2 MiB excluding optional caches, then
verify it with the linker map and runtime high-water measurements. Do not claim
an exact RAM saving until theme/launcher and peak decode allocations are measured.

## 6. Power, settings, and UX

- Boot directly into the three-activity chooser. Store volume, brightness, and
  optional last activity in versioned NVS records; batch progress writes.
- Disable IMU sampling; use touch interrupt notification and a short release
  polling interval while a finger is down. Preserve button debounce and sleep wake.
- Keep the amplifier active across closely spaced speech. After a measured idle
  interval, mute/disable it with a pop-free sequence; include wake latency in tests.
- Retain auto-dim/off, battery indication, and USB charging behavior.
- Separate child interaction from parent settings/update entry. Ensure audio
  failure or mute never leaves a child answering an unheard question.
- Retain crash recovery; validate the new app only after essential display,
  content, input, and audio-service health checks. Distinguish an intentional mute
  setting from audio initialization failure.

Battery-life gains from less polling, less rendering, and amplifier idle control
are plausible but require current measurements; AMOLED brightness may dominate.

## 7. Migration plan and acceptance criteria

### Phase 0 — establish the baseline

Record the current build/configuration, artifact sizes, startup timing, free and
largest-block internal/PSRAM heaps, image-load peaks, touch-to-audio timing,
frame-transfer timing, and idle/active current. The oversized local package must
be reduced or its loader limit changed to obtain a comparable runnable baseline.
Do not confuse a desktop emulator success with a device-loader success.

### Phase 1 — standalone behavioral parity

Create the ESP-IDF project, reuse board/display components, statically link the
game through a thin adapter, and boot into Klanktuin. Use flash-resident content.
Retain its three modes, menus, mute behavior, and power management. First flash
over USB. Exit criterion: all modes and sleep/wake work with no `.tat` loader.

### Phase 2 — deterministic speech and content

Implement streaming playback and completion/cancellation events. Replace timer-
only success transitions. Generate content tables with stable IDs and validate
every referenced asset, tile sequence, length, and format. Preserve optional
whole-word fallback deliberately. Exit criterion: rapid taps, long clips,
navigation, mute, and sleep cannot play stale audio or truncate the final word.

### Phase 3 — presentation and power

Introduce native-resolution glyphs, appropriate picture assets, bounded caching,
dirty rectangles, event-driven idle behavior, and disabled IMU polling. Compare
screenshots and actual-device readability. Exit criterion: no palette corruption,
clipping, tearing regression, or speech starvation during animation.

### Phase 4 — release/recovery

Finalize partition sizes, update mode, rollback validation, build/flash scripts,
and diagnostics. Test interrupted updates and recovery on hardware. Keep host
tests for state transitions and content validation; use device tests for I2S,
touch, sleep, DMA behavior, and peak memory.

Initial engineering targets, to confirm or revise after baseline measurement:

- Recognized tap/release to audible speech: p95 under 75 ms for warm playback;
  record amplifier-cold latency separately.
- No audio underruns during sustained animation and rapid interaction.
- No heap allocation proportional to clip duration during playback.
- Boot to interactive chooser under 2 seconds, excluding diagnostics/recovery.
- Stable free heap/largest block over a one-hour randomized interaction run.

## Priority order

1. **Remove whole-package loading and the 4 MiB cap:** immediate capacity benefit.
2. **Stream speech and sequence on actual completion:** predictable interaction.
3. **Generate and validate content:** easier expansion beyond today's 250 words.
4. **Improve glyphs/pictures and partial redraw:** clearer letters and less work.
5. **Reduce idle activity and tune power:** measure before claiming battery gains.

Raising the package limit and fixing speech sequencing are also possible inside
Tilt-a-tron. Standalone is most worthwhile if Klanktuin is becoming a dedicated
learning device with its own content lifecycle, typography, and interaction model.
