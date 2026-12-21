# Klanktuin

A quiet Dutch phonics game for a child who is learning letter sounds. There are
three activities, no spoken instructions, and no written instructions on the play
screens. Human letter sounds and pictures carry the whole game.

## Play

The chooser is the round screen cut into three wedges:

- **LUISTER** (speaker): a sound plays straight away. Tap the letter that makes
  it. Tap the speaker to hear it again. A wrong letter plays that letter's sound,
  then repeats the target.
- **LEES** (letters): a word appears as sound tiles. Tap each letter to hear its
  sound, then tap the picture that belongs to the word. The correct choice is then
  read aloud as a whole word.
- **BOUW** (blocks): a picture appears and the word plays straight away, with
  the word's sound tiles shuffled below. Tap the sounds in the order of the word.
  Every placed tile plays; a wrong tile plays its sound and shakes. After two
  wrong tiles the next sound is spoken after the chosen one and its outline turns
  gold; if the child simply waits, the next sound is repeated after a few seconds.
  Tap the picture to hear the whole word again, or its sounds one after another if
  no word clip is installed.

After two wrong answers a gold outline shows the answer, and in BOUW the needed
sound is also spoken. Play continues for as long as the child stays. The arrow at the top left returns to the chooser, and so
does swiping right. Swipe left or press **PWR** for the pause menu.

`aa`, `ie`, `oo`, `ee`, `oe`, `eu`, `ui`, `ij`, `ei`, and `sch` are single sound
tiles. The original 250 words are:

```
vis   sok   pen   kat   zon   maan   boom  mus   aap   fiets
hond  koe   beer  muis  kip   eend   bij   schaap kaas peer
brood melk  huis  trein boot  boek   doos  kroon ster  hart
bloem blad  ijs   taart oor   neus   mond  hand  voet  bal
bus   jas   mes   pet   ring  bed    duif  geit  haan  mug
pan   raam  tulp  vlag  wiel  koek   deur  stoel vos   uil
druif kers  bes   noot  ei    soep   rijst friet snoep sap
thee  roos  gras  wolk  sneeuw vuur  zee   berg  paard varken
haas  slang spin  mier  slak  worm   krab  haai  wolf  rat
man   vrouw klok  bel   hoed  schoen broek jurk  bril  tas
egel     tijger   zebra    panda    kikker   dolfijn  walvis   kreeft   dino     draak
eenhoorn fee      engel    robot    spook    pompoen  kasteel  sleutel  geld     puzzel
auto     motor    step     slee     raket    ballon   schip    kano     tram     konijn
appel    banaan   aardbei  perzik   kiwi     ananas   meloen   tomaat   wortel   boon
sla      pizza    wafel    boter    donut    honing   kokos    oog      tong     tand
arm      vinger   duim     haar     bot      lamp     spiegel  schaar   potlood  rugzak
koffer   want    hemd     schrift  liniaal  wekker   foto     muziek   gitaar   drum
piano    bezem    hamer    toilet   zeep     bad      emmer    vulkaan  eiland   strand
regen    water    bos      palm     zwam     planeet  aarde    school   kerk     winkel
brug     fontein  toren    tent     wind     storm    mist     schaats  ski      tennis
leeuw    zeehond  kuiken   gans     pauw     zwaan    kameel   otter    bever    kwal
garnaal  wasbeer  limoen   ui       pap      pasta    worst    vlees    zout     vla
lepel    bord     beker    blok     kaars    zaag     naald    draad    bank     strik
map      radio    fluit    ladder   verf     krijt    kwast    kind     jongen   meisje
oma      opa      prins    juf      boer     rood     geel     groen    blauw    oranje
```

