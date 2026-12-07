#!/usr/bin/env python3
"""Reject an app image that runs past the ESP32-S3 bootloader's 16 MiB window."""
import argparse
import sys
from pathlib import Path

LIMIT = 0x1000000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--flash-args", type=Path, required=True)
    args = parser.parse_args()

    offset = None
    for line in args.flash_args.read_text().splitlines()[1:]:
        fields = line.split()
        if len(fields) == 2 and Path(fields[1]).name == args.image.name:
            offset = int(fields[0], 0)
            break
    if offset is None:
        print(f"check_image: {args.image.name} is not listed in {args.flash_args}",
              file=sys.stderr)
        return 1

    size = args.image.stat().st_size
    end = offset + size
    if end > LIMIT:
        print(
            f"check_image: {args.image.name} is {size} bytes at 0x{offset:x} and ends "
            f"at 0x{end:x}, past the 0x{LIMIT:x} limit of the ESP32-S3 bootloader "
            f"(24-bit flash reads), by {end - LIMIT} bytes.",
            file=sys.stderr,
        )
        return 1
    print(f"check_image: {size} bytes at 0x{offset:x}, ends at 0x{end:x}; "
          f"{LIMIT - end} bytes below the 16 MiB boot limit")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
