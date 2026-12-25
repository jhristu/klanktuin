# Installing and using [Klanktuin](../README.md)

## Install or update

You need a
**[Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C)**
with **32 MiB flash**, a USB data cable, Python 3, and ESP-IDF
5.5.5 for the ESP32-S3. Set `IDF_PATH` if ESP-IDF is outside `~/esp/esp-idf`.

**Back up your games and settings first.** Installation replaces the existing
firmware and changes the flash layout. All updates require USB.

Connect the watch. From the repository root, run these commands with your
serial port in place of `/dev/cu.usbmodem1101`:

```sh
python3 -m venv .venv
.venv/bin/pip install -r tools/requirements.txt
bash idf.sh -p /dev/cu.usbmodem1101 flash monitor
```

For updates, repeat the last command. When the home screen appears and the
log shows `klanktuin: ready: 350 words`, press **Ctrl+]** to exit the monitor.
If the watch won't connect, hold **BOOT** while plugging it in, release after
two seconds, and retry.

## Controls

| Action | How |
| --- | --- |
| Replay a sound or word | Tap the speaker or the BOUW picture. |
| Hear a single sound | Tap a LEES tile or a tile already placed in BOUW. |
| Return home | Tap the back arrow or swipe right during practice. |
| Open settings | Swipe left. Tap **GELUID** for volume or **LICHT** for brightness. |
| Cycle through practice, settings, and home | Press the upper button. |
| Sleep / wake | Press the lower button to sleep. Press either button to wake. |

After two wrong answers, a gold outline shows the next choice. In BOUW,
pause for 4.5 seconds to hear the next sound.

## Game breaks

By default, five minutes of active practice earns a two-minute game break.
The timer pauses when muted or after 30 seconds without input. Tap the three
dots in settings to change either duration.

Breaks rotate through six games. Finish your current attempt when time runs
out, or swipe right or press the upper button to resume practice early.
For untimed play, open settings and quickly tap the blank area below
**VERDER** three times to open **SPEELTUIN**.

## Optional Gemini voice tutor

After installation, close the serial monitor, activate the ESP-IDF Python
environment, and run this over USB with your serial port:

```sh
python tools/setup_voice.py --port /dev/cu.usbmodem1101
```

Enter your 2.4 GHz Wi-Fi details and a [Gemini API key](https://aistudio.google.com/apikey)
restricted to the Gemini API. The watch stores credentials **unencrypted**
across updates. Run the same command with `--clear` to remove them.

Hold the upper button for half a second, then speak in Dutch or English at
**SPREEK NU**. Pause to send your question. Tap the screen or press the lower
button to stop. The watch sends speech to Gemini and includes the current
word in LEES and BOUW. It doesn't save recordings or chat history on the watch.
