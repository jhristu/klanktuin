#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
export IDF_PATH="${IDF_PATH:-$HOME/esp/esp-idf}"
if ! command -v idf.py >/dev/null 2>&1; then
    if [[ -x /opt/homebrew/opt/python@3.13/libexec/bin/python3 ]]; then
        export PATH="/opt/homebrew/opt/python@3.13/libexec/bin:$PATH"
    fi
    source "$IDF_PATH/export.sh" >/dev/null
fi
# Generate with the pinned Pillow environment; IDF's Python stays independent.
# WAVs are review-only and never packed into the firmware.
"$ROOT/.venv/bin/python" "$ROOT/tools/build_content.py" --wav
exec idf.py -C "$ROOT" -B "$ROOT/build-idf" "$@"