The 100-word expansion (IDs 250–349 in [manifest.json](manifest.json)) uses the
[Basiswoordenlijst Amsterdamse Kleuters](https://www.lowan.nl/po/lesmateriaal/bak-lijst/)
as a guide to everyday Dutch. It prioritizes words familiar to ages 5–8 that
can be pictured and spelled with at most eight tiles. It includes actions and
descriptions, such as `lezen`, `zwemmen`, `blij`, and `koud`, as well as nouns.

LUISTER draws from all 37 sounds.

The letter sounds are human recordings. Whole-word clips are optional: if a
package has no `wNNN.pcm8` file for a word, tapping a picture reads that word from
its letter sounds instead. The short chime at the end of a round is the only sound
that is neither a recording nor a letter sound. Muted audio shows a crossed
speaker and opens the sound menu on tap; it does not ask a child to answer an
unheard question.

## Run on a computer

Requires Python with Pillow, a C/C++ compiler, Tkinter, and **ffplay** (from
FFmpeg) for audible playback.

```sh
python tools/emu/emu.py play klanktuin
python tools/emu/emu.py shot klanktuin \
  "wait 1; shot choose.png; tap 136 124; wait 1; shot listen.png" --fresh
```

Scripted runs simulate audio duration without opening an audio device. Desktop
playback uses ffplay, so device startup latency can differ from the watch.

## Install on the watch

**Requires firmware built with game API 1.4.** Klanktuin is in `FACTORY_GAMES`, so
a firmware flash installs it on first start:

```sh
./idf.sh build
./idf.sh -p /dev/cu.usbmodem* flash monitor   # macOS / Linux
```

On Windows use `.\update.ps1 -Usb` after building. The game can also be installed
on its own, without a firmware rebuild, once API 1.4 firmware is running:

```sh
python tools/mktat.py games/klanktuin
tiltatron-manager install build/klanktuin.tat
```

Verify sound clarity and touch targets on the actual watch before handing it to a
child. The first boot after flashing writes the factory games to storage, which can
take a few seconds.

## Audio and art provenance

The **letter sounds are human studio recordings**. Most come from the Dutch
reading method [aap noot lees](https://aapnootlees.nl/klanken/); `h` was recorded
by Koen Brandt for [Letterklanken](https://ict-cksa.be/links/letterklanken/).
Source recordings are kept in [voices/](voices/) and converted to the console's
PCM format.

All 37 available recordings are stored locally and packaged with the game:

| Sounds |
| --- |
| `m`, `s`, `f`, `n`, `aa`, `ie`, `oo`, `a` |
| `v`, `i`, `o`, `k`, `p`, `e`, `t`, `b`, `u`, `z` |
| `h`, `d`, `r`, `w`, `j`, `l`, `g`, `ee`, `oe`, `eu` |
| `ui`, `ij`, `ei`, `au`, `ou`, `uu`, `ng`, `nk`, `sch` |

The word pictures in [pictures/](pictures/) use
[Twemoji](https://github.com/jdecked/twemoji) (CC-BY 4.0) and drawings made for
Klanktuin. The expansion uses transparent 72×72 PNGs made from original
Klanktuin drawings, [Twemoji 14.0.2](https://github.com/twitter/twemoji/tree/v14.0.2)
by Twitter, Inc. and contributors, or composites of the two. The Twemoji
artwork is [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
Letter sprites use Pillow's bundled Aileron font;
UI labels use Nunito from [google/fonts](https://github.com/google/fonts/tree/main/ofl/nunito)
(`fonts/Nunito[wght].ttf`, SIL Open Font License, see
[fonts/OFL.txt](fonts/OFL.txt)). Both are rendered to bitmaps, so no font file
is packed into the game.

The `voices/` and `pictures/` folders are local build inputs and are not packed
into the `.tat`; the package contains the converted `.pcm` files and the letter and picture
sprite sheets. Confirm permission and attribution before redistributing a build
containing these recordings or pictures.

The imported recordings are already converted in `audio/`. Rebuild the
flash-native content with Pillow installed (or let `idf.sh` do it):

```sh
.venv/bin/python tools/build_content.py
```

During the initial import each human recording was converted to **22050 Hz,
mono, signed 16-bit little-endian PCM, without a WAV header**, trimmed of leading
and trailing silence, and normalised to a consistent peak. The build fails if a
required recording is missing rather than falling back to a synthesizer. Use a
sustained /m/, not “em” or “muh”.

To synthesize the whole-word clips with ElevenLabs, set `ELEVENLABS_API_KEY`
and `ELEVENLABS_VOICE_ID` and run:

```sh
./tools/make_klanktuin_words.py
```

It uses `eleven_v4` with `language_code` `nl` and the per-word request from
[pronunciations.json](pronunciations.json). The entry records the exact text
and seed. For `peer` and `kwal`, the request is a Dutch sentence ending in the
target word; the clip starts at the configured cut point in that take.
The clips are spoken by a different voice from the human letter recordings, so a
whole word and its sounds do not share a speaker.

The generator caches ElevenLabs MP3s in `build/klanktuin_words`, writes
`content/audio/wNNN.pcm` as 22050 Hz mono signed 16-bit PCM, and prints the
total size.
The cache path carries a version and a digest of the exact request, so a rerun
only reuses a clip made with the same text, model, language, seed and settings.
`--force` rebuilds the synthesized clips and `--only WORD` rebuilds one
synthesized word. The game reads the letter sounds for words without a clip.
`--check` reports which synthesized clips are
cached without spending credit.

Changing a word's `text`, `model`, `seed` or other setting in
pronunciations.json is enough to make the next run rebuild that word. The exact
curl command sent for every word is written to [word.log](word.log), so each clip
can be audited or reproduced. The cache and log are not part of the flashed
content.

ElevenLabs does not allow Voice Library voices through the API on free-tier keys;
pick a voice your plan allows or add credit. `--list-voices` needs the key's
`voices_read` permission. Check the voice and plan terms before committing
generated clips.
