#!/usr/bin/env python3
"""Write the music of Overclocking Nerds: three original 4-channel
ProTracker modules, computed here (samples synthesised, tunes composed for
this game; no third-party module or recording is used).

    python3 tools/gen_music.py            # src/gen/music.h and audio/audio.json
    python3 tools/gen_music.py --mod DIR  # also the .mod files, for a tracker

Channels: 0 bass, 1 lead, 2 chord arpeggio (effect 0xy), 3 drums.
The SFX instruments (audio/audio.json) are SID-style synth voices of the
PRG32 AUDIO block, played by src/audio.c on channels 4..7.
"""
from __future__ import annotations

import argparse
import json
import math
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PERIODS = [
    856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
    428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
    214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113,
]
NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def n(tok: str) -> int:
    """'A2' / 'G#2' -> period index (C1 = 0)."""
    return NAMES.index(tok[:-1]) + 12 * (int(tok[-1]) - 1)


# ---- samples (signed 8-bit) -------------------------------------------------
def c8(v: float) -> int:
    return max(-128, min(127, int(round(v))))


def noise(seed: int):
    while True:
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
        yield ((seed >> 16) & 255) - 128


def s_bass():  # 64-byte saw with a little low-pass rounding
    raw = [-100 + 200 * i / 63 for i in range(64)]
    return [c8((raw[i - 1] + 2 * raw[i] + raw[(i + 1) % 64]) / 4) for i in range(64)], True


def s_lead():  # 32-byte pulse, 25 % duty
    return [90 if i < 8 else -60 for i in range(32)], True


def s_pad():  # 32-byte triangle + a soft octave
    out = []
    for i in range(32):
        t = i / 32
        tri = 4 * t - 1 if t < 0.5 else 3 - 4 * t
        out.append(c8(80 * tri + 20 * math.sin(4 * math.pi * t)))
    return out, True


def s_kick():
    out, ph = [], 0.0
    for i in range(720):   # the tail fades out below one step
        f = 180 * math.exp(-i / 140) + 45
        ph += 2 * math.pi * f / 8287
        out.append(c8(120 * math.exp(-i / 420) * math.sin(ph) * min(1.0, (720 - i) / 80)))
    return out, False


def s_snare():
    g, out, ph = noise(7), [], 0.0
    for i in range(880):
        ph += 2 * math.pi * 190 / 8287
        out.append(c8(math.exp(-i / 300) * (70 * next(g) / 128 + 50 * math.sin(ph) * math.exp(-i / 120)) * min(1.0, (880 - i) / 80)))
    return out, False


def s_hat():
    g, out, prev = noise(99), [], 0
    for i in range(360):
        v = next(g)
        out.append(c8((v - prev) * 0.45 * math.exp(-i / 70)))
        prev = v
    return out, False


SAMPLES = [("bass", s_bass, 52), ("lead", s_lead, 40), ("pad", s_pad, 30),
           ("kick", s_kick, 64), ("snare", s_snare, 56), ("hat", s_hat, 34)]
SMP = {name: i + 1 for i, (name, _, _) in enumerate(SAMPLES)}


# ---- patterns -------------------------------------------------------------------
def empty():
    return [[(0, None, 0, 0) for _ in range(4)] for _ in range(64)]  # (sample, note, eff, param)


def put(p, row, ch, smp, note, eff=0, par=0):
    p[row][ch] = (smp, note, eff, par)


def lead_bar(p, bar, text, smp="lead"):
    toks = text.split()
    assert len(toks) == 16, (text, len(toks))
    for k, t in enumerate(toks):
        r = bar * 16 + k
        if t == ".":
            continue
        if t == "-":
            put(p, r, 1, 0, None, 0xC, 0)
        else:
            put(p, r, 1, SMP[smp], n(t))


CHORD = {"m": 0x37, "M": 0x47}


def chords(p, prog, arp=True, vol=0x1C):
    """prog: list of 4 chord names like 'Am', 'F', 'G#'."""
    for bar, ch in enumerate(prog):
        minor = ch.endswith("m")
        root = ch[:-1] if minor else ch
        rn = n(root + "2")
        if rn >= 24:
            rn -= 12
        for k in range(16):
            r = bar * 16 + k
            if k == 0:
                put(p, r, 2, SMP["pad"], rn, 0xC, vol)
            elif arp:
                put(p, r, 2, 0, None, 0x0, CHORD["m" if minor else "M"])
        # bass
        bn = n(root + "1")
        for k in range(0, 16, 2):
            if k in (6, 14):
                put(p, bar * 16 + k, 0, SMP["bass"], bn + 12)
            else:
                put(p, bar * 16 + k, 0, SMP["bass"], bn)


