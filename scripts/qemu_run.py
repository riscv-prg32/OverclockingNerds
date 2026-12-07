#!/usr/bin/env python3
"""Run Overclocking Nerds in the PRG32 QEMU firmware and play it.

A closed-loop driver reads the game state from cartridge RAM (QMP
`pmemsave` of the `game` struct; field offsets from `tools/host_test
layout`) and answers with keys on the QEMU UART keyboard. Nothing in the
guest is written except key presses. The driver plays a real game: it walks
the hall to the booths, buys the parts of a GPU node and its open-source
stack, assembles the node in the builder, reads the report, travels to the
next expos and on to Hamburg.

  scripts/qemu_run.py                                  # smoke: screens + checks
  scripts/qemu_run.py --video --out build/qemu-preview # 60 s preview.mp4

Outputs in --out: console.log, qemu.log, <screen>.png captures, run.json
(timings and checks), audio.wav, and with --video preview.mp4: a montage of
segments of the one real QEMU session, each with the audio QEMU played at
that moment.

Requirements: the PRG32 QEMU firmware in $PRG32_REPO/build-qemu
(`python3 -m prg32 qemu build`), Espressif qemu-riscv32, riscv32-esp-elf
binutils, Pillow, and ffmpeg for --video. QEMU uses SDL's offscreen driver,
so no window opens. The flash image is copied to a temporary directory, so
the PRG32 checkout is never modified.

Adapted from scripts/qemu_preview.py of Pompeii, Entomo, Drumfight Napoli 97
and Galleria2007 (PRG32 project family, MIT).
"""
from __future__ import annotations

import argparse
import array
import json
import os
import shutil
import socket
import struct
import re
import subprocess
import sys
import tempfile
import threading
import time
import wave
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
PRG32 = Path(os.environ.get("PRG32_REPO", ROOT.parent / "PRG32")).resolve()
CONSOLE_PORT, AUDIO_PORT, QMP_PORT = 4542, 4541, 4543
RATE = 22050

# PRG32 QEMU UART keyboard (components/prg32/prg32_qemu_input.c): w/s/a/d
# directions, h = A, j = B, k = C, l = D, q = L, e = R, Enter = SELECT (the
# game treats SELECT as START). The firmware holds a key for 120 ms.
KEYS = {"left": "a", "right": "d", "up": "w", "down": "s", "a": "h", "b": "j",
        "c": "k", "d": "l", "l": "q", "r": "e", "start": "\r"}

MODE = {"TITLE": 0, "INTRO": 1, "EXPO": 2, "SHOP": 3, "PAUSE": 4, "INVENTORY": 5, "BUILD": 6,
        "TRAVEL": 7, "FINALE": 8, "HELP": 9, "CREDITS": 10, "TIP": 11, "CONFIRM": 12, "GAMEOVER": 13,
        "LOBBY": 14}
SL = ["RACK", "PSU", "BOARD", "COOL", "CPU", "RAM", "ACCEL", "NIC", "SWITCH", "STORAGE"]
LY = ["OS", "PROV", "RUNTIME", "FABRIC", "MPI", "FS", "SCHED", "BLAS", "SCILIB", "BENCH", "ENV"]
CAT_SW = 12

# The first node: what a Lisbon budget (EUR 100K) buys, bottom-up.
NODE = [("RACK", "R42 Classic", 1), ("PSU", "PS-5400 Titanium", 1), ("BOARD", "BW-2S Duo", 1),
        ("COOL", "ColdPlate DLC", 1), ("CPU", "Q-Core 7432", 2), ("RAM", "32GB DDR5-4800", 16),
        ("ACCEL", "TF-100", 4), ("NIC", "HDR-200 IB HCA", 1)]
STACK = [("OS", "Rocky Linux"), ("RUNTIME", "ROCm"), ("MPI", "Open MPI"), ("SCHED", "Slurm"),
         ("BLAS", "OpenBLAS"), ("BENCH", "HPL")]


def tool(name: str) -> str:
    found = shutil.which("riscv32-esp-elf-" + name)
    if found:
        return found
    cands = sorted(Path.home().glob(f".espressif/tools/riscv32-esp-elf/*/riscv32-esp-elf/bin/riscv32-esp-elf-{name}"))
    return str(cands[-1]) if cands else "riscv32-esp-elf-" + name


def find_qemu() -> str:
    """$QEMU_BIN, $PRG32_QEMU, the sibling espressif-qemu build, then an
    installed Espressif release. Releases older than esp-develop-9.2.2-20260417
    drop interrupts: the firmware stalls at random and keys are lost, so
    they are refused (PRG32 docs/usage/qemu.md#2-qemu-release)."""
    for env in ("QEMU_BIN", "PRG32_QEMU"):
        if os.environ.get(env):
            return os.environ[env]
    local = ROOT.parent / "espressif-qemu/build/qemu-system-riscv32"
    if local.exists():
        return str(local)
    found = sorted(Path.home().glob(".espressif/tools/qemu-riscv32/*/qemu/bin/qemu-system-riscv32"))
    good = [f for f in found if (m := re.search(r"(20\d{6})", f.parent.parent.parent.name)) and int(m.group(1)) >= 20260417]
    if not good:
        raise SystemExit("no QEMU that keeps interrupts: set PRG32_QEMU to esp-develop-9.2.2-20260417 or newer")
    return str(good[-1])


