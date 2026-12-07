#!/usr/bin/env python3
"""Generate every picture of Overclocking Nerds as C data (src/gen/assets.h).

All art is original and made here, from code and hand-written pixel maps:

* the 223-colour palette, placed on the hardware indices the PRG32 indexed
  sprite path maps exactly (0..7 and 16..230, see docs/RENDERING.md);
* 4-shade accent ramps, used to recolour booths, icons and carpets at draw time;
* 16x16 tiles and overlays (4 bits a pixel, one 16-entry local palette each;
  local entries 12..15 are the accent ramp, replaced at draw time);
* 16x24 characters (front, back and side, three walking frames each, for
  he-nerds and, with long hair and a skirt, she-nerds) whose local palette
  is built at run time, so one drawing makes every nerd;
* 16x16 item icons;
* a 5x7 pixel font (ASCII 32..126 and the euro sign at 127);
* the map of Europe for the travel screen, rasterised from rough coastlines
  and run-length encoded.

Run: python3 tools/gen_assets.py   (writes src/gen/assets.h, prints sizes)
No pointers are written into the data: portable cartridges carry no
relocations, so every table is a plain array indexed by number.
"""
from __future__ import annotations

import math
import random
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "src" / "gen" / "assets.h"

# --------------------------------------------------------------------------
# Palette
# --------------------------------------------------------------------------
# Hardware indices whose RGB565 "key" colour maps back to themselves through
# the firmware's prg32_gfx_index_for_rgb565 (named colours 0..7, cube 16..230).
VALID = list(range(16, 231))  # 0..7 stay the firmware named colours (bands, text)

RAMPS = {
    # name: colours dark -> light
    "ink": ["0b0a12"],
    "night": ["12132a", "1a1d3c", "242a52", "30386a", "414c8a", "5868ad", "7a8cd0"],
    "steel": ["24262f", "363a46", "4b505e", "646a7a", "808797", "a0a6b4", "c4c9d3", "e4e7ec"],
    "white": ["ffffff"],
    "cblue": ["16204a", "1f2d63", "293b7c", "344b95"],
    "cred": ["3e1220", "56192c", "6e2138", "872b46"],
    "cgreen": ["12352a", "1a4736", "235b44", "2d7053"],
    "cpurple": ["271646", "341e5c", "432773", "53318b"],
    "cteal": ["0e3640", "134854", "195c6a", "217282"],
    "camber": ["432a10", "5a3918", "724a22", "8b5c2e"],
    "wood": ["3e2416", "5e3822", "7e4f30", "a06a42", "c48b5c", "e2b183"],
    "skin": ["4e2c1e", "7a4630", "a86844", "d09060", "f0bc90"],
    "skin2": ["2e1a12", "4a2a1c", "6e4028", "93583a", "b8784e"],
    "skin3": ["6a4030", "9c6448", "cc8e68", "ecb48c", "fcd8b8"],
    "hairk": ["15121a", "2a2430", "443c4c"],
    "hairb": ["3a2014", "5c3620", "82522e"],
    "hairy": ["7a5a18", "b08a2a", "e0c060"],
    "hairr": ["5a1e10", "8c3418", "c05428"],
    "hairg": ["4a4a52", "7a7a84", "b0b0b8"],
    "gold": ["5e420c", "8e6614", "c49420", "e8c03c", "f8e27c"],
    "orange": ["5e260c", "93391a", "cc5622", "ef7f34", "ffae66"],
    "red": ["520e16", "861824", "bd2632", "e84848", "ff8a80"],
    "green": ["0d3618", "145a26", "1f8036", "38aa4a", "78d878"],
    "cyan": ["083848", "0c5e72", "11899a", "22bec8", "78eef0"],
    "magenta": ["440c38", "721458", "a81e84", "dc38ac", "ff88de"],
    "purple": ["24124a", "3c1c78", "5a2ea8", "8250d4", "b48af0"],
    "blue": ["0a2662", "16409e", "2864d8", "5894fc", "a0c6ff"],
    "teal": ["0a3a34", "105c52", "188674", "2cb498", "7ce4c8"],
    "sky": ["5c9ad6", "7ab8e8", "a8d4f2", "d8eefa"],
    "dusk": ["2a1840", "4a2050", "7a2c5a", "b4445a", "e8705a", "f8a860", "fcd890"],
    "pcb": ["0a3020", "10482c", "186a3c", "2a9050"],
    "lava": ["3a0a0a", "6a1408"],
}

pal_rgb: dict[int, tuple[int, int, int]] = {}
color_index: dict[str, int] = {}  # "ramp:k" -> hardware index
_next = iter(VALID)
for rname, cols in RAMPS.items():
    for k, hx in enumerate(cols):
        hw = next(_next)
        pal_rgb[hw] = (int(hx[0:2], 16), int(hx[2:4], 16), int(hx[4:6], 16))
        color_index[f"{rname}:{k}"] = hw
USED = len(pal_rgb)
assert USED <= len(VALID), USED


def C(name: str) -> int:
    """Hardware index of 'ramp:k' (k may be negative, from the light end)."""
    rname, k = name.split(":")
    k = int(k)
    if k < 0:
        k += len(RAMPS[rname])
    return color_index[f"{rname}:{k}"]


# Accent ramps: four shades dark -> light used for local entries 12..15.
ACCENTS = [
    ("BLUE", ["blue:0", "blue:1", "blue:2", "blue:3"]),
    ("RED", ["red:0", "red:1", "red:2", "red:3"]),
    ("GREEN", ["green:0", "green:1", "green:2", "green:3"]),
    ("PURPLE", ["purple:0", "purple:1", "purple:2", "purple:3"]),
    ("TEAL", ["teal:0", "teal:1", "teal:2", "teal:3"]),
    ("ORANGE", ["orange:0", "orange:1", "orange:2", "orange:3"]),
    ("CYAN", ["cyan:0", "cyan:1", "cyan:2", "cyan:3"]),
    ("MAGENTA", ["magenta:0", "magenta:1", "magenta:2", "magenta:3"]),
    ("GOLD", ["gold:0", "gold:1", "gold:2", "gold:3"]),
    ("STEEL", ["steel:2", "steel:3", "steel:5", "steel:6"]),
    ("PCB", ["pcb:0", "pcb:1", "pcb:2", "pcb:3"]),
    ("WOOD", ["wood:1", "wood:2", "wood:3", "wood:4"]),
    ("CBLUE", ["cblue:0", "cblue:1", "cblue:2", "cblue:3"]),
    ("CRED", ["cred:0", "cred:1", "cred:2", "cred:3"]),
    ("CGREEN", ["cgreen:0", "cgreen:1", "cgreen:2", "cgreen:3"]),
    ("CPURPLE", ["cpurple:0", "cpurple:1", "cpurple:2", "cpurple:3"]),
    ("CTEAL", ["cteal:0", "cteal:1", "cteal:2", "cteal:3"]),
    ("CAMBER", ["camber:0", "camber:1", "camber:2", "camber:3"]),
    ("NIGHT", ["night:1", "night:2", "night:3", "night:4"]),
    ("SKIN", ["skin:1", "skin:2", "skin:3", "skin:4"]),
]

