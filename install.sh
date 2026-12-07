#!/usr/bin/env bash
# Install Klanktuin on a Waveshare ESP32-S3-Touch-AMOLED-1.75 over USB
# (macOS / Linux).
#
#   ./install.sh                flash the newest build (build-idf/, else firmware/)
#   ./install.sh --build        rebuild with ESP-IDF first, then flash
#   ./install.sh --erase        wipe the whole flash first
#   ./install.sh --port /dev/ttyACM0
#   ./install.sh --monitor      open the serial monitor after flashing
#
# Needs python3; esptool is installed automatically the first time. A --build
# needs ESP-IDF 5.5.5 set up as described in README.md (idf.sh finds it).
set -euo pipefail
cd "$(dirname "$0")"

PORT=""
ERASE=0
BUILD=0
MONITOR=0
while [ $# -gt 0 ]; do
    case "$1" in
        --erase) ERASE=1 ;;
        --build) BUILD=1 ;;
        --monitor) MONITOR=1 ;;
        --port) PORT="${2:-}"; shift ;;
        -h|--help)
            sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *) echo "unknown option $1" >&2; exit 1 ;;
    esac
    shift
done

command -v python3 >/dev/null || { echo "python3 is needed (https://python.org)" >&2; exit 1; }
python3 -m esptool version >/dev/null 2>&1 || {
    echo "Installing esptool (one time) ..."
    python3 -m pip install --user --quiet esptool \
        || python3 -m pip install --user --quiet --break-system-packages esptool
}

if [ "$BUILD" = 1 ] || { [ ! -f build-idf/flash_args ] && [ ! -f firmware/manifest.json ]; }; then
    echo "Building Klanktuin ..."
    bash ./idf.sh build
fi

# esptool 5 spells its commands and options with dashes; 4 used underscores.
ESPTOOL_VERSION=$(python3 -m esptool version 2>/dev/null || true)
MAJOR=$(printf '%s\n' "$ESPTOOL_VERSION" | sed -n '1{s/[^0-9.]//g;p;}' | cut -d. -f1)
opt() { if [ "${MAJOR:-4}" -ge 5 ]; then echo "$1" | tr '_' '-'; else echo "$1"; fi; }

read_manifest() { python3 -c "import json,sys; m=json.load(open('firmware/manifest.json')); print($1)"; }

if [ -f build-idf/flash_args ]; then
    SOURCE="build-idf"
    CHIP="esp32s3"
    first_line=""
    IFS= read -r first_line < build-idf/flash_args || true
    read -r -a flags <<< "$first_line"
    MODE="dio"; FREQ="80m"; SIZE="32MB"
    for ((i = 0; i < ${#flags[@]}; i++)); do
        case "${flags[$i]}" in
            --flash_mode) MODE="${flags[$((i + 1))]}" ;;
            --flash_freq) FREQ="${flags[$((i + 1))]}" ;;
            --flash_size) SIZE="${flags[$((i + 1))]}" ;;
        esac
    done
    FILES=()
    line_number=0
    while IFS= read -r line; do
        line_number=$((line_number + 1))
        [ "$line_number" = 1 ] && continue
        [ -z "$line" ] && continue
        read -r offset file <<< "$line"
        FILES+=("$offset" "build-idf/$file")
    done < build-idf/flash_args
    VERSION="local build"
elif [ -f firmware/manifest.json ]; then
    SOURCE="firmware"
    VERSION=$(read_manifest "m['version']")
    SHA=$(read_manifest "m['sha']")
    CHIP=$(read_manifest "m['chip']")
    MODE=$(read_manifest "m['flash']['mode']")
    FREQ=$(read_manifest "m['flash']['freq']")
    SIZE=$(read_manifest "m['flash']['size']")
    FILES=()
    while IFS=$'\t' read -r offset file; do
        FILES+=("$offset" "firmware/$file")
    done < <(read_manifest "'\n'.join(f['offset']+'\t'+f['file'] for f in m['files'])")
    VERSION="$VERSION (build $SHA)"
else
    echo "No build-idf/flash_args or firmware/manifest.json found." >&2
    echo "Run ./install.sh --build, or build with: bash idf.sh build" >&2
    exit 1
fi

if [ "$SOURCE" = "build-idf" ]; then
    echo "Klanktuin installer - $VERSION from build-idf/"
    python3 tools/check_image.py --image build-idf/klanktuin.bin \
        --flash-args build-idf/flash_args
else
    echo "Klanktuin installer - $VERSION from firmware/"
fi

for ((i = 1; i < ${#FILES[@]}; i += 2)); do
    if [ ! -s "${FILES[$i]}" ]; then
        echo "Missing or empty flash image: ${FILES[$i]}" >&2
        exit 1
    fi
done

find_port() {
    for port in /dev/cu.usbmodem* /dev/ttyACM* /dev/ttyUSB*; do
        [ -e "$port" ] && { echo "$port"; return 0; }
    done
    return 0
}
if [ -z "$PORT" ]; then PORT=$(find_port); fi
if [ -z "$PORT" ]; then
    echo
    echo "Put the watch in install mode:"
    echo "  1. Unplug it."
    echo "  2. Hold the small BOOT button next to the USB port."
    echo "  3. Plug the USB cable into this computer, keep holding for 2 seconds, then let go."
    echo "Waiting for it ..."
    for _ in $(seq 1 240); do
        PORT=$(find_port)
        [ -n "$PORT" ] && break
        sleep 0.5
    done
    [ -n "$PORT" ] || { echo "No watch found. Check the cable (it must carry data) and try again." >&2; exit 1; }
fi
echo "Found the watch on $PORT"

COMMON=(--chip "$CHIP" --port "$PORT" --baud 921600
        --before "$(opt default_reset)" --after "$(opt hard_reset)")
if [ "$ERASE" = 1 ]; then
    echo "Erasing flash ..."
    python3 -m esptool "${COMMON[@]}" "$(opt erase_flash)"
fi
echo "Writing firmware ..."
python3 -m esptool "${COMMON[@]}" "$(opt write_flash)" \
    "$(opt --flash_mode)" "$MODE" \
    "$(opt --flash_freq)" "$FREQ" \
    "$(opt --flash_size)" "$SIZE" \
    "${FILES[@]}"
echo
echo "Done! The watch is restarting into Klanktuin."

if [ "$MONITOR" = 1 ]; then
    exec bash ./idf.sh -p "$PORT" monitor
fi