def firmware_symbols(*names: str) -> dict[str, int]:
    out = subprocess.run([tool("nm"), str(PRG32 / "build-qemu/PRG32.elf")], capture_output=True, text=True,
                         check=True).stdout
    table = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] in names:
            table[parts[2]] = int(parts[0], 16)
    missing = [n for n in names if n not in table]
    if missing:
        raise SystemExit(f"{missing} not found in the QEMU firmware ELF")
    return table


def cart_symbols(tmp: Path) -> dict:
    out = tmp / "symbols.json"
    env = dict(os.environ, PRG32_REPO=str(PRG32), PATH=str(Path(tool("gcc")).parent) + os.pathsep + os.environ["PATH"])
    subprocess.run([sys.executable, str(ROOT / "tools/check_relocatable.py"), "--symbols", str(out)],
                   check=True, env=env, stdout=subprocess.DEVNULL)
    return json.loads(out.read_text())


def game_layout() -> dict:
    exe = ROOT / ".build/host_test"
    srcs = ["src/util.c", "src/data.c", "src/hpc.c", "src/gfx.c", "src/world.c", "src/game.c", "src/mp.c", "src/ui.c",
            "src/audio.c", "tools/host_test.c"]
    exe.parent.mkdir(exist_ok=True)
    subprocess.run(["cc", "-std=c99", "-O1", "-DON_HOST", *srcs, "-o", str(exe)], cwd=ROOT, check=True)
    return json.loads(subprocess.run([str(exe), "layout"], check=True, capture_output=True, text=True).stdout)


def connect(port: int, proc: subprocess.Popen, timeout: float = 30) -> socket.socket:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(f"QEMU exited early ({proc.returncode})")
        s = socket.socket()
        try:
            s.connect(("127.0.0.1", port))
            s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            return s
        except ConnectionRefusedError:
            s.close()
            time.sleep(0.1)
    raise TimeoutError(f"port {port}")


class Qmp:
    def __init__(self, sock: socket.socket, tmp: Path):
        self.f = sock.makefile("rw")
        self.f.readline()
        self.lock = threading.Lock()
        self.tmp = tmp
        self.n = 0
        self.execute("qmp_capabilities")

    def execute(self, name: str, **arguments):
        msg = {"execute": name}
        if arguments:
            msg["arguments"] = arguments
        self.f.write(json.dumps(msg) + "\n")
        self.f.flush()
        while True:
            reply = json.loads(self.f.readline())
            if "return" in reply:
                return reply["return"]
            if "error" in reply:
                raise RuntimeError(reply["error"])

    def read(self, regions: list[tuple[int, int]], pause: bool = False) -> list[bytes]:
        with self.lock:
            self.n += 1
            paths = [self.tmp / f"r{self.n}_{i}.raw" for i in range(len(regions))]
            if pause:
                self.execute("stop")
            for (addr, size), p in zip(regions, paths):
                self.execute("pmemsave", val=addr, size=size, filename=str(p))
            if pause:
                self.execute("cont")
        data = [p.read_bytes() for p in paths]
        for p in paths:
            p.unlink()
        return data


def indexed_image(fb: bytes, pal_raw: bytes) -> Image.Image:
    """The firmware keeps the 320x200 game area as 8-bit indices
    (g_game_fb) and the palette as RGB565 in the panel's byte order
    (g_palette); the status bands are drawn while presenting."""
    pal = []
    swap = (pal_raw[4] | (pal_raw[5] << 8)) == 0x00F8  # index 2 is red 0xF800
    for i in range(256):
        v = pal_raw[2 * i] | (pal_raw[2 * i + 1] << 8)
        if swap:
            v = ((v & 0xFF) << 8) | (v >> 8)
        r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
        pal.extend(((r * 527 + 23) >> 6, (g * 259 + 33) >> 6, (b * 527 + 23) >> 6))
    img = Image.frombytes("P", (320, 200), fb[:64000])
    img.putpalette(pal)
    return img.convert("RGB")


def pump(sock: socket.socket, stop: threading.Event, sink: bytearray, credits: bool):
    """Collect a socket stream; for audio, grant one 20 ms credit ('K') every 20 ms."""
    sock.settimeout(0.005 if credits else 0.3)
    nxt = time.monotonic()
    while not stop.is_set():
        if credits and time.monotonic() >= nxt:
            try:
                sock.sendall(b"K")
            except OSError:
                return
            nxt += 0.02
            if nxt < time.monotonic() - 0.2:
                nxt = time.monotonic()
        try:
            data = sock.recv(8192)
        except (TimeoutError, socket.timeout):
            continue
        except OSError:
            return
        if not data:
            return
        sink.extend(data)


