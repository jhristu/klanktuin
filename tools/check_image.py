#!/usr/bin/env python3
"""Keep the app below both the next flash image and the 16 MiB boot limit."""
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
    offsets = []
    for line in args.flash_args.read_text().splitlines()[1:]:
        fields = line.split()
        if len(fields) == 2:
            offsets.append(int(fields[0], 0))
            if Path(fields[1]).name == args.image.name:
                offset = offsets[-1]
    if offset is None:
        print(f"check_image: {args.image.name} is not listed in {args.flash_args}",
              file=sys.stderr)
        return 1

    size = args.image.stat().st_size
    end = offset + size
    limit = min([LIMIT] + [addr for addr in offsets if addr > offset])
    if end > limit:
        print(
            f"check_image: {args.image.name} is {size} bytes at 0x{offset:x} and ends "
            f"at 0x{end:x}, past the 0x{limit:x} app limit by {end - limit} bytes.",
            file=sys.stderr,
        )
        return 1
    print(f"check_image: {size} bytes at 0x{offset:x}, ends at 0x{end:x}; "
          f"{limit - end} bytes below the app limit")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