def drums(p, style):
    for r in range(64):
        k = r % 16
        if style == "four":
            if k in (4, 12):
                put(p, r, 3, SMP["snare"], n("C2"))
            elif k in (0, 8, 11):
                put(p, r, 3, SMP["kick"], n("C2"))
            elif k % 2 == 0:
                put(p, r, 3, SMP["hat"], n("C3"), 0xC, 0x20 if k % 4 else 0x30)
        elif style == "half":
            if k == 8:
                put(p, r, 3, SMP["snare"], n("C2"))
            elif k in (0, 10):
                put(p, r, 3, SMP["kick"], n("C2"))
            elif k % 4 == 2:
                put(p, r, 3, SMP["hat"], n("C3"), 0xC, 0x18)
        elif style == "fill":
            if k >= 12 and r >= 48:
                put(p, r, 3, SMP["snare"], n("C2"), 0xC, 0x20 + 8 * (k - 12))
            elif k in (4, 12):
                put(p, r, 3, SMP["snare"], n("C2"))
            elif k in (0, 8):
                put(p, r, 3, SMP["kick"], n("C2"))
            elif k % 2 == 0:
                put(p, r, 3, SMP["hat"], n("C3"), 0xC, 0x24)


def song_expo():
    pats = []
    p = empty(); chords(p, ["Am", "F", "C", "G"]); drums(p, "four")
    put(p, 0, 1, 0, None, 0xF, 125)  # tempo 125 BPM
    pats.append(p)
    p = empty(); chords(p, ["Am", "F", "C", "G"]); drums(p, "four")
    lead_bar(p, 0, "A2 . C3 . E3 . . . D3 . C3 . B2 . A2 .")
    lead_bar(p, 1, "F2 . A2 . C3 . . . A2 . C3 . F3 . E3 .")
    lead_bar(p, 2, "E3 . . . G3 . E3 . D3 . C3 . D3 . E3 .")
    lead_bar(p, 3, "D3 . . . B2 . G2 . B2 . D3 . G3 . . .")
    pats.append(p)
    p = empty(); chords(p, ["Dm", "Am", "F", "E"]); drums(p, "four")
    lead_bar(p, 0, "F3 . E3 . D3 . . . A2 . D3 . F3 . A3 .")
    lead_bar(p, 1, "G3 . E3 . C3 . . . E3 . . . A2 . . .")
    lead_bar(p, 2, "A2 . C3 . F3 . A3 . G3 . F3 . E3 . C3 .")
    lead_bar(p, 3, "B2 . . . G#2 . . . B2 . D3 . E3 . . .")
    pats.append(p)
    p = empty(); chords(p, ["F", "G", "Em", "Am"]); drums(p, "fill")
    lead_bar(p, 0, "C3 . . . . . . . A2 . . . . . . .")
    lead_bar(p, 1, "D3 . . . . . . . B2 . . . . . . .")
    lead_bar(p, 2, "E3 . . . G3 . . . B3 . . . G3 . . .")
    lead_bar(p, 3, "A3 . . . . . . . - . . . . . . .")
    pats.append(p)
    return b"Booth Babble", pats, [0, 1, 2, 1, 3, 2]


def song_title():
    pats = []
    p = empty(); chords(p, ["Dm", "A#", "F", "C"]); drums(p, "half")
    put(p, 0, 1, 0, None, 0xF, 104)
    pats.append(p)
    p = empty(); chords(p, ["Dm", "A#", "F", "C"]); drums(p, "half")
    lead_bar(p, 0, "D3 . . . . . F3 . A3 . . . G3 . F3 .")
    lead_bar(p, 1, "D3 . . . . . . . C3 . D3 . F3 . . .")
    lead_bar(p, 2, "C3 . . . . . A2 . C3 . . . F3 . E3 .")
    lead_bar(p, 3, "E3 . . . . . . . G3 . . . . . . .")
    pats.append(p)
    p = empty(); chords(p, ["Dm", "A#", "F", "C"]); drums(p, "four")
    lead_bar(p, 0, "A3 . . . G3 . . . F3 . . . E3 . D3 .")
    lead_bar(p, 1, "F3 . . . . . D3 . F3 . G3 . A3 . . .")
    lead_bar(p, 2, "A3 . G3 . F3 . C3 . . . F3 . A3 . C3 .")
    lead_bar(p, 3, "G3 . . . . . . . E3 . . . C3 . . .")
    pats.append(p)
    return b"Overclocked Dawn", pats, [0, 1, 2, 1]


def song_finale():
    pats = []
    p = empty(); chords(p, ["C", "G", "Am", "F"]); drums(p, "four")
    put(p, 0, 0, SMP["bass"], n("C1"), 0xF, 138)
    lead_bar(p, 0, "C3 . . E3 G3 . . . C3 . E3 . G3 . . .")
    lead_bar(p, 1, "B2 . D3 . G3 . . . F3 . E3 . D3 . . .")
    lead_bar(p, 2, "C3 . E3 . A3 . . . G3 . E3 . C3 . . .")
    lead_bar(p, 3, "A2 . C3 . F3 . A3 . G3 . F3 . E3 . D3 .")
    pats.append(p)
    p = empty(); chords(p, ["C", "F", "G", "C"]); drums(p, "fill")
    lead_bar(p, 0, "E3 . . . G3 . . . C3 . . . E3 . G3 .")
    lead_bar(p, 1, "A3 . . . F3 . . . C3 . . . F3 . A3 .")
    lead_bar(p, 2, "B3 . . . A3 . G3 . F3 . E3 . D3 . B2 .")
    lead_bar(p, 3, "C3 . . . . . . . . . . . - . . .")
    pats.append(p)
    return b"Hamburg List Night", pats, [0, 1, 0, 1]


