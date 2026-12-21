#!/usr/bin/env python3
"""Bake the arcade plates with a locally installed Pixelcore skill."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread

from PIL import Image, ImageChops


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PLATES = ("court", "ball", "shooter0", "shooter1", "shooter2", "echo",
          "echo-green", "echo-red", "echo-blue", "echo-amber", "echo-good")
MAZE_PLATES = ("maze-back", "maze-floor", "maze-row-27", "maze-row-35",
               "maze-column-27", "maze-column-35", "maze-trap-8", "maze-trap-11",
               "maze-start-7", "maze-start-9", "maze-goal",
               *(f"maze-marble-{r}" for r in range(1, 8)))
PADS = ("echo-green", "echo-red", "echo-blue", "echo-amber")
CABINET_PLATES = ("picker", "settings")
INTRO_PLATES = ("break-intro",)


class QuietHandler(SimpleHTTPRequestHandler):
    def log_request(self, code="-", size="-"):
        if code != 200:
            super().log_request(code, size)


def changed_pixels(before, after):
    r, g, b = ImageChops.difference(before, after).split()
    return ImageChops.lighter(r, ImageChops.lighter(g, b)).point([0] + [255] * 255)


def echo_region(name, size):
    """Keep note light within its playable wedge and success light on the hub."""
    pad = PADS.index(name) if name in PADS else None
    bounds = bytearray()
    for y in range(size[1]):
        for x in range(size[0]):
            dx, dy = 4*x - 464, 4*y - 464
            radius_squared = dx*dx + dy*dy
            if pad is None:
                visible = radius_squared <= 152**2
            else:
                direction = (0 if dy < 0 else 2) if abs(dy) > abs(dx) else (1 if dx > 0 else 3)
                visible = (direction == pad and 180**2 <= radius_squared <= 450**2
                           and abs(abs(dx) - abs(dy)) >= 18)
            bounds.append(255 if visible else 0)
    return Image.frombytes("L", size, bytes(bounds))


def save_overlay(output, name, art, mask):
    if name.startswith("echo-"):
        mask = ImageChops.multiply(mask, echo_region(name, art.size))
    result = Image.new("RGBA", art.size)
    result.paste(art, mask=mask)
    if not result.getbbox():
        raise ValueError(f"{name}: empty overlay")
    result.save(output / f"{name}.png", optimize=True)


def export(skill, work, output, plates):
    for name in ("index.html", "arcade.js", "maze.js", "picker.js"):
        shutil.copyfile(HERE / name, work / name)
    shutil.copytree(skill / "assets/engine", work / "engine")
    handler = partial(QuietHandler, directory=work)
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
        thread = Thread(target=server.serve_forever)
        thread.start()
        try:
            url = f"http://127.0.0.1:{server.server_port}/index.html"
            command = ["node", str(skill / "scripts/shot.mjs"), url,
                       "--t", "0", "--strict", "--out", str(work / "bake.png")]
            for name in plates:
                command.extend(("--vary", f"{name}=plate={name}"))
            subprocess.run(command, cwd=work, check=True)
        finally:
            server.shutdown()
            thread.join()

    def frame(name):
        image = Image.open(work / f"bake_{name}.png").convert("RGB")
        if image.size != (233, 233):
            raise ValueError(f"{name}: expected one 233×233 frame at 1×")
        return image

    output.mkdir(parents=True, exist_ok=True)
    echo = frame("echo") if "echo" in plates else None
    picker = frame("picker") if "picker" in plates else None
    for name in plates:
        art = frame(name)
        if name.startswith("echo-"):
            # Only replace changed pixels; text and other pads need no separate copy.
            mask = changed_pixels(echo, art)
        elif name == "settings":
            # Share the surround and marquee with the game picker in flash.
            mask = changed_pixels(picker, art)
        elif name not in ("court", "echo", "maze-back", "picker", *INTRO_PLATES):
            mask = changed_pixels(Image.new("RGB", art.size, art.getpixel((0, 0))), art)
        else:
            art.save(output / f"{name}.png", optimize=True)
            continue
        save_overlay(output, name, art, mask)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--skill", type=Path, default=Path.home() / ".agents/skills/pixelcore")
    parser.add_argument("--output", type=Path, default=ROOT / "content/arcade_art")
    parser.add_argument("--temp-dir", type=Path, help="parent directory for the temporary capture")
    parser.add_argument("--game", choices=("all", "knikkers", "picker", "intro"), default="all")
    args = parser.parse_args()
    with TemporaryDirectory(prefix="klanktuin-art-", dir=args.temp_dir) as directory:
        plates = {"all": PLATES + MAZE_PLATES + CABINET_PLATES + INTRO_PLATES,
                  "knikkers": MAZE_PLATES, "picker": CABINET_PLATES, "intro": INTRO_PLATES}[args.game]
        export(args.skill.expanduser().resolve(), Path(directory), args.output.resolve(), plates)
