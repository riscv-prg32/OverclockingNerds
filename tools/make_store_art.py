#!/usr/bin/env python3
"""Store icon (64x64) and screenshot (320x200) from real QEMU captures.

    tools/make_store_art.py build/qemu-preview assets/store \
        [--screenshot rivals] [--icon rivals --at 167 130]

The screenshot is a capture as it is (the 320x200 game area the firmware
keeps). The icon is a 32x32 crop of a capture centred on --at, scaled 2x
with nearest-neighbour so the pixels stay crisp. --icon none keeps the
current icon (a crop position only fits the run it was chosen from).
"""
import argparse
from pathlib import Path

from PIL import Image


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("captures", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--screenshot", default="rivals")
    ap.add_argument("--icon", default="rivals", help="capture to crop the icon from; 'none' keeps the icon")
    ap.add_argument("--at", type=int, nargs=2, default=(167, 130), metavar=("X", "Y"))
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    shot = Image.open(a.captures / f"{a.screenshot}.png").convert("RGB")
    assert shot.size == (320, 200), shot.size
    shot.save(a.out / "screenshot.png", optimize=True)
    if a.icon == "none":
        print(f"{a.out / 'screenshot.png'} from {a.screenshot}; icon kept")
        return 0
    src = Image.open(a.captures / f"{a.icon}.png").convert("RGB")
    x, y = a.at
    x = max(16, min(src.width - 16, x))
    y = max(16, min(src.height - 16, y))
    icon = src.crop((x - 16, y - 16, x + 16, y + 16)).resize((64, 64), Image.NEAREST)
    icon.save(a.out / "icon.png", optimize=True)
    print(f"{a.out / 'screenshot.png'} from {a.screenshot}, {a.out / 'icon.png'} from {a.icon} at {x},{y}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
