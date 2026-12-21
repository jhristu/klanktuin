#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
idf="${IDF_PATH:-$HOME/esp/esp-idf}/components"
tls="$idf/mbedtls/mbedtls"
json="$idf/json/cJSON"
out=build-host/voice
mkdir -p "$out"
flags=(-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -I"$json" -I"$tls/include")
cc "${flags[@]}" -c "$json/cJSON.c" -o "$out/json.o"
cc "${flags[@]}" -c "$tls/library/base64.c" -o "$out/base64.o"
c++ "${flags[@]}" -Wall -Wextra -Werror -std=c++17 -Imain tests/gemini_test.cpp \
    main/gemini.cpp "$out/json.o" "$out/base64.o" -o "$out/test"
"$out/test"