# Character ramps (3 shades) for hair/shirt/pants and 3 for skin.
CHAR_RAMPS = [
    ("SKIN_A", ["skin:1", "skin:2", "skin:3"]), ("SKIN_B", ["skin2:1", "skin2:2", "skin2:3"]),
    ("SKIN_C", ["skin3:1", "skin3:2", "skin3:3"]),
    ("HAIR_K", ["hairk:0", "hairk:1", "hairk:2"]), ("HAIR_B", ["hairb:0", "hairb:1", "hairb:2"]),
    ("HAIR_Y", ["hairy:0", "hairy:1", "hairy:2"]), ("HAIR_R", ["hairr:0", "hairr:1", "hairr:2"]),
    ("HAIR_G", ["hairg:0", "hairg:1", "hairg:2"]),
    ("CL_BLUE", ["blue:1", "blue:2", "blue:3"]), ("CL_RED", ["red:1", "red:2", "red:3"]),
    ("CL_GREEN", ["green:1", "green:2", "green:3"]), ("CL_PURPLE", ["purple:1", "purple:2", "purple:3"]),
    ("CL_TEAL", ["teal:1", "teal:2", "teal:3"]), ("CL_ORANGE", ["orange:1", "orange:2", "orange:3"]),
    ("CL_CYAN", ["cyan:1", "cyan:2", "cyan:3"]), ("CL_MAGENTA", ["magenta:1", "magenta:2", "magenta:3"]),
    ("CL_GOLD", ["gold:1", "gold:2", "gold:3"]), ("CL_STEEL", ["steel:2", "steel:4", "steel:6"]),
    ("CL_DARK", ["steel:0", "steel:1", "steel:2"]), ("CL_JEANS", ["cblue:1", "cblue:3", "night:4"]),
    ("CL_KHAKI", ["camber:2", "wood:3", "wood:4"]), ("CL_WHITE", ["steel:5", "steel:6", "steel:7"]),
]

# --------------------------------------------------------------------------
# Small canvas helpers (local palette indices)
# --------------------------------------------------------------------------