class State:
    def __init__(self, raw: bytes, lay: dict):
        self.raw, self.lay = raw, lay

    def u8(self, k, extra=0):
        return self.raw[self.lay[k] + extra]

    def u16(self, k, extra=0):
        return struct.unpack_from("<H", self.raw, self.lay[k] + extra)[0]

    def i32(self, k):
        return struct.unpack_from("<i", self.raw, self.lay[k])[0]

    def u32(self, k):
        return struct.unpack_from("<I", self.raw, self.lay[k])[0]

    @property
    def mode(self):
        return self.u8("mode")

    @property
    def pos(self):
        return self.i32("px") / 16.0, self.i32("py") / 16.0

    def inv(self, item):
        return self.u16("inv", 2 * item)

    def npcs(self):
        L, out = self.lay, []
        for k in range(self.u8("nnpc")):
            base = L["npc"] + k * L["sizeof_npc"]
            x, y = struct.unpack_from("<ii", self.raw, base + L["npc_x"])
            out.append({"x": x / 16, "y": y / 16, "boss": self.raw[base + L["npc_boss"]],
                        "hp": self.raw[base + L["npc_hp"]], "rival": self.raw[base + L["npc_rival"]],
                        "spy": self.raw[base + L["npc_spy"]]})
        return out

    def booths(self):
        out = []
        sz = self.lay["sizeof_booth"]
        for i in range(self.u8("nbooth")):
            base = self.lay["booth"] + i * sz
            x, y, brand, n = self.raw[base], self.raw[base + 1], self.raw[base + 2], self.raw[base + 3]
            items = list(self.raw[base + self.lay["booth_item"]:base + self.lay["booth_item"] + n])
            stock = [struct.unpack_from("<H", self.raw, base + self.lay["booth_stock"] + 2 * k)[0] for k in range(n)]
            out.append({"i": i, "x": x, "y": y, "brand": brand, "items": items, "stock": stock})
        return out