def build_mod(title: bytes, pats, order) -> bytes:
    out = bytearray(title.ljust(20, b"\0")[:20])
    datas = []
    for i in range(31):
        if i < len(SAMPLES):
            name, fn, vol = SAMPLES[i]
            data, loop = fn()
            if len(data) % 2:
                data.append(0)
            datas.append(data)
            words = len(data) // 2
            out += name.encode().ljust(22, b"\0")
            out += struct.pack(">HBBHH", words, 0, vol, 0 if loop else 0, words if loop else 1)
        else:
            out += b"\0" * 22 + struct.pack(">HBBHH", 0, 0, 0, 0, 1)
    out += bytes([len(order), 127])
    out += bytes(order + [0] * (128 - len(order)))
    out += b"M.K."
    for p in pats:
        for row in p:
            for smp, note, eff, par in row:
                period = PERIODS[note] if note is not None else 0
                out += bytes([(smp & 0xF0) | (period >> 8), period & 0xFF,
                              ((smp & 0x0F) << 4) | (eff & 0xF), par & 0xFF])
    for d in datas:
        if len(d) > 64:
            d[0] = d[1] = 0  # one-shots start with two silent bytes (ProTracker)
        out += bytes((v & 0xFF) for v in d)
    return bytes(out)


def synth(wave, width=8, cutoff=15, res=0):
    return 0x8000 | (res << 10) | (cutoff << 6) | (width << 2) | wave


def audio_json():
    inst = [("sfx_blip", synth(2, 8, 13), 0, 30, 120, 12),
            ("sfx_bell", synth(0, 0, 15), 0, 90, 60, 60),
            ("sfx_noise", synth(3, 0, 9, 1), 0, 25, 30, 10),
            ("sfx_saw", synth(1, 0, 10, 1), 2, 50, 120, 20)]
    return {"samples": [], "instruments": [
        {"name": nm, "sample_id": sid, "default_volume": 255, "default_pan": 0,
         "attack": a, "decay": d, "sustain": s, "release": r} for nm, sid, a, d, s, r in inst],
        "tracks": []}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--mod", type=Path)
    args = ap.parse_args()
    songs = {"title": song_title(), "expo": song_expo(), "finale": song_finale()}
    mods = {k: build_mod(*v) for k, v in songs.items()}   # stand-alone .mod files
    # The cartridge keeps ONE module: every pattern and one copy of the
    # samples. Before playing a song the bridge writes that song's order list
    # into the header (bytes 950..1079); the last order slot always names the
    # highest pattern, because the player sizes the pattern block from the
    # highest entry of all 128.
    pats, orders, base = [], {}, 0
    for k, (_, p, order) in songs.items():
        orders[k] = [o + base for o in order]
        pats += p
        base += len(p)
    assert base <= 127 and all(len(o) < 127 for o in orders.values())
    allmod = bytearray(build_mod(b"Overclocking Nerds", pats, orders["title"]))
    lines = ["/* Generated by tools/gen_music.py: do not edit. Original music (MIT). */",
             "#ifndef ON_GEN_MUSIC_H", "#define ON_GEN_MUSIC_H", "#include <stdint.h>",
             f"#define ON_MOD_SIZE {len(allmod)}u", f"#define ON_MOD_TOP_PATTERN {base - 1}u"]
    lines.append("/* order lists: length, then the orders; title, expo, finale */")
    lines.append("static const uint8_t on_mod_orders[3][16] = {")
    for k in ("title", "expo", "finale"):
        o = orders[k]
        assert len(o) < 16
        lines.append("  {" + ",".join(str(v) for v in [len(o)] + o + [0] * (15 - len(o))) + "},")
    lines.append("};")
    lines.append(f"static uint8_t on_mod[{len(allmod)}] = {{   /* writable: the order list is patched */")
    for i in range(0, len(allmod), 24):
        lines.append("  " + ",".join(str(b) for b in allmod[i:i + 24]) + ",")
    lines.append("};")
    if args.mod:
        args.mod.mkdir(parents=True, exist_ok=True)
        for key, data in mods.items():
            (args.mod / f"{key}.mod").write_bytes(data)
    lines.append("#endif")
    (ROOT / "src/gen/music.h").write_text("\n".join(lines) + "\n")
    (ROOT / "audio").mkdir(exist_ok=True)
    (ROOT / "audio/audio.json").write_text(json.dumps(audio_json(), indent=2) + "\n")
    print(f"music: one module of {len(allmod)} B (separate files would take {sum(len(v) for v in mods.values())} B)")


if __name__ == "__main__":
    main()
