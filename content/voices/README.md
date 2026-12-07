# Dutch letter-sound recordings

Most of these are isolated letter-sound studio recordings published by
[aap noot lees](https://aapnootlees.nl/klanken/) for its Dutch reading method.
They are downloaded from `https://aapnootlees.nl/audio/<sound>.m4a`
(for example `aa.m4a` from <https://aapnootlees.nl/audio/aa.m4a>).

The recordings are used as **local build inputs**, not as a public audio library.
The firmware contains the converted `.pcm` files; this `voices/` folder is not
packed. Confirm permission and attribution before redistributing a build that
contains these recordings.

Aap Noot Lees says these are the original studio recordings from its app and
method, recorded for Dutch phonics teaching, so they are phonemes rather than
letter names. They have not been independently checked by us.

The `h` tile uses Koen Brandt's isolated recording for
[Letterklanken](https://ict-cksa.be/links/letterklanken/), stored locally as
`h.mp3`. Its PCM keeps 240–640 ms of the decoded recording, with 10 ms fades
and the playback level used in the approved comparison.

`../audio/*.pcm` are converted from these as part of the content import, to
22050 Hz mono signed 16-bit little-endian, with leading and trailing silence
trimmed and each clip normalised. The build fails rather than substituting
synthesized speech if a required recording is missing. `tools/build_content.py`
then packs those files into the firmware.

These recordings are the 37 letter sounds, not the optional whole-word clips.
Those are built separately by `tools/make_klanktuin_words.py`; see
[../README.md](../README.md).