class Recorder:
    """Montage recorder: frames are grabbed only while a segment is open;
    each segment keeps the audio stream bytes of its own time span."""

    def __init__(self, grab, pcm: bytearray, fps: int, tmp: Path, enabled: bool):
        self.grab, self.pcm, self.fps, self.tmp, self.enabled = grab, pcm, fps, tmp, enabled
        self.segments: list[dict] = []
        self.thread = None
        self.stop = threading.Event()
        self.n = 0

    def on(self, name: str):
        if not self.enabled:
            return
        self.off()
        seg = {"name": name, "frames": [], "pcm0": len(self.pcm), "pcm1": None}
        self.segments.append(seg)
        self.stop.clear()

        def loop():
            nxt = time.monotonic()
            while not self.stop.is_set():
                p = self.tmp / f"f{self.n:05d}.png"
                self.n += 1
                self.grab(p)
                seg["frames"].append(p)
                nxt += 1.0 / self.fps
                time.sleep(max(0.0, nxt - time.monotonic()))

        self.thread = threading.Thread(target=loop, daemon=True)
        self.thread.start()

    def off(self):
        if self.thread is not None:
            self.stop.set()
            self.thread.join(timeout=5)
            self.segments[-1]["pcm1"] = len(self.pcm)
            self.thread = None

    def total(self) -> float:
        return sum(len(s["frames"]) for s in self.segments) / self.fps


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cart", type=Path, default=ROOT / "dist/overclocking-nerds-qemu.prg32")
    ap.add_argument("--out", type=Path, default=ROOT / "build/qemu-smoke")
    ap.add_argument("--video", action="store_true", help="record the 60 s preview.mp4")
    ap.add_argument("--seconds", type=float, default=60.0)
    ap.add_argument("--fps", type=int, default=12)
    ap.add_argument("--cities", type=int, default=13, help="expos to visit (13 reaches Hamburg)")
    ap.add_argument("--trace", action="store_true")
    ap.add_argument("--idle", type=float, default=0, help="stand in the first hall this long, sampling frames, then stop")
    ap.add_argument("--remaster-audio", action="store_true",
                    help="redo --out/preview.mp4's soundtrack from audio.wav and segments.json; no QEMU")
    ap.add_argument("--idle-keys", default="", help="keys pressed in turn while idling, e.g. a,b")
    args = ap.parse_args()
    if args.remaster_audio:
        return remaster_audio(args.out, args.fps)
    args.out.mkdir(parents=True, exist_ok=True)
    flash_src, efuse_src = PRG32 / "build-qemu/qemu_flash.bin", PRG32 / "build-qemu/qemu_efuse.bin"
    for f in (flash_src, efuse_src, args.cart):
        if not f.exists():
            raise SystemExit(f"missing {f}")
    fw = firmware_symbols("g_game_fb", "g_palette", "prg32_cart_exec")
    lay = game_layout()
    item_id = {it["name"]: i for i, it in enumerate(lay["items"])}
    report: dict = {"cart": args.cart.name, "checks": {}, "events": []}

    with tempfile.TemporaryDirectory(prefix="onerd-qemu-") as tmp_s:
        tmp = Path(tmp_s)
        game_addr = fw["prg32_cart_exec"] + cart_symbols(tmp)["game"]
        report["game_addr"] = hex(game_addr)
        flash, efuse = tmp / "flash.bin", tmp / "efuse.bin"
        shutil.copy2(flash_src, flash)
        shutil.copy2(efuse_src, efuse)
        subprocess.run([sys.executable, "-m", "prg32", "qemu", "upload", str(args.cart.resolve()), "--flash", str(flash)],
                       cwd=PRG32, check=True, stdout=subprocess.DEVNULL)
        cmd = [find_qemu(), "-M", "esp32c3", "-m", "4M",
               "-drive", f"file={flash},if=mtd,format=raw",
               "-drive", f"file={efuse},if=none,format=raw,id=efuse",
               "-global", "driver=nvram.esp32c3.efuse,property=drive,value=efuse",
               "-global", "driver=timer.esp32c3.timg,property=wdt_disable,value=true",
               "-nic", "user,model=open_eth", "-display", "sdl",
               *(["-gdb", "tcp::1234"] if os.environ.get("QEMU_GDB") else []),
               "-qmp", f"tcp:127.0.0.1:{QMP_PORT},server=on,wait=off",
               "-serial", f"tcp::{CONSOLE_PORT},server=on,wait=off,nodelay=on",
               "-serial", f"tcp::{AUDIO_PORT},server=on,wait=on,nodelay=on"]
        log = open(tmp / "qemu.log", "wb")
        env = dict(os.environ, SDL_VIDEODRIVER=os.environ.get("SDL_VIDEODRIVER", "offscreen"))
        proc = subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT, env=env)
        stop = threading.Event()
        pcm, transcript = bytearray(), bytearray()
        rec = None
        t_start = time.monotonic()
        try:
            audio = connect(AUDIO_PORT, proc)
            threading.Thread(target=pump, args=(audio, stop, pcm, True), daemon=True).start()
            console = connect(CONSOLE_PORT, proc)
            threading.Thread(target=pump, args=(console, stop, transcript, False), daemon=True).start()
            qmp = Qmp(connect(QMP_PORT, proc), tmp)

            def state() -> State:
                return State(qmp.read([(game_addr, lay["sizeof_game"])])[0], lay)

            def grab(path: Path) -> None:
                fb, pal = qmp.read([(fw["g_game_fb"], 64000), (fw["g_palette"], 512)], pause=True)
                indexed_image(fb, pal).save(path)

            def shot(name: str) -> None:
                p = args.out / f"{name}.png"
                grab(p)
                print(f"shot {p}")

            rec = Recorder(grab, pcm, args.fps, tmp, args.video)

            last_press: dict = {}

            def key(name: str, gap: float = 0.22) -> None:
                # the firmware restarts on A+B+DOWN held together (its restart hotkey) and
                # QEMU holds every key 120 ms: keep those three keys apart
                if name in ("a", "b", "down"):
                    others = [last_press.get(k, 0.0) for k in ("a", "b", "down") if k != name]
                    if all(time.monotonic() - t < 0.16 for t in others):
                        time.sleep(0.16 - (time.monotonic() - min(others)))
                console.sendall(KEYS[name].encode())
                last_press[name] = time.monotonic()
                time.sleep(gap)

            def event(text: str) -> None:
                s = state()
                report["events"].append({"t": round(time.monotonic() - t_start, 1), "mode": s.mode, "what": text})
                if args.trace:
                    regs = qmp.execute("human-monitor-command", **{"command-line": "info registers"})
                    pc = next((l.split()[1] for l in regs.splitlines() if l.strip().startswith("pc")), "?")
                    print(f"[{time.monotonic() - t_start:6.1f}] mode {s.mode} frame {s.u32('frame')} pc {pc} {text}")
                    if os.environ.get("QEMU_GDB") and report.get("_lf") == s.u32("frame"):
                        print("hung: waiting for gdb", flush=True)
                        time.sleep(1800)
                    report["_lf"] = s.u32("frame")

            def wait_mode(m: str, timeout: float = 10.0) -> State:
                deadline = time.monotonic() + timeout
                while True:
                    s = state()
                    if s.mode == MODE[m]:
                        return s
                    if time.monotonic() > deadline:
                        raise RuntimeError(f"expected mode {m}, still {s.mode}")
                    time.sleep(0.05)

            def press_until(name: str, cond, timeout: float = 6.0, gap: float = 0.25) -> State:
                deadline = time.monotonic() + timeout
                while True:
                    s = state()
                    if cond(s):
                        return s
                    if time.monotonic() > deadline:
                        raise RuntimeError(f"pressing {name}: condition not met")
                    key(name, gap)

            def press_mode(name: str, m: str, timeout: float = 10.0) -> State:
                # a key is held 120 ms on the firmware: a slow frame can miss one, so press
                # again only when the mode has not changed after a generous wait
                deadline = time.monotonic() + timeout
                while True:
                    key(name, 0.1)
                    t = time.monotonic() + 0.9
                    while time.monotonic() < t:
                        s = state()
                        if s.mode == MODE[m]:
                            return s
                        time.sleep(0.05)
                    if time.monotonic() > deadline:
                        if os.environ.get("QEMU_GDB"):
                            print("hung: waiting for gdb", flush=True)
                            time.sleep(1800)
                        raise RuntimeError(f"pressing {name}: expected mode {m}, still {s.mode}")

            def walk_axis(axis: int, target: float, tol: float = 3.0, timeout: float = 12.0) -> State:
                """Hold a direction until the feet reach target on one axis."""
                deadline = time.monotonic() + timeout
                stuck, last = 0, None
                while True:
                    s = state()
                    p = s.pos[axis]
                    if abs(p - target) <= tol:
                        return s
                    if last is not None and abs(p - last) < 0.2:
                        stuck += 0 if s.u8("stun") else 1   # held by an agent or a spy: not a wall
                        if stuck > 12:
                            return s  # against a wall or a counter
                    else:
                        stuck = 0
                    last = p
                    if time.monotonic() > deadline:
                        raise RuntimeError(f"walk timeout axis {axis} at {p} -> {target}")
                    if s.mode == MODE["EXPO"] and s.u16("shield_cd") == 0 and any(
                            (n["rival"] or n["spy"]) and abs(n["x"] - s.pos[0]) < 40 and abs(n["y"] - s.pos[1]) < 32 for n in s.npcs()):
                        console.sendall(KEYS["b"].encode())   # AT-Field: keep the agents and spies off
                    k = (("left", "right"), ("up", "down"))[axis][p < target]
                    console.sendall(KEYS[k].encode() * (2 if abs(p - target) > 24 else 1))
                    time.sleep(0.05 if abs(p - target) > 10 else 0.11)

            AISLE_X = 29 * 16 + 8

            def goto_booth(b: dict) -> None:
                """Central aisle -> the aisle row under the booth -> its counter."""
                row = (b["y"] + 5) * 16 + 8
                s = state()
                x, y = s.pos
                if abs(y - row) > 8:
                    walk_axis(0, AISLE_X)
                    walk_axis(1, row)
                walk_axis(0, b["x"] * 16 + 48)
                walk_axis(1, (b["y"] + 4) * 16 + 4)   # up against the counter
                key("up", 0.15)

            def open_booth(b: dict) -> bool:
                for dx in (0, -16, 16, -32):
                    if dx:
                        walk_axis(1, (b["y"] + 5) * 16 + 8)
                        walk_axis(0, b["x"] * 16 + 48 + dx)
                        walk_axis(1, (b["y"] + 4) * 16 + 4)
                    key("up", 0.15)
                    key("a", 0.45)
                    if state().mode == MODE["SHOP"]:
                        return True
                    if state().mode != MODE["EXPO"]:
                        key("b", 0.4)
                    x, y = state().pos
                    event(f"booth {b['i']} at {b['x']},{b['y']} did not open from {x:.0f},{y:.0f}")
                return False

            def find_booth(item: str):
                it = item_id[item]
                for b in state().booths():
                    for k, (i, n) in enumerate(zip(b["items"], b["stock"])):
                        if i == it and n:
                            return b, k
                return None, None

            def buy(item: str, qty: int, record: str | None = None) -> bool:
                s = state()
                have = s.inv(item_id[item])
                b, k = find_booth(item)
                if b is None:
                    event(f"no stock of {item}")
                    return False
                goto_booth(b)
                if record:
                    rec.on(record)
                if not open_booth(b):
                    event(f"shop of {item} did not open")
                    return False
                press_until("down", lambda s: s.u8("cur") >= k, gap=0.3)
                press_until("up", lambda s: s.u8("cur") <= k, gap=0.3)
                steps = [1, 2, 5, 10, 20, 50]
                while state().inv(item_id[item]) < have + qty:
                    need = have + qty - state().inv(item_id[item])
                    want = max(i for i, v in enumerate(steps) if v <= need)
                    press_until("right", lambda s: s.u8("qty_step") >= want, gap=0.2)
                    press_until("left", lambda s: s.u8("qty_step") <= want, gap=0.2)
                    before = state().inv(item_id[item])
                    key("a", 0.45)
                    if state().inv(item_id[item]) == before:
                        event(f"could not buy {item}")
                        break
                time.sleep(0.6 if record else 0.1)
                key("b", 0.35)
                event(f"bought {item}: {state().inv(item_id[item])}")
                return state().inv(item_id[item]) >= have + qty

            def take(item: str) -> bool:
                if state().inv(item_id[item]):
                    return True
                b, k = find_booth(item)
                if b is None:
                    event(f"no {item} on the shelves")
                    return False
                goto_booth(b)
                if not open_booth(b):
                    return False
                press_until("down", lambda s: s.u8("cur") >= k, gap=0.25)
                key("a", 0.35)
                key("b", 0.3)
                return state().inv(item_id[item]) > 0

            def build_slots(tab: int, plan: list[tuple[str, str]]) -> None:
                names = SL if tab == 0 else LY
                press_until("r", lambda s: s.u8("tab") == tab, gap=0.35)
                for slot, item in plan:
                    target = names.index(slot)
                    if not state().inv(item_id[item]):
                        continue
                    for _ in range(4):                  # back to the slot column, empty-handed
                        s = state()
                        if s.u8("panel") == 0 and s.u8("carry") == 0xFF:
                            break
                        key("b", 0.3)
                    s = state()
                    if args.trace:
                        print(f"   slot {slot}: cur {s.u8('cur')} panel {s.u8('panel')} carry {s.u8('carry')} mode {s.mode}")
                    press_until("up", lambda s: s.u8("cur") >= target, gap=0.28)
                    press_until("down", lambda s: s.u8("cur") <= target, gap=0.28)
                    key("a", 0.35)                      # open the bin at the first fitting part
                    press_until("down", lambda s: s.u8("cur2") >= bin_index(item, tab), gap=0.25)
                    press_until("up", lambda s: s.u8("cur2") <= bin_index(item, tab), gap=0.25)
                    key("a", 0.35)                      # pick it up
                    key("a", 0.5)                       # install
                    s = state()
                    placed = s.raw[lay["design"] + (0 if tab == 0 else 2 * len(SL)) + target]
                    event(f"{'installed' if placed == item_id[item] else 'FAILED to install'} {item} in {slot}")

            def bin_index(item: str, tab: int) -> int:
                s = state()
                owned = [i for i in range(len(lay["items"])) if s.inv(i) and
                         ((lay["items"][i]["cat"] == CAT_SW) == (tab == 1))]
                return owned.index(item_id[item])

            def leave_expo() -> None:
                press_mode("start", "PAUSE")
                press_until("up", lambda s: s.u8("cur") == 6, gap=0.3)
                press_mode("a", "CONFIRM")
                press_until("left", lambda s: s.u8("cur") == 0, gap=0.3)
                press_mode("a", "TRAVEL")

            # ---- boot ------------------------------------------------------------
            t0 = time.monotonic()
            while True:
                if time.monotonic() - t0 > 90:
                    raise SystemExit("cartridge did not start within 90 s; see console.log")
                if b"loaded cartridge" in transcript:
                    s = state()
                    if s.mode == MODE["TITLE"] and s.u32("frame") > 20:
                        break
                elif b"setup_menu" in transcript and time.monotonic() - t0 > 8:
                    console.sendall(KEYS["b"].encode())  # BACK leaves SETUP and autoloads
                time.sleep(0.7)
            report["boot_seconds"] = round(time.monotonic() - t0, 1)
            time.sleep(1.0)
            f0 = state().u32("frame")
            time.sleep(2.0)
            fps = (state().u32("frame") - f0) / 2.0
            report["game_fps"] = round(fps, 1)
            event(f"title, {fps:.1f} game frames/s")

            # ---- title and Lisbon -------------------------------------------------------
            rec.on("title")
            time.sleep(4.5)
            shot("title")
            press_mode("a", "INTRO")
            time.sleep(1.4)
            shot("intro")
            time.sleep(1.0)
            press_mode("a", "EXPO")
            rec.on("hall")
            time.sleep(0.6)
            shot("expo")
            if args.idle:
                end = time.monotonic() + args.idle
                if args.video:
                    rec.on("idle")
                while time.monotonic() < end:
                    event("idle")
                    t5 = time.monotonic() + 5
                    ks = [k for k in args.idle_keys.split(",") if k]
                    while time.monotonic() < t5:
                        for k in ks:
                            key(k, 0.05)
                            state()
                        if not ks:
                            time.sleep(0.2)
                shot("idle_end")
                return 0
            # walk up the central aisle and along a row: the hall scrolls
            walk_axis(1, 23 * 16 + 8)
            walk_axis(0, 8 * 16)
            shot("scroll_left")
            walk_axis(1, 9 * 16 + 8)
            shot("scroll_up")
            rec.off()

            # the info desk: an HPC tip
            walk_axis(1, 30 * 16 + 8)
            walk_axis(0, AISLE_X)
            walk_axis(1, 37 * 16 + 8)
            walk_axis(0, 23 * 16 + 8)
            rec.on("tip")
            walk_axis(1, 36 * 16 + 4)
            key("up", 0.1)
            key("a", 0.5)
            ok = state().mode == MODE["TIP"]
            report["checks"]["info_desk_tip"] = ok
            if ok:
                time.sleep(1.2)
                shot("tip")
                time.sleep(1.4)
                key("a", 0.3)
            rec.off()

            # the rival booth and its CEO: AT-Field up, knowledge thrown
            def fight(seconds: float) -> None:
                end = time.monotonic() + seconds
                key("b", 0.1)
                while time.monotonic() < end:
                    s = state()
                    ceos = [n for n in s.npcs() if n["boss"] and n["rival"]]
                    if not ceos or s.mode != MODE["EXPO"]:
                        break
                    c = min(ceos, key=lambda n: abs(n["x"] - s.pos[0]) + abs(n["y"] - s.pos[1]))
                    dx, dy = c["x"] - s.pos[0], (c["y"] - s.pos[1])
                    if abs(dx) > abs(dy):
                        if abs(dy) > 6:
                            key("down" if dy > 0 else "up", 0.06)
                        key("right" if dx > 0 else "left", 0.05)
                    else:
                        if abs(dx) > 6:
                            key("right" if dx > 0 else "left", 0.06)
                        key("down" if dy > 0 else "up", 0.05)
                    key("a", 0.12)
                    if s.u16("shield_cd") == 0:
                        key("b", 0.05)
            evil = [b for b in state().booths() if b["brand"] == 24]
            if evil:
                b = evil[0]
                walk_axis(1, 30 * 16 + 8)
                walk_axis(0, AISLE_X)
                walk_axis(1, (b["y"] + 5) * 16 + 8)
                walk_axis(0, b["x"] * 16 + 48)
                rec.on("rivals")
                ceo0 = state().u8("ceo_left")
                fight(9.0)
                shot("rivals")
                fight(14.0)
                report["checks"]["ceo_taught"] = state().u8("ceo_left") < ceo0
                rec.off()
                event(f"ceo fight: {ceo0} -> {state().u8('ceo_left')} CEOs left")

            # the hidden retro machine: aisle row, then its column, then its cell
            s = state()
            if s.u8("retro_id") != 0xFF:
                cx, cy = s.u8("retro_x"), s.u8("retro_y")
                row = min((9, 16, 23, 30), key=lambda r: abs(r - cy))
                walk_axis(1, 30 * 16 + 8)
                walk_axis(0, AISLE_X)
                walk_axis(1, row * 16 + 8)
                walk_axis(0, cx * 16 + 8)
                rec.on("retro")
                walk_axis(1, cy * 16 + 10)
                walk_axis(0, cx * 16 + 8, tol=2)
                time.sleep(1.6)
                found = bool(state().u8("s_retro") & 1)
                report["checks"]["retro_found"] = found
                if found:
                    shot("retro")
                time.sleep(1.2)
                rec.off()

            # GPUs first, recorded, then the rest of the node and the stack.
            # TERAFORGE GPUs speak HIP (ROCm); VECTRA GPUs SYCL (Level Zero).
            global NODE, STACK
            if find_booth("TF-100")[0] is None:
                NODE = [(sl, "V-Max 1100" if it == "TF-100" else it, q) for sl, it, q in NODE]
                STACK = [(ly, "oneAPI Level Zero" if it == "ROCm" else it) for ly, it in STACK]
            # a part missing from this hall's shelves: take an equivalent one
            # (same category and kind: socket, DDR type, fabric, API)
            def total_stock(it: int) -> int:
                return sum(n for b in state().booths() for i, n in zip(b["items"], b["stock"]) if i == it)
            fixed = []
            for sl, it, q in NODE:
                if total_stock(item_id[it]) < q:
                    ref = lay["items"][item_id[it]]
                    alts = [i for i, x in enumerate(lay["items"]) if x["cat"] == ref["cat"] and x["kind"] == ref["kind"]
                            and total_stock(i) >= q]
                    if alts:
                        event(f"{it} short: using {lay['items'][alts[0]]['name']}")
                        it = lay["items"][alts[0]]["name"]
                fixed.append((sl, it, q))
            NODE = fixed
            gpu = [it for sl, it, q in NODE if sl == "ACCEL"][0]
            report["checks"]["gpu"] = gpu
            report["checks"]["bought_gpus"] = buy(gpu, 4, record="shop")
            shot("shop_done")
            rec.off()
            for n, (slot, item, qty) in enumerate(NODE):
                if item != gpu and not buy(item, qty) and find_booth(item)[0] is None:
                    # sold out meanwhile (the Cloud Co. hoards servers): an equivalent part
                    ref = lay["items"][item_id[item]]
                    alts = [x["name"] for i, x in enumerate(lay["items"]) if x["cat"] == ref["cat"]
                            and x["kind"] == ref["kind"] and i != item_id[item] and total_stock(i) >= qty]
                    if alts:
                        event(f"{item} sold out: using {alts[0]}")
                        NODE[n] = (slot, alts[0], qty)
                        buy(alts[0], qty)
            for layer, item in STACK:
                take(item)
            s = state()
            report["checks"]["node_parts"] = {item: s.inv(item_id[item]) for _, item, _ in NODE}
            report["checks"]["stack"] = {item: s.inv(item_id[item]) for _, item in STACK}
            event(f"money left {s.i32('money')}")

            # the builder: install bottom-up, then the stack, then the report
            press_mode("d", "BUILD")
            rec.on("build")
            build_slots(0, [(slot, item) for slot, item, _ in NODE])
            shot("build")
            rec.on("stack")
            build_slots(1, STACK)
            shot("stack")
            key("r", 0.4)
            time.sleep(1.8)
            shot("report")
            s = state()
            report["checks"]["nodes"] = struct.unpack_from("<I", s.raw, lay["ev_nodes"])[0]
            report["checks"]["top500"] = s.u16("ev_top")
            rec.off()
            key("b", 0.4)
            # inventory screen
            key("c", 0.5)
            time.sleep(0.4)
            shot("inventory")
            key("b", 0.4)

            # travel: the list, the half-year of renting
            rec.on("travel")
            leave_expo()
            time.sleep(3.2)
            shot("travel")
            time.sleep(0.8)
            press_mode("a", "INTRO")
            time.sleep(1.4)
            shot("madrid")
            rec.off()
            press_mode("a", "EXPO")
            report["checks"]["city_after_travel"] = state().u8("city")

            # Madrid: a flash sale if one starts; follow the arrow
            rec.on("madrid_hall")
            walk_axis(1, 30 * 16 + 8)
            walk_axis(0, 44 * 16)
            walk_axis(1, 16 * 16 + 8)
            shot("madrid_hall")
            rec.off()

            # the remaining expos: renting income accumulates, buy more GPU nodes
            city = state().u8("city")
            while city + 1 < args.cities:
                s = state()
                if s.mode != MODE["EXPO"]:
                    wait_mode("EXPO", 20)
                money = s.i32("money")
                if money > 160000 and city < 5:
                    for slot, item, qty in NODE:
                        if slot in ("RACK",):
                            continue
                        buy(item, qty)
                leave_expo()
                time.sleep(2.4)
                press_mode("a", "INTRO", 20)   # a single press can be lost: retry until the intro
                if city + 2 >= args.cities:
                    break
                time.sleep(0.3)
                press_mode("a", "EXPO")
                city = state().u8("city")
                event(f"city {city}, money {state().i32('money')}")
            s = state()
            if s.u8("city") == 12 or s.mode == MODE["INTRO"]:
                wait_mode("INTRO", 10)
                rec.on("hamburg")
                time.sleep(2.6)
                shot("hamburg")
                press_mode("a", "EXPO")
                walk_axis(1, 30 * 16 + 8)
                walk_axis(0, 47 * 16)
                time.sleep(0.4)
                shot("hamburg_hall")
                rec.off()
            report["checks"]["final_city"] = state().u8("city")
            report["checks"]["final_money"] = state().i32("money")
        finally:
            if rec is not None:
                rec.off()
            stop.set()
            proc.terminate()
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
            log.close()
            (args.out / "console.log").write_bytes(transcript)
            shutil.copy2(tmp / "qemu.log", args.out / "qemu.log")
            report["seconds"] = round(time.monotonic() - t_start, 1)
            (args.out / "run.json").write_text(json.dumps(report, indent=1) + "\n")
        data = bytes(pcm[: len(pcm) - len(pcm) % 2])
        with wave.open(str(args.out / "audio.wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(data)
        print(f"audio {args.out / 'audio.wav'} ({len(data) / 2 / RATE:.1f} s)")
        if args.video and rec.segments:
            make_video(rec, args, tmp)
    print(json.dumps(report["checks"], indent=1))
    return 0


AUDIO_FILTER = "highpass=f=30,afade=t=in:d=0.4,afade=t=out:st={fade_out:.2f}:d=1.5,loudnorm=I=-16:TP=-1.5:LRA=11,aresample=48000"


def montage_audio(pcm: bytes, layout: list[dict]) -> array.array:
    """The trailer's soundtrack: for each segment, the session audio from the
    segment's start, as long as the segment's video.

    The stream is 16-bit mono, but TCP may deliver an odd number of bytes, so
    a boundary taken from len(pcm) can fall between the two bytes of a sample;
    read from there, every sample is byte-swapped and the music turns into
    full-scale noise. Starts are rounded down to a whole sample.
    Grabbing a frame pauses QEMU, so a segment can hold less audio than its
    video lasts; the session audio after it is what the game went on playing,
    so it is used instead of silence. Each cut gets a 25 ms fade."""
    out = array.array("h")
    fade = int(RATE * 0.025)
    for seg in layout:
        p0 = seg["pcm0"] & ~1
        part = array.array("h")
        part.frombytes(pcm[p0:p0 + 2 * seg["samples"]])
        part.extend([0] * (seg["samples"] - len(part)))   # only past the end of the session
        for i in range(min(fade, len(part) // 2)):
            g = i / fade
            part[i] = int(part[i] * g)
            part[-1 - i] = int(part[-1 - i] * g)
        out.extend(part)
    return out


def encode_preview(video_in: list[str], wav: Path, seconds: float, mp4: Path) -> None:
    """Mux the montage audio, loudness-normalised (EBU R128, -16 LUFS,
    -1.5 dBTP) and resampled to 48 kHz stereo AAC, with the video."""
    subprocess.run([shutil.which("ffmpeg") or "ffmpeg", "-y", "-loglevel", "error", *video_in, "-i", str(wav),
                    "-map", "0:v:0", "-map", "1:a:0", "-t", f"{seconds:.2f}",
                    *(["-c:v", "copy"] if video_in[-1].endswith(".mp4") else
                      ["-c:v", "libx264", "-crf", "20", "-pix_fmt", "yuv420p"]),
                    "-af", AUDIO_FILTER.format(fade_out=max(0.0, seconds - 1.5)), "-ar", "48000", "-ac", "2",
                    "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", str(mp4)], check=True)


def write_wav(path: Path, samples: array.array) -> None:
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(samples.tobytes())


def make_video(rec: Recorder, args, tmp: Path) -> None:
    """Fit the recorded segments into --seconds (each segment is trimmed in
    proportion, keeping its start), with its own audio (montage_audio). The
    segment list goes to segments.json, so --remaster-audio can redo the
    soundtrack from audio.wav without recording again."""
    total = rec.total()
    scale = min(1.0, args.seconds / total) if total else 1.0
    frames, layout = [], []
    for seg in rec.segments:
        keep = max(1, int(len(seg["frames"]) * scale))
        frames.extend(seg["frames"][:keep])
        layout.append({"name": seg["name"], "pcm0": seg["pcm0"] & ~1,
                       "pcm1": (seg["pcm1"] or len(rec.pcm)) & ~1, "frames": keep,
                       "samples": int(keep / args.fps * RATE)})
    for k, f in enumerate(frames):
        Image.open(f).resize((960, 600), Image.NEAREST).save(tmp / f"v{k:05d}.png")
    (args.out / "segments.json").write_text(json.dumps(layout, indent=1))
    wav = args.out / "montage.wav"
    write_wav(wav, montage_audio(bytes(rec.pcm), layout))
    seconds = len(frames) / args.fps
    mp4 = args.out / "preview.mp4"
    encode_preview(["-framerate", str(args.fps), "-i", str(tmp / "v%05d.png")], wav, seconds, mp4)
    segs = ", ".join(f"{s['name']} {len(s['frames']) / args.fps:.1f}s" for s in rec.segments)
    print(f"video {mp4} ({seconds:.1f} s, {len(frames)} frames; recorded {total:.1f} s: {segs})")


def remaster_audio(out: Path, fps: int) -> int:
    """Redo preview.mp4's soundtrack from out/audio.wav and out/segments.json,
    keeping its video stream as it is."""
    layout = json.loads((out / "segments.json").read_text())
    with wave.open(str(out / "audio.wav")) as w:
        pcm = w.readframes(w.getnframes())
    wav = out / "montage.wav"
    write_wav(wav, montage_audio(pcm, layout))
    seconds = sum(s["frames"] for s in layout) / fps
    src = out / "preview.video.mp4"
    shutil.copy2(out / "preview.mp4", src)
    encode_preview(["-i", str(src)], wav, seconds, out / "preview.mp4")
    src.unlink()
    print(f"remastered {out / 'preview.mp4'} ({seconds:.1f} s)")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