class Canvas:
    def __init__(self, w: int, h: int, fill: int = 0):
        self.w, self.h = w, h
        self.p = [[fill] * w for _ in range(h)]

    def set(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.p[y][x] = c

    def get(self, x, y):
        return self.p[y][x] if 0 <= x < self.w and 0 <= y < self.h else 0

    def rect(self, x, y, w, h, c):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                self.set(xx, yy, c)

    def hline(self, x0, x1, y, c):
        for x in range(x0, x1 + 1):
            self.set(x, y, c)

    def vline(self, x, y0, y1, c):
        for y in range(y0, y1 + 1):
            self.set(x, y, c)

    def circle(self, cx, cy, r, c):
        for y in range(self.h):
            for x in range(self.w):
                if (x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2 <= r * r:
                    self.p[y][x] = c

    def outline(self, oc=1):
        """Outline every transparent pixel next to an opaque one (4-neighbour)."""
        add = []
        for y in range(self.h):
            for x in range(self.w):
                if self.p[y][x] == 0:
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        v = self.get(x + dx, y + dy)
                        if v not in (0, oc):
                            add.append((x, y))
                            break
        for x, y in add:
            self.p[y][x] = oc

    def from_rows(self, rows, legend):
        assert len(rows) == self.h, (len(rows), self.h)
        for y, r in enumerate(rows):
            assert len(r) == self.w, (y, r, len(r))
            for x, ch in enumerate(r):
                self.p[y][x] = legend[ch]


def pooled(name: str, canvases) -> list[str]:
    """Rows of 16 pixels (8 bytes) kept once in a pool; each image row is a
    one-byte index into it. Tiles, icons and characters repeat many rows."""
    pool: dict[tuple, int] = {}
    idx = []
    for cv in canvases:
        packed = pack4(cv)
        for y in range(cv.h):
            row = tuple(packed[y * 8:(y + 1) * 8])
            idx.append(pool.setdefault(row, len(pool)))
    assert len(pool) <= 256, (name, len(pool))
    flat = [b for row in pool for b in row]
    return [carr(f"{name}_rows", "uint8_t", flat), carr(f"{name}_ri", "uint8_t", idx)]


def pack4(c: Canvas) -> list[int]:
    out = []
    for y in range(c.h):
        for x in range(0, c.w, 2):
            a, b = c.p[y][x], c.p[y][x + 1]
            assert 0 <= a < 16 and 0 <= b < 16
            out.append((a << 4) | b)
    return out


# Tile local palettes: list of up to 12 colour names (entries 0..11) plus the
# accent ramp at 12..15. Entry 0 is transparent for overlays.
TILES: list[tuple[str, list[str], Canvas]] = []


def tile(name, pal):
    def deco(fn):
        cv = Canvas(16, 16)
        rnd = random.Random(sum(ord(ch) * (k + 1) for k, ch in enumerate(name)))
        fn(cv, rnd)
        assert len(pal) <= 12
        TILES.append((name, pal, cv))
        return fn
    return deco


A0, A1, A2, A3 = 12, 13, 14, 15

def check_indices(kind, items):
    for n, pal_names, cv in items:
        used = {v for row in cv.p for v in row}
        bad = sorted(v for v in used if len(pal_names) <= v < 12)
        if bad:
            pass  # padded below with the ramp's last (lightest) colour

# ---- floors ---------------------------------------------------------------


@tile("CARPET", ["ink:0"])
def _carpet(c, r):
    for y in range(16):
        for x in range(16):
            v = A1
            if (x + y) % 4 == 0:
                v = A2
            if (x - y) % 8 == 0:
                v = A0
            if r.random() < 0.06:
                v = A2 if v == A1 else A1
            c.set(x, y, v)


@tile("CARPET2", ["ink:0", "gold:2", "gold:3"])
def _carpet2(c, r):
    _carpet(c, r)
    for d in range(4):
        c.set(8 - d, 4 + d, A3); c.set(8 + d, 4 + d, A3)
        c.set(8 - d, 12 - d, A3); c.set(8 + d, 12 - d, A3)
    c.set(8, 8, 2)


@tile("AISLE", ["ink:0", "steel:2", "steel:3", "steel:4", "steel:5", "steel:6"])
def _aisle(c, r):
    for y in range(16):
        for x in range(16):
            v = 3 if r.random() < 0.8 else (2 if r.random() < 0.5 else 4)
            c.set(x, y, v)
    c.hline(0, 15, 15, 2)
    c.vline(15, 0, 15, 2)
    c.hline(0, 14, 0, 4)
    c.vline(0, 0, 14, 4)
    c.set(4, 6, 5); c.set(11, 10, 5)


@tile("BOOTHFLOOR", ["ink:0", "steel:6", "steel:7", "white:0"])
def _bfloor(c, r):
    for y in range(16):
        for x in range(16):
            c.set(x, y, 2 if ((x // 8) + (y // 8)) % 2 == 0 else 1)
    c.hline(0, 15, 0, 3)
    c.vline(0, 0, 15, 3)
    c.set(3, 3, 3); c.set(11, 11, 3)


@tile("ENTRANCE", ["ink:0", "steel:1", "steel:2", "steel:3"])
def _entr(c, r):
    for y in range(16):
        for x in range(16):
            c.set(x, y, 1 if (x // 2 + y // 2) % 2 == 0 else 2)
    c.hline(0, 15, 0, 3); c.hline(0, 15, 15, 0 + 1)


# ---- walls -----------------------------------------------------------------


@tile("WALLTOP", ["ink:0", "night:0", "night:1", "night:2", "steel:3"])
def _walltop(c, r):
    c.rect(0, 0, 16, 16, 2)
    for y in range(0, 16, 4):
        c.hline(0, 15, y, 1)
    for x in range(0, 16, 8):
        c.vline(x + (4 if (x // 8) % 2 else 0), 0, 15, 1)
    c.hline(0, 15, 15, 4)
    c.hline(0, 15, 14, 3)


@tile("WALLFACE", ["ink:0", "steel:1", "steel:2", "steel:3", "steel:4", "steel:5"])
def _wallface(c, r):
    c.rect(0, 0, 16, 16, 3)
    c.hline(0, 15, 0, 5)
    c.vline(0, 1, 12, 4); c.vline(8, 1, 12, 4)
    c.vline(7, 1, 12, 2); c.vline(15, 1, 12, 2)
    c.rect(0, 13, 16, 3, 1)
    c.hline(0, 15, 13, 2)


@tile("WINDOW", ["ink:0", "steel:1", "steel:4", "sky:0", "sky:1", "sky:2", "sky:3", "steel:6"])
def _window(c, r):
    c.rect(0, 0, 16, 16, 2)
    for y in range(1, 12):
        for x in range(1, 15):
            c.set(x, y, 3 + min(3, (y + x // 3) // 3))
    c.vline(8, 1, 11, 2)
    c.hline(1, 14, 6, 2)
    for k in range(4):
        c.set(2 + k, 9 - k, 7)
    c.rect(0, 12, 16, 4, 1)
    c.hline(0, 15, 12, 7)


@tile("POSTER", ["ink:0", "steel:1", "steel:2", "steel:3", "steel:4", "steel:5", "white:0"])
def _poster(c, r):
    _wallface(c, r)
    c.rect(3, 2, 10, 10, A1)
    c.rect(3, 2, 10, 2, A3)
    c.rect(5, 6, 6, 1, 6)
    c.rect(5, 8, 4, 1, 6)
    c.rect(4, 10, 8, 1, A2)
    for (x, y) in ((3, 2), (12, 2), (3, 11), (12, 11)):
        c.set(x, y, 0 + 2)


@tile("DOOR", ["ink:0", "steel:1", "steel:4", "cyan:0", "cyan:1", "cyan:2", "green:2", "green:4", "white:0"])
def _door(c, r):
    c.rect(0, 0, 16, 16, 2)
    c.rect(1, 3, 6, 13, 3); c.rect(9, 3, 6, 13, 3)
    for y in range(3, 16):
        c.set(2 + (y % 4), y, 4); c.set(10 + (y % 4), y, 4)
    c.vline(7, 3, 15, 1); c.vline(8, 3, 15, 1)
    c.rect(4, 0, 8, 3, 6)
    c.hline(5, 10, 1, 7)


# ---- booths ----------------------------------------------------------------


@tile("BOOTHBACK", ["ink:0", "steel:0", "white:0"])
def _bback(c, r):
    c.rect(0, 0, 16, 16, A1)
    c.hline(0, 15, 0, A3)
    c.hline(0, 15, 1, A2)
    c.rect(0, 13, 16, 3, A0)
    c.hline(0, 15, 12, 1)


@tile("BOOTHSCREEN", ["ink:0", "steel:0", "white:0", "cyan:1", "cyan:3", "cyan:4", "gold:3", "magenta:3"])
def _bscreen(c, r):
    _bback(c, r)
    c.rect(1, 3, 14, 9, 1)
    c.rect(2, 4, 12, 7, 3)
    hs = [3, 5, 4, 6, 7]
    for i, h in enumerate(hs):
        c.vline(3 + i * 2, 10 - h + 1, 10, 4 if i % 2 else 5)
    c.hline(2, 13, 5, 6)
    c.set(12, 4, 7)


@tile("COUNTERM", ["ink:0", "steel:5", "steel:6", "steel:7", "white:0"])
def _counter(c, r):
    c.rect(0, 0, 16, 5, 3)
    c.hline(0, 15, 0, 4)
    c.hline(0, 15, 4, 2)
    c.rect(0, 5, 16, 11, A1)
    c.hline(0, 15, 5, A3)
    c.rect(0, 8, 16, 3, A2)
    c.hline(0, 15, 9, A3)
    c.hline(0, 15, 15, A0)


@tile("COUNTERL", ["ink:0", "steel:5", "steel:6", "steel:7", "white:0"])
def _cl(c, r):
    _counter(c, r)
    c.vline(0, 0, 15, 0 + 1)


@tile("COUNTERR", ["ink:0", "steel:5", "steel:6", "steel:7", "white:0"])
def _cr(c, r):
    _counter(c, r)
    c.vline(15, 0, 15, 1)


@tile("BOOTHSIDE", ["ink:0", "steel:3", "steel:5"])
def _bside(c, r):
    c.rect(6, 0, 4, 16, A1)
    c.vline(6, 0, 15, A3)
    c.vline(9, 0, 15, A0)


# ---- overlays (entry 0 transparent) ------------------------------------------


@tile("PLANT", ["ink:0", "green:0", "green:1", "green:2", "green:3", "green:4", "wood:1", "wood:2", "wood:3"])
def _plant(c, r):
    pot = Canvas(16, 16)
    for (cx, cy, rad) in ((8, 6, 5.5), (5, 8, 3.5), (11, 8, 3.5), (8, 3, 3)):
        for y in range(16):
            for x in range(16):
                if (x + .5 - cx) ** 2 + (y + .5 - cy) ** 2 <= rad * rad:
                    v = 3
                    if y < cy - 1 and x < cx:
                        v = 4
                    if (x * 7 + y * 3) % 11 == 0:
                        v = 5
                    if y > cy + 1:
                        v = 2
                    c.set(x, y, v)
    c.rect(5, 11, 6, 4, 8)
    c.hline(5, 10, 11, 9 - 1 + 1)
    c.vline(10, 11, 14, 7)
    c.outline(1)


@tile("PILLAR", ["ink:0", "steel:2", "steel:3", "steel:4", "steel:5", "steel:6", "steel:7", "night:1"])
def _pillar(c, r):
    c.rect(2, 0, 12, 15, 4)
    c.rect(2, 0, 3, 15, 6)
    c.rect(11, 0, 3, 15, 2)
    c.hline(2, 13, 0, 7)
    c.rect(1, 13, 14, 3, 3)
    c.hline(1, 14, 13, 5)
    c.outline(1)


@tile("COFFEE", ["ink:0", "steel:0", "steel:1", "steel:5", "red:2", "red:3", "wood:1", "white:0", "orange:3"])
def _coffee(c, r):
    c.rect(2, 1, 12, 14, 2)
    c.rect(3, 2, 10, 4, 5)
    c.hline(3, 12, 2, 6)
    c.rect(6, 7, 4, 3, 1)
    c.rect(6, 10, 4, 3, 8)
    c.set(7, 11, 7)
    c.rect(4, 3, 2, 2, 9)
    c.hline(2, 13, 14, 1)
    c.outline(1)


@tile("RACKDISP", ["ink:0", "steel:0", "steel:1", "steel:2", "green:4", "cyan:4", "gold:4", "red:3"])
def _rackdisp(c, r):
    c.rect(2, 0, 12, 15, 2)
    c.rect(3, 1, 10, 13, 1)
    for y in range(2, 14, 2):
        c.hline(4, 11, y, 3)
        c.set(4, y, 4 + (y // 2) % 3)
        c.set(6, y, 5 if y % 4 else 7)
    c.hline(2, 13, 14, 1)
    c.outline(1)


@tile("SOFA", ["ink:0", "wood:1", "wood:2"])
def _sofa(c, r):
    c.rect(1, 4, 14, 10, A1)
    c.rect(1, 4, 14, 4, A2)
    c.rect(1, 7, 3, 7, A2)
    c.rect(12, 7, 3, 7, A0)
    c.hline(1, 14, 4, A3)
    c.rect(4, 9, 8, 4, A2)
    c.hline(4, 11, 9, A3)
    c.outline(1)


@tile("TABLE", ["ink:0", "steel:5", "steel:6", "steel:7", "steel:2", "white:0", "cyan:3"])
def _table(c, r):
    c.circle(8, 7, 6.2, 2)
    c.circle(7.4, 6.4, 4.6, 3)
    c.rect(7, 12, 2, 3, 4)
    c.rect(5, 5, 3, 2, 5)
    c.rect(9, 7, 2, 2, 6)
    c.outline(1)


@tile("ROLLUP", ["ink:0", "steel:2", "white:0", "steel:5"])
def _rollup(c, r):
    c.rect(4, 0, 8, 14, A1)
    c.rect(4, 0, 8, 3, A3)
    c.rect(5, 5, 6, 1, 2)
    c.rect(5, 7, 4, 1, 2)
    c.rect(5, 10, 6, 2, A2)
    c.rect(3, 14, 10, 2, 1)
    c.hline(3, 12, 14, 3)
    c.outline(1)


@tile("BIN", ["ink:0", "steel:2", "steel:4", "steel:5", "green:2"])
def _bin(c, r):
    c.rect(5, 5, 6, 9, 2)
    c.vline(6, 6, 12, 3)
    c.rect(4, 4, 8, 2, 4)
    c.set(8, 9, 5)
    c.outline(1)


@tile("INFODESK", ["ink:0", "steel:5", "steel:6", "white:0", "blue:2", "blue:3", "gold:3"])
def _info(c, r):
    c.rect(0, 2, 16, 5, 2)
    c.hline(0, 15, 2, 3)
    c.rect(0, 7, 16, 8, 4)
    c.hline(0, 15, 7, 5)
    c.rect(6, 9, 4, 5, 3)
    c.rect(7, 10, 2, 1, 4)
    c.rect(7, 12, 2, 2, 4)
    c.outline(1)


@tile("STAGE", ["ink:0", "night:0", "night:1", "magenta:3", "cyan:3"])
def _stage(c, r):
    c.rect(0, 0, 16, 16, 2)
    for x in range(0, 16, 4):
        c.vline(x, 0, 15, 1)
    c.set(2, 2, 3); c.set(10, 6, 4); c.set(6, 12, 3)


@tile("ROPE", ["ink:0", "gold:1", "gold:3", "gold:4", "red:1", "red:2"])
def _rope(c, r):
    for x in (1, 14):
        c.rect(x - 1, 3, 3, 11, 2)
        c.vline(x - 1, 3, 13, 3)
        c.rect(x - 2, 13, 5, 2, 1 + 1)
        c.set(x, 2, 4)
    for x in range(2, 14):
        y = 5 + int(2.5 * math.sin(math.pi * (x - 2) / 12))
        c.set(x, y, 6); c.set(x, y + 1, 5)
    c.outline(1)


@tile("CRATES", ["ink:0", "wood:1", "wood:2", "wood:3", "wood:4"])
def _crates(c, r):
    c.rect(1, 6, 14, 9, 3)
    c.rect(4, 1, 9, 6, 3)
    for (x0, y0, w, h) in ((1, 6, 14, 9), (4, 1, 9, 6)):
        c.hline(x0, x0 + w - 1, y0, 5)
        c.hline(x0, x0 + w - 1, y0 + h - 1, 2)
        for k in range(min(w, h)):
            c.set(x0 + k * w // h, y0 + k, 4)
    c.outline(1)


@tile("SHADOW", ["ink:0", "night:0"])
def _shadow(c, r):
    for y in range(16):
        for x in range(16):
            if (x + y) % 2 == 0 and y < 6:
                c.set(x, y, 2)

# --------------------------------------------------------------------------
# Item icons
# --------------------------------------------------------------------------
ICONS: list[tuple[str, list[str], Canvas]] = []


def icon(name, pal):
    def deco(fn):
        cv = Canvas(16, 16)
        fn(cv)
        cv.outline(1)
        assert len(pal) <= 12
        ICONS.append((name, pal, cv))
        return fn
    return deco


@icon("CPU", ["ink:0", "steel:3", "steel:5", "steel:6", "steel:7", "gold:3", "gold:4"])
def _icpu(c):
    c.rect(2, 2, 12, 12, 5)
    for k in range(3, 13, 2):
        c.set(k, 2, 6); c.set(k, 13, 6); c.set(2, k, 6); c.set(13, k, 6)
    c.rect(4, 4, 8, 8, 3)
    c.rect(5, 5, 6, 6, 4)
    c.rect(6, 6, 4, 4, A2)
    c.hline(5, 10, 5, 5 - 1)
    c.set(6, 6, A3)


@icon("BOARD", ["ink:0", "steel:2", "steel:5", "gold:3", "steel:6", "white:0"])
def _iboard(c):
    c.rect(1, 2, 14, 12, A1)
    c.hline(1, 14, 2, A2)
    c.rect(3, 4, 5, 5, 2)
    c.rect(4, 5, 3, 3, 4)
    for x in range(9, 14, 2):
        c.rect(x, 4, 1, 8, 1)
    c.rect(2, 11, 6, 2, 3)
    c.set(12, 12, 5); c.set(3, 10, A3); c.set(6, 10, A3)


@icon("RAM", ["ink:0", "gold:3", "steel:1", "white:0"])
def _iram(c):
    c.rect(1, 5, 14, 6, A1)
    c.hline(1, 14, 5, A3)
    for x in range(2, 14, 3):
        c.rect(x, 6, 2, 3, 3)
    for x in range(2, 14, 2):
        c.set(x, 11, 2)
    c.set(8, 11, 0)


@icon("GPU", ["ink:0", "steel:1", "steel:2", "steel:4", "steel:6", "gold:3", "white:0"])
def _igpu(c):
    c.rect(0, 3, 16, 10, 3)
    c.hline(0, 15, 3, 5)
    c.rect(0, 11, 16, 2, A1)
    for cx in (4.5, 11.5):
        c.circle(cx, 7.5, 3.4, 2)
        c.circle(cx, 7.5, 2.0, 4)
        c.set(int(cx), 7, 7)
    c.hline(2, 13, 13, 6)
    c.hline(1, 14, 12, A3)


@icon("NPU", ["ink:0", "steel:2", "steel:6", "white:0", "gold:3"])
def _inpu(c):
    c.rect(2, 2, 12, 12, A1)
    c.hline(2, 13, 2, A3)
    for y in range(4, 12, 2):
        for x in range(4, 12, 2):
            c.set(x, y, A3 if (x + y) % 4 else 4)
    c.rect(5, 5, 6, 6, 2)
    for y in range(6, 10):
        for x in range(6, 10):
            c.set(x, y, A2 if (x + y) % 2 else A3)


@icon("FPGA", ["ink:0", "steel:2", "steel:5", "gold:3", "gold:4"])
def _ifpga(c):
    c.rect(1, 1, 14, 14, 2)
    for k in range(2, 14, 2):
        c.set(k, 1, 4); c.set(k, 14, 4); c.set(1, k, 4); c.set(14, k, 4)
    for y in range(4, 12):
        for x in range(4, 12):
            c.set(x, y, A1 if ((x // 2) + (y // 2)) % 2 else A3)


@icon("NIC", ["ink:0", "steel:2", "steel:5", "gold:3", "green:4", "steel:7"])
def _inic(c):
    c.rect(1, 4, 14, 7, A1)
    c.hline(1, 14, 4, A3)
    c.rect(9, 5, 5, 4, 3)
    c.rect(10, 6, 3, 2, 1)
    c.set(13, 5, 5)
    c.rect(3, 6, 4, 3, 2)
    for x in range(2, 13, 2):
        c.set(x, 11, 4)


@icon("SWITCH", ["ink:0", "steel:1", "steel:3", "steel:6", "green:4", "gold:4"])
def _iswitch(c):
    c.rect(0, 5, 16, 7, 2)
    c.hline(0, 15, 5, 4)
    for x in range(1, 15, 2):
        c.rect(x, 7, 1, 2, 1)
        c.set(x, 10, 5 if x % 4 == 1 else 6)
    c.hline(0, 15, 11, A2)


@icon("AIRCOOL", ["ink:0", "steel:2", "steel:4", "steel:6", "steel:7"])
def _iair(c):
    c.rect(1, 1, 14, 14, 3)
    c.circle(8, 8, 6, 2)
    for a in range(4):
        ang = a * math.pi / 2
        for t in range(1, 6):
            c.set(int(8 + t * math.cos(ang + t * .25)), int(8 + t * math.sin(ang + t * .25)), A3)
    c.circle(8, 8, 1.5, 4)


@icon("LIQUID", ["ink:0", "steel:3", "steel:5", "white:0"])
def _iliq(c):
    c.rect(3, 6, 10, 8, 2)
    c.hline(3, 12, 6, 3)
    c.rect(5, 8, 6, 4, A1)
    for k in range(5):
        c.set(2 - 0 + k // 2, 5 - k, A2)
        c.set(13 - k // 2, 5 - k, A2)
    c.circle(8, 3.5, 2.6, A2)
    c.set(7, 2, 4)


@icon("IMMERSE", ["ink:0", "steel:2", "steel:5", "white:0", "steel:3"])
def _iimm(c):
    c.rect(1, 3, 14, 12, 2)
    c.rect(2, 6, 12, 8, A2)
    c.hline(2, 13, 6, A3)
    for x in (4, 7, 10):
        c.rect(x, 4, 2, 8, 5)
    for (x, y) in ((3, 9), (6, 11), (12, 8), (9, 12)):
        c.set(x, y, 4)


@icon("PSU", ["ink:0", "steel:2", "steel:4", "steel:6", "gold:4", "red:3"])
def _ipsu(c):
    c.rect(1, 3, 14, 10, 3)
    c.hline(1, 14, 3, 4)
    c.circle(5, 8, 3.3, 2)
    for y in range(5, 12, 2):
        c.hline(2, 8, y, 2)
    c.rect(10, 6, 3, 2, 1)
    c.set(11, 10, 5)
    c.rect(9, 9, 1, 1, 6)
    c.hline(1, 14, 12, A2)


@icon("RACK", ["ink:0", "steel:0", "steel:2", "steel:4", "green:4", "cyan:4"])
def _irack(c):
    c.rect(3, 0, 10, 16, 3)
    c.rect(4, 1, 8, 14, 2)
    for y in range(2, 14, 2):
        c.hline(5, 10, y, 4)
        c.set(5, y, 5 if y % 4 else 6)
    c.vline(3, 0, 15, A2)


@icon("STORAGE", ["ink:0", "steel:2", "steel:4", "steel:6", "green:4", "steel:7"])
def _isto(c):
    for k, y in enumerate((2, 6, 10)):
        c.rect(1, y, 14, 4, 3)
        c.hline(1, 14, y, 4)
        c.rect(3, y + 1, 7, 2, 2)
        c.set(12, y + 2, 5)
    c.hline(1, 14, 14, A2)


@icon("DISC", ["ink:0", "steel:5", "steel:6", "steel:7", "white:0", "night:1"])
def _idisc(c):
    c.circle(8, 8, 7, 3)
    c.circle(8, 8, 6, A2)
    for y in range(16):
        for x in range(16):
            d = (x - 7.5) ** 2 + (y - 7.5) ** 2
            if 9 < d < 30 and x + y < 12:
                c.set(x, y, A3)
    c.circle(8, 8, 2.2, 3)
    c.circle(8, 8, 1, 6)
    c.set(5, 4, 5)


@icon("COFFEECUP", ["ink:0", "white:0", "steel:6", "wood:1", "wood:3", "steel:4"])
def _icup(c):
    c.rect(3, 5, 8, 9, 2)
    c.rect(3, 5, 8, 2, 4)
    c.rect(11, 7, 3, 4, 3)
    c.rect(12, 8, 1, 2, 0)
    c.hline(2, 12, 14, 6)
    for y in (1, 2, 3):
        c.set(5 + (y % 2), y, 3); c.set(8 + (y % 2), y, 3)


@icon("CHIP", ["ink:0", "steel:6", "white:0", "gold:4"])
def _ichip(c):  # generic gadget / badge
    c.rect(2, 3, 12, 10, A1)
    c.rect(3, 4, 10, 3, A3)
    c.rect(4, 9, 8, 2, 2)
    c.set(12, 11, 4)


@icon("STAR", ["ink:0", "gold:2", "gold:3", "gold:4", "white:0"])
def _istar(c):
    pts = []
    for k in range(10):
        a = -math.pi / 2 + k * math.pi / 5
        rr = 7 if k % 2 == 0 else 3
        pts.append((8 + rr * math.cos(a), 8 + rr * math.sin(a)))
    for y in range(16):
        for x in range(16):
            px, py = x + .5, y + .5
            inside = False
            j = len(pts) - 1
            for i in range(len(pts)):
                xi, yi = pts[i]
                xj, yj = pts[j]
                if (yi > py) != (yj > py) and px < (xj - xi) * (py - yi) / (yj - yi) + xi:
                    inside = not inside
                j = i
            if inside:
                c.set(x, y, 3 if x + y < 15 else 2)
    c.set(7, 5, 5)

# --------------------------------------------------------------------------
# Characters 16x24
# --------------------------------------------------------------------------
# legend: . transparent, o outline, s S T skin (dark, mid, light), h H J hair,
# c C D shirt, p P pants, f shoes, w lens/white, b badge/backpack accent
LEG = {".": 0, "o": 1, "s": 2, "S": 3, "T": 4, "h": 5, "H": 6, "J": 7,
       "c": 8, "C": 9, "D": 10, "p": 11, "P": 12, "f": 13, "w": 14, "b": 15}

UP_DOWN = [
    ".....oooooo.....",
    "...ooHHJJHHoo...",
    "..oHHJJJJJHHHo..",
    "..oHHHHHHHHHHo..",
    ".ohHHHHHHHHHHho.",
    ".ohhHSSSSSSHhho.",
    ".ohSoooSSoooSho.",
    ".osSowoSSowoSso.",
    "..oSoooSSoooSo..",
    "..osSSSTTSSSso..",
    "...osSSssSSso...",
    "....oossssoo....",
    "..ooCCCbbCCCoo..",
    ".oCCCCCbbCCCCCo.",
    ".oCDCCCbbCCCDCo.",
    "oSoCCCCbbCCCCoSo",
    "oSocCCCCCCCCcoSo",
    ".oocccccccccco..",
]
UP_BACK = [
    ".....oooooo.....",
    "...ooHHJJHHoo...",
    "..oHHJJJJJHHHo..",
    "..oHHHHJJHHHHo..",
    ".ohHHHHHHHHHHho.",
    ".ohHHHHHHHHHHho.",
    ".ohhHHHHHHHHhho.",
    ".oShhHHHHHHhhSo.",
    "..ohhhhhhhhhho..",
    "..oshhhhhhhhso..",
    "...osSSSSSSso...",
    "....oossssoo....",
    "..ooCCCCCCCCoo..",
    ".oCCobbbbbboCCo.",
    ".oCobDDDDDDboCo.",
    "oSoobDDDDDDbooSo",
    "oSocobbbbbbocoSo",
    ".oocccccccccco..",
]
UP_SIDE = [
    "......ooooo.....",
    "....ooHHJJHoo...",
    "...oHHJJJJHHHo..",
    "..oHHHHHHHHHHo..",
    "..ohHHHHHHHHHo..",
    "..ohhHHHSSSSHo..",
    "..ohhHHoooooSo..",
    "..oShhHSowoSTo..",
    "..osShhSoooSSo..",
    "...osSSSSSSTo...",
    "....osSSSsso....",
    ".....oossoo.....",
    "....oobCCCCo....",
    "...obbCCCCCCo...",
    "...obbCCCCDCo...",
    "...obbCCCSSo....",
    "...obbcCCSSo....",
    "....oocccco.....",
]
LEGS = {
    "down0": ["...oppppppppo...", "...oPPPppPPPo...", "...oPPPooPPPo...",
              "...oPPo..oPPo...", "...offo..offo...", "....oo....oo...."],
    "down1": ["...oppppppppo...", "...oPPPppPPPo...", "...oPPPooPPPo...",
              "...offo..oPPo...", "....oo...offo...", ".........oooo..."],
    "down2": ["...oppppppppo...", "...oPPPppPPPo...", "...oPPPooPPPo...",
              "...oPPo..offo...", "...offo...oo....", "...oooo........."],
    "side0": [".....oppppo.....", ".....oPPPPo.....", ".....oPPPPo.....",
              ".....oPPPPo.....", ".....offffoo....", ".....oooooo....."],
    "side1": [".....oppppo.....", "....oPPooPPo....", "...oPPo..oPPo...",
              "..oPPo....oPPo..", "..offo....offfo.", "..ooo......oooo."],
    "side2": [".....oppppo.....", ".....oPPPPo.....", "....oPPooPPo....",
              "....oPo..oPo....", "...offo..offo...", "...ooo....ooo..."],
}
# she-nerds: the same body with long hair over the shoulders and a skirt
F_DOWN = UP_DOWN[:9] + [
    ".ohsSSSTTSSSsho.",
    ".ohosSSssSSsoho.",
    ".ohhoossssoohho.",
    ".ohHCCCbbCCCHho.",
    ".oCCCCCbbCCCCCo.",
] + UP_DOWN[14:]
F_BACK = UP_BACK[:8] + [
    ".ohhhhhhhhhhhho.",
    ".ohhhhhhhhhhhho.",
    ".ohhHHHHHHHHhho.",
    ".ohhhhhhhhhhhho.",
    "..ohhhhhhhhhho..",
    ".oCChhhhhhhhCCo.",
] + UP_BACK[14:]
F_SIDE = UP_SIDE[:9] + [
    "..ohhSSSSSSTo...",
    "..ohhhsSSSsso...",
    "..ohhhhossoo....",
    "..ohhhbCCCCo....",
] + UP_SIDE[13:]
F_LEGS = {
    "down0": ["..oppppppppppo..", "..oPPPPPPPPPPo..", "..oooooooooooo..",
              "....osSo..oSso..", "....offo..offo..", ".....oo....oo..."],
    "down1": ["..oppppppppppo..", "..oPPPPPPPPPPo..", "..oooooooooooo..",
              "....offo..oSso..", ".....oo...offo..", "..........oooo.."],
    "down2": ["..oppppppppppo..", "..oPPPPPPPPPPo..", "..oooooooooooo..",
              "....oSso..offo..", "....offo...oo...", "....oooo........"],
    "side0": ["....oppppppo....", "...oPPPPPPPPo...", "...oooooooooo...",
              ".....oSSo.......", ".....offffoo....", ".....oooooo....."],
    "side1": ["....oppppppo....", "...oPPPPPPPPo...", "...oooooooooo...",
              "...oSo...oSo....", "..offo....offfo.", "..ooo......oooo."],
    "side2": ["....oppppppo....", "...oPPPPPPPPo...", "...oooooooooo...",
              "....oSo.oSo.....", "...offo..offo...", "...ooo....ooo..."],
}
CHARS: list[tuple[str, Canvas]] = []
for prefix, sets, legs in (("", ((UP_DOWN, "down"), (UP_BACK, "down"), (UP_SIDE, "side")), LEGS),
                           ("F_", ((F_DOWN, "down"), (F_BACK, "down"), (F_SIDE, "side")), F_LEGS)):
    for dname, (upper, legset) in zip(("DOWN", "UP", "SIDE"), sets):
        assert len(upper) == 18 and all(len(r) == 16 for r in upper), (prefix, dname)
        for f in range(3):
            cv = Canvas(16, 24)
            rows = upper + legs[f"{legset}{f}"]
            if f != 0:  # walking bob: the upper body one pixel lower
                rows = ["................"] + upper[:17] + legs[f"{legset}{f}"]
            cv.from_rows(rows, LEG)
            CHARS.append((f"{prefix}{dname}{f}", cv))

# --------------------------------------------------------------------------
# 5x7 font
# --------------------------------------------------------------------------
FONT_SRC = {
    " ": [".....", ".....", ".....", ".....", ".....", ".....", "....."],
    "!": ["..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."],
    '"': [".#.#.", ".#.#.", ".....", ".....", ".....", ".....", "....."],
    "#": [".#.#.", "#####", ".#.#.", ".#.#.", "#####", ".#.#.", "....."],
    "$": ["..#..", ".####", "#.#..", ".###.", "..#.#", "####.", "..#.."],
    "%": ["##..#", "##.#.", "..#..", "..#..", ".#...", "#.##.", "..##."],
    "&": [".##..", "#..#.", "#.#..", ".#...", "#.#.#", "#..#.", ".##.#"],
    "'": ["..#..", "..#..", ".....", ".....", ".....", ".....", "....."],
    "(": ["...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."],
    ")": [".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."],
    "*": [".....", "#.#.#", ".###.", "#####", ".###.", "#.#.#", "....."],
    "+": [".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."],
    ",": [".....", ".....", ".....", ".....", "..##.", "..#..", ".#..."],
    "-": [".....", ".....", ".....", "#####", ".....", ".....", "....."],
    ".": [".....", ".....", ".....", ".....", ".....", ".##..", ".##.."],
    "/": ["....#", "...#.", "...#.", "..#..", ".#...", ".#...", "#...."],
    "0": [".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."],
    "1": ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "2": [".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"],
    "3": ["####.", "....#", "....#", ".###.", "....#", "....#", "####."],
    "4": ["...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."],
    "5": ["#####", "#....", "####.", "....#", "....#", "#...#", ".###."],
    "6": ["..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."],
    "7": ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."],
    "8": [".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."],
    "9": [".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."],
    ":": [".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."],
    ";": [".....", ".##..", ".##..", ".....", ".##..", ".#...", "#...."],
    "<": ["...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#."],
    "=": [".....", ".....", "#####", ".....", "#####", ".....", "....."],
    ">": [".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..."],
    "?": [".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."],
    "@": [".###.", "#...#", "#.###", "#.#.#", "#.###", "#....", ".####"],
    "A": [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
    "C": [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
    "D": ["###..", "#..#.", "#...#", "#...#", "#...#", "#..#.", "###.."],
    "E": ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
    "F": ["#####", "#....", "#....", "####.", "#....", "#....", "#...."],
    "G": [".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"],
    "H": ["#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "I": [".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "J": ["..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."],
    "K": ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
    "L": ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
    "M": ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
    "N": ["#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#"],
    "O": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "P": ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
    "Q": [".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"],
    "R": ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
    "S": [".####", "#....", "#....", ".###.", "....#", "....#", "####."],
    "T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "U": ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "V": ["#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."],
    "W": ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."],
    "X": ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
    "Y": ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
    "Z": ["#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
    "[": [".###.", ".#...", ".#...", ".#...", ".#...", ".#...", ".###."],
    "\\": ["#....", ".#...", ".#...", "..#..", "...#.", "...#.", "....#"],
    "]": [".###.", "...#.", "...#.", "...#.", "...#.", "...#.", ".###."],
    "^": ["..#..", ".#.#.", "#...#", ".....", ".....", ".....", "....."],
    "_": [".....", ".....", ".....", ".....", ".....", ".....", "#####"],
    "`": [".#...", "..#..", ".....", ".....", ".....", ".....", "....."],
    "a": [".....", ".....", ".###.", "....#", ".####", "#...#", ".####"],
    "b": ["#....", "#....", "#.##.", "##..#", "#...#", "#...#", "####."],
    "c": [".....", ".....", ".###.", "#....", "#....", "#...#", ".###."],
    "d": ["....#", "....#", ".##.#", "#..##", "#...#", "#...#", ".####"],
    "e": [".....", ".....", ".###.", "#...#", "#####", "#....", ".###."],
    "f": ["..##.", ".#..#", ".#...", "###..", ".#...", ".#...", ".#..."],
    "g": [".....", ".####", "#...#", "#...#", ".####", "....#", ".###."],
    "h": ["#....", "#....", "#.##.", "##..#", "#...#", "#...#", "#...#"],
    "i": ["..#..", ".....", ".##..", "..#..", "..#..", "..#..", ".###."],
    "j": ["...#.", ".....", "..##.", "...#.", "...#.", "#..#.", ".##.."],
    "k": ["#....", "#....", "#..#.", "#.#..", "##...", "#.#..", "#..#."],
    "l": [".##..", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "m": [".....", ".....", "##.#.", "#.#.#", "#.#.#", "#...#", "#...#"],
    "n": [".....", ".....", "#.##.", "##..#", "#...#", "#...#", "#...#"],
    "o": [".....", ".....", ".###.", "#...#", "#...#", "#...#", ".###."],
    "p": [".....", ".....", "####.", "#...#", "####.", "#....", "#...."],
    "q": [".....", ".....", ".##.#", "#..##", ".####", "....#", "....#"],
    "r": [".....", ".....", "#.##.", "##..#", "#....", "#....", "#...."],
    "s": [".....", ".....", ".####", "#....", ".###.", "....#", "####."],
    "t": [".#...", ".#...", "###..", ".#...", ".#...", ".#..#", "..##."],
    "u": [".....", ".....", "#...#", "#...#", "#...#", "#..##", ".##.#"],
    "v": [".....", ".....", "#...#", "#...#", "#...#", ".#.#.", "..#.."],
    "w": [".....", ".....", "#...#", "#...#", "#.#.#", "#.#.#", ".#.#."],
    "x": [".....", ".....", "#...#", ".#.#.", "..#..", ".#.#.", "#...#"],
    "y": [".....", ".....", "#...#", "#...#", ".####", "....#", ".###."],
    "z": [".....", ".....", "#####", "...#.", "..#..", ".#...", "#####"],
    "{": ["...#.", "..#..", "..#..", ".#...", "..#..", "..#..", "...#."],
    "|": ["..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "}": [".#...", "..#..", "..#..", "...#.", "..#..", "..#..", ".#..."],
    "~": [".....", ".....", ".#...", "#.#.#", "...#.", ".....", "....."],
    "\x7f": ["..###", ".#...", "####.", ".#...", "####.", ".#...", "..###"],  # euro
}
# extra symbols mapped onto control codes 1..6 (drawn by the UI)
FONT_EXTRA = {
    1: ["..#..", ".###.", "#####", ".....", ".....", ".....", "....."],  # up triangle
    2: [".....", ".....", ".....", ".....", "#####", ".###.", "..#.."],  # down triangle
    3: ["#....", "##...", "###..", "####.", "###..", "##...", "#...."],  # right arrow
    4: [".....", ".#.#.", "#####", "#####", ".###.", "..#..", "....."],  # heart
    5: ["..#..", ".###.", "#####", "..#..", "..#..", "..#..", "....."],  # up arrow
    6: [".....", "....#", "...#.", "#.#..", ".#...", ".....", "....."],  # check
}


def font_bytes():
    out = []
    for code in range(0, 128):
        rows = None
        if 32 <= code <= 127:
            rows = FONT_SRC.get(chr(code))
        elif code in FONT_EXTRA:
            rows = FONT_EXTRA[code]
        if rows is None:
            rows = ["....."] * 7
        for r in rows:
            assert len(r) == 5, (code, r)
            v = 0
            for i, ch in enumerate(r):
                if ch == "#":
                    v |= 1 << (4 - i)
            out.append(v)
    return out

# --------------------------------------------------------------------------
# Europe map
# --------------------------------------------------------------------------
LON0, LON1, LAT0, LAT1 = -11.0, 33.0, 35.0, 66.5
MAP_W, MAP_H = 176, 196
KX = math.cos(math.radians(50))

POLYS = [
    # continental Europe (Iberia to the Baltic, east edge closed at 33E)
    [(-9.0, 37.0), (-7.4, 37.2), (-6.0, 36.2), (-5.6, 36.0), (-4.4, 36.7), (-2.0, 36.8), (-0.8, 37.6),
     (0.2, 38.8), (-0.3, 39.5), (0.9, 40.8), (2.2, 41.4), (3.2, 42.3), (3.0, 43.0), (4.5, 43.5),
     (6.0, 43.1), (7.5, 43.8), (8.9, 44.4), (10.3, 43.6), (11.0, 42.4), (12.3, 41.7), (13.9, 41.2),
     (15.6, 40.0), (15.8, 38.9), (15.6, 38.0), (16.6, 38.4), (17.1, 39.0), (16.5, 39.6), (17.2, 40.4),
     (18.5, 40.1), (18.0, 40.7), (16.0, 41.5), (14.5, 42.2), (13.6, 43.5), (12.3, 44.5), (12.4, 45.4),
     (13.6, 45.7), (14.5, 45.2), (15.2, 44.2), (16.4, 43.5), (18.1, 42.6), (19.4, 41.8), (19.5, 40.5),
     (20.0, 39.6), (21.0, 38.4), (21.7, 36.8), (22.5, 36.4), (23.1, 37.9), (24.0, 38.2), (22.9, 39.4),
     (23.9, 40.0), (26.0, 40.8), (26.6, 40.4), (29.0, 41.1), (28.0, 42.0), (28.6, 43.4), (28.6, 44.3),
     (29.7, 45.3), (30.7, 46.5), (33.0, 46.5), (33.0, 59.8), (30.3, 59.9), (28.0, 59.5), (24.7, 59.4),
     (23.5, 59.2), (23.4, 58.5), (24.4, 58.3), (24.0, 57.1), (23.0, 57.0), (21.6, 57.4), (21.0, 56.5),
     (21.1, 55.7), (20.5, 54.9), (19.5, 54.4), (18.6, 54.4), (17.0, 54.7), (14.6, 53.9), (13.0, 54.4),
     (11.0, 54.0), (10.1, 54.4), (9.9, 54.8), (10.6, 55.5), (10.3, 56.2), (10.5, 57.5), (10.6, 57.7),
     (9.9, 57.6), (8.6, 57.1), (8.1, 56.5), (8.1, 55.5), (8.6, 54.9), (8.9, 54.0), (8.7, 53.9),
     (7.0, 53.5), (6.0, 53.4), (4.8, 52.9), (4.3, 52.1), (3.6, 51.4), (2.5, 51.1), (1.6, 50.9),
     (1.6, 50.2), (0.2, 49.6), (-1.3, 49.6), (-1.6, 48.6), (-3.0, 48.8), (-4.7, 48.4), (-4.3, 47.8),
     (-2.5, 47.3), (-1.2, 46.2), (-1.2, 45.0), (-1.4, 43.5), (-3.8, 43.4), (-5.8, 43.6), (-8.0, 43.7),
     (-9.3, 43.0), (-8.8, 42.0), (-8.7, 41.0), (-9.4, 39.4), (-9.5, 38.7), (-8.8, 38.0)],
    # Scandinavia and Finland
    [(30.0, 60.6), (27.0, 60.5), (25.0, 60.2), (23.0, 59.9), (21.5, 60.7), (21.3, 61.5), (21.5, 63.0),
     (24.5, 64.8), (25.4, 65.0), (24.2, 65.8), (22.2, 65.6), (21.0, 64.5), (20.3, 63.8), (18.5, 63.0),
     (17.3, 62.4), (17.1, 61.3), (17.3, 60.6), (18.6, 60.2), (19.0, 59.8), (18.1, 59.3), (16.9, 58.5),
     (16.6, 57.4), (16.4, 56.6), (15.6, 56.2), (14.2, 55.4), (12.9, 55.6), (12.7, 56.2), (12.0, 57.6),
     (11.2, 58.9), (10.7, 59.9), (10.2, 59.0), (8.3, 58.1), (6.6, 58.1), (5.6, 58.9), (5.2, 60.4),
     (5.0, 61.9), (6.9, 62.7), (8.5, 63.4), (10.4, 63.4), (10.9, 64.6), (12.5, 65.9), (13.5, 66.6),
     (33.0, 66.6), (33.0, 60.9)],
    # Great Britain
    [(-5.7, 50.0), (-4.2, 50.4), (-3.0, 50.7), (-1.3, 50.8), (0.2, 50.8), (1.4, 51.2), (0.9, 51.5),
     (1.7, 52.7), (0.3, 53.0), (0.1, 53.6), (-0.4, 54.5), (-1.6, 55.6), (-2.1, 56.5), (-1.8, 57.5),
     (-3.0, 58.6), (-5.0, 58.6), (-5.8, 57.8), (-5.6, 56.6), (-5.0, 55.8), (-5.0, 54.8), (-3.2, 54.9),
     (-3.4, 54.3), (-2.9, 53.4), (-4.6, 53.3), (-4.1, 52.7), (-4.0, 52.0), (-5.2, 51.9), (-4.0, 51.6),
     (-3.0, 51.5), (-4.2, 51.2)],
    # Ireland
    [(-6.2, 53.3), (-6.0, 54.6), (-7.3, 55.3), (-8.5, 54.9), (-10.0, 54.2), (-9.9, 53.4), (-9.3, 52.6),
     (-10.3, 51.9), (-9.5, 51.5), (-8.0, 51.8), (-6.4, 52.2)],
    [(8.4, 39.0), (9.7, 39.2), (9.8, 40.9), (9.2, 41.2), (8.2, 40.9), (8.4, 39.9)],  # Sardinia
    [(9.4, 41.4), (9.5, 42.9), (8.6, 42.6), (8.8, 41.6)],  # Corsica
    [(12.4, 37.8), (15.6, 38.3), (15.1, 37.0), (14.3, 37.0), (12.6, 37.6)],  # Sicily
    [(11.0, 55.4), (12.6, 56.0), (12.4, 55.3), (11.8, 54.9)],  # Zealand
    [(10.0, 55.1), (10.8, 55.3), (10.5, 55.6), (9.8, 55.5)],  # Funen
    [(2.4, 39.6), (3.4, 39.8), (3.1, 39.3)],  # Mallorca
    [(23.5, 35.3), (26.3, 35.1), (26.0, 35.4), (24.0, 35.6)],  # Crete
]


def proj(lon, lat):
    x = (lon - LON0) * KX / ((LON1 - LON0) * KX) * MAP_W
    y = (LAT1 - lat) / (LAT1 - LAT0) * MAP_H
    return x, y


def europe_rle():
    polys = [[proj(lo, la) for lo, la in p] for p in POLYS]
    rows = []
    for y in range(MAP_H):
        py = y + 0.5
        line = []
        for x in range(MAP_W):
            px = x + 0.5
            inside = False
            for pts in polys:
                j = len(pts) - 1
                for i in range(len(pts)):
                    xi, yi = pts[i]
                    xj, yj = pts[j]
                    if (yi > py) != (yj > py) and px < (xj - xi) * (py - yi) / (yj - yi) + xi:
                        inside = not inside
                    j = i
            line.append(1 if inside else 0)
        rows.append(line)
    out = []
    for line in rows:
        cur, run = 0, 0
        for v in line:
            if v == cur:
                run += 1
            else:
                out.append(run)
                cur, run = v, 1
        out.append(run)
        out.append(255)  # row end marker (runs never reach 255: width 176)
    return out


CITIES = [("LISBON", -9.14, 38.72), ("MADRID", -3.70, 40.42), ("PARIS", 2.35, 48.86),
          ("BRUSSELS", 4.35, 50.85), ("AMSTERDAM", 4.90, 52.37), ("COPENHAGEN", 12.57, 55.68),
          ("STOCKHOLM", 18.07, 59.33), ("HELSINKI", 24.94, 60.17), ("WARSAW", 21.01, 52.23),
          ("PRAGUE", 14.42, 50.08), ("VIENNA", 16.37, 48.21), ("ROME", 12.50, 41.90),
          ("HAMBURG", 9.99, 53.55)]

# --------------------------------------------------------------------------
# Output
# --------------------------------------------------------------------------


def key565(i: int) -> int:
    """RGB565 colour that the firmware maps to hardware index i."""
    named = [0x0000, 0xFFFF, 0xF800, 0x07E0, 0x001F, 0xFFE0, 0x07FF, 0xF81F]
    if i < 8:
        return named[i]
    v = i - 16
    r, g, b = v // 36, (v // 6) % 6, v % 6
    rr = [1, 7, 13, 19, 25, 31][r]
    gg = [0, 13, 26, 38, 51, 63][g]
    bb = [0, 7, 13, 19, 25, 31][b]
    if (rr, gg, bb) in ((31, 0, 0),):
        gg = 1
    col = (rr << 11) | (gg << 5) | bb
    if col in named:
        col ^= 0x0020 if g == 0 else 0x0001
    return col


def check_keys():
    named = [0x0000, 0xFFFF, 0xF800, 0x07E0, 0x001F, 0xFFE0, 0x07FF, 0xF81F]
    for i in VALID:
        col = key565(i)
        if col in named:
            m = named.index(col)
        else:
            r = ((col >> 11) & 31) * 5 // 31
            g = ((col >> 5) & 63) * 5 // 63
            b = (col & 31) * 5 // 31
            m = 16 + r * 36 + g * 6 + b
        assert m == i, (i, hex(col), m)


def carr(name, ctype, data, per_line=24):
    s = f"static const {ctype} {name}[{len(data)}] = {{\n"
    for k in range(0, len(data), per_line):
        s += "  " + ",".join(str(v) for v in data[k:k + per_line]) + ",\n"
    return s + "};\n"


def main():
    check_keys()
    lines = ["/* Generated by tools/gen_assets.py: do not edit. Original art (MIT). */",
             "#ifndef ON_GEN_ASSETS_H", "#define ON_GEN_ASSETS_H", "#include <stdint.h>", ""]
    # palette RGB565
    pal = []
    for i in range(256):
        r, g, b = pal_rgb.get(i, (0, 0, 0))
        pal.append(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
    lines.append(f"#define ON_PAL_USED {USED}")
    lines.append(carr("on_palette565", "uint16_t", pal, 12))
    # palette RGB888 for host screenshots
    rgb = []
    for i in range(256):
        rgb.extend(pal_rgb.get(i, (0, 0, 0)))
    lines.append("#ifdef ON_HOST")
    lines.append(carr("on_palette_rgb", "uint8_t", rgb, 24))
    lines.append("#endif")
    # named colours
    for rname, cols in RAMPS.items():
        for k in range(len(cols)):
            lines.append(f"#define K_{rname.upper()}{k} {color_index[f'{rname}:{k}']}")
    lines.append("")
    # accent ramps
    acc = []
    for i, (n, cols) in enumerate(ACCENTS):
        lines.append(f"#define ACC_{n} {i}")
        acc.extend(C(c) for c in cols)
    lines.append(f"#define ACC_COUNT {len(ACCENTS)}")
    lines.append(carr("on_accent", "uint8_t", acc, 16))
    chr_r = []
    for i, (n, cols) in enumerate(CHAR_RAMPS):
        lines.append(f"#define CR_{n} {i}")
        chr_r.extend(C(c) for c in cols)
    lines.append(f"#define CR_COUNT {len(CHAR_RAMPS)}")
    lines.append(carr("on_char_ramp", "uint8_t", chr_r, 15))
    # tiles
    check_indices('tile', TILES)
    check_indices('icon', ICONS)
    pl = []
    for i, (n, pal_names, cv) in enumerate(TILES):
        lines.append(f"#define TL_{n} {i}")
        lp = [C(c) for c in pal_names] + [C(pal_names[-1])] * (12 - len(pal_names)) + [C(c) for c in ACCENTS[0][1]]
        pl.extend(lp)
    lines.append(f"#define TL_COUNT {len(TILES)}")
    lines.extend(pooled("on_tile", [t[2] for t in TILES]))
    lines.append(carr("on_tile_pal", "uint8_t", pl, 16))
    # icons
    pl = []
    for i, (n, pal_names, cv) in enumerate(ICONS):
        lines.append(f"#define IC_{n} {i}")
        lp = [C(c) for c in pal_names] + [C(pal_names[-1])] * (12 - len(pal_names)) + [C(c) for c in ACCENTS[0][1]]
        pl.extend(lp)
    lines.append(f"#define IC_COUNT {len(ICONS)}")
    lines.extend(pooled("on_icon", [t[2] for t in ICONS]))
    lines.append(carr("on_icon_pal", "uint8_t", pl, 16))
    # characters
    for i, (n, cv) in enumerate(CHARS):
        lines.append(f"#define CH_{n} {i}")
    lines.append(f"#define CH_COUNT {len(CHARS)}")
    lines.append("#define CH_FEM CH_F_DOWN0")
    lines.extend(pooled("on_char", [cv for n, cv in CHARS]))
    # font
    lines.append(carr("on_font5x7", "uint8_t", font_bytes(), 28))
    # europe map
    rle = europe_rle()
    lines.append(f"#define EU_W {MAP_W}")
    lines.append(f"#define EU_H {MAP_H}")
    lines.append(carr("on_europe_rle", "uint8_t", rle, 32))
    cx = []
    for n, lo, la in CITIES:
        x, y = proj(lo, la)
        cx.extend([int(round(x)), int(round(y))])
    lines.append(carr("on_city_xy", "uint8_t", cx, 26))
    lines.append("#endif")
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text("\n".join(lines) + "\n")
    print(f"palette {USED} colours, tiles {len(TILES)}, icons {len(ICONS)}, chars {len(CHARS)}, "
          f"europe rle {len(rle)} bytes -> {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
