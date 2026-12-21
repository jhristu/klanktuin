#!/usr/bin/env python3
"""Run the firmware's real model, decoder and renderer with ASan/UBSan on the host."""
from pathlib import Path
import subprocess
import sys
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
out = ROOT / "build-host"
out.mkdir(exist_ok=True)
subprocess.run([sys.executable, str(ROOT / "tools/build_content.py")], check=True)
sources = ["tests/host_test.cpp", "main/model.cpp", "main/ui.cpp", "main/maze.cpp", "main/arcade.cpp", "main/grand_prix.cpp", "main/penalty.cpp", "generated/content.cpp",
            "generated/music.cpp", "main/image_cache.cpp",
           "components/engine/gfx.cpp", "components/engine/font5x7.cpp"]
subprocess.run(["c++", "-std=c++17", "-g", "-O1", "-Wall", "-Wextra", "-Werror",
                "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                "-Itests/host", "-Imain", "-Icomponents/engine/include",
                *sources, "-lz", "-o", str(out / "test")], cwd=ROOT, check=True)
subprocess.run([str(out / "test"), str(ROOT / "generated/content.bin"), str(out),
                str(ROOT / "generated/music.bin")], check=True)
for path in out.glob("*.ppm"):
    Image.open(path).save(path.with_suffix(".png"))
print(f"Native renderer screenshots: {out}")
