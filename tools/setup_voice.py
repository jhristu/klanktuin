#!/usr/bin/env python3
"""Provision only the watch's voice partition using ESP-IDF 5.5's Python."""
import argparse
import getpass
import io
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from esp_idf_nvs_partition_gen import nvs_partition_gen as nvs

OFFSET = 0x1E00000
SIZE = 0x4000
ROOT = Path(__file__).resolve().parents[1]


def image(ssid, password, key):
    if not 1 <= len(ssid.encode()) <= 32 or '\0' in ssid:
        raise ValueError("Wi-Fi name must be 1–32 bytes.")
    if not 8 <= len(password.encode()) <= 63 or '\0' in password:
        raise ValueError("Use a 2.4 GHz Wi-Fi network with an 8–63 byte passphrase.")
    key = key.strip()
    if not re.fullmatch(r"[!-~]{20,640}", key):
        raise ValueError("Enter just the Gemini API key, without a label or spaces.")
    out = io.BytesIO()
    # The NVS writer adds a final reserved page.
    store = nvs.nvs_open(out, SIZE - 4096, nvs.Page.VERSION2)
    nvs.write_entry(store, "gemini", "namespace", "", "")
    for name, value in (("ssid", ssid), ("password", password), ("key", key)):
        nvs.write_entry(store, name, "data", "string", value)
    nvs.nvs_close(store)
    result = out.getvalue()
    if len(result) != SIZE:
        raise RuntimeError("Unexpected NVS image size.")
    return result


def secret(name, label):
    if name in os.environ:
        return os.environ.pop(name)
    if not sys.stdin.isatty():
        raise SystemExit(f"Missing {name}.")
    return getpass.getpass(label + ": ")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--clear", action="store_true", help="Remove stored voice credentials")
    args = parser.parse_args()
    payload = b'\xff' * SIZE if args.clear else image(
        secret("WIFI_SSID", "Wi-Fi name"), secret("WIFI_PASSWORD", "Wi-Fi password"),
        secret("GEMINI_API_KEY", "Gemini API key"))
    command = [sys.executable, "-m", "esptool", "--chip", "esp32s3",
               "--port", args.port, "--baud", "921600"]
    table = (ROOT / "build-idf/partition_table/partition-table.bin").read_bytes()
    with tempfile.TemporaryDirectory() as work:
        # A previous layout could use this offset for unrelated content.
        check = Path(work) / "table.bin"
        subprocess.run(command + ["read_flash", "0x8000", str(len(table)), str(check)], check=True)
        if check.read_bytes() != table or not any(
                row[:4] == b'\xaa\x50\x01\x02' and row[12:18] == b'voice\0'
                and int.from_bytes(row[4:8], "little") == OFFSET
                and int.from_bytes(row[8:12], "little") == SIZE
                for row in (table[i:i+32] for i in range(0, len(table), 32))):
            raise SystemExit("Install the matching voice firmware and partition table first.")
        with tempfile.NamedTemporaryFile(dir=work) as f:
            f.write(payload)
            f.flush()
            subprocess.run(command + ["write_flash", hex(OFFSET), f.name], check=True)
    print("Voice credentials cleared." if args.clear else "Voice configured. Hold the upper button to speak.")


if __name__ == "__main__":
    try:
        main()
    except ValueError as error:
        raise SystemExit(str(error)) from None
