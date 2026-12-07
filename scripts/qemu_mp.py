#!/usr/bin/env python3
"""Two QEMU consoles play Overclocking Nerds together through a LOCAL
PRG32-Multiplayer-Server, never the public one.

  scripts/qemu_mp.py --out build/qemu-mp            # teams, then versus

Each console gets its own copy of the PRG32 QEMU flash with the NVS erased
(so its own multiplayer identity and no saved server address) and the
cartridge in cart0. QEMU's user network runs with restrict=on: the guest
reaches nothing but one guestfwd (the guest network is put on that
address's /24, as guestfwd requires), which sends the firmware's compiled server
address (CONFIG_PRG32_MULTIPLAYER_SERVER_URL) to the local relay. The public
fallback server is therefore unreachable by construction.

The relay is ../PRG32-Multiplayer-Server (or $PRG32_MP_SERVER), started on
127.0.0.1 with throwaway secrets and data directory.

Checks, from each console's game struct (QMP pmemsave) and the relay's
/readyz:
  teams   both consoles ONLINE in one room, each sees the other as a peer in
          Lisbon on the other team, and a peer's reported feet follow the
          other console's real position;
  nerds   console 1 picks the other nerd on the title, console 0 keeps the
          first, and each console draws the other as chosen (both modes);
  versus  knowledge thrown by one console stuns the other.
Screens of both consoles go to --out.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import secrets
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import qemu_run as q  # noqa: E402  (helpers: QEMU, symbols, QMP, layout, keys)

ROOT, PRG32 = q.ROOT, q.PRG32
SERVER = Path(os.environ.get("PRG32_MP_SERVER", ROOT.parent / "PRG32-Multiplayer-Server")).resolve()
RELAY_PORT = 8091
NVS = (0x9000, 0x6000)


def compiled_server() -> tuple[str, int]:
    text = (PRG32 / "build-qemu/config/sdkconfig.h").read_text()
    m = re.search(r'CONFIG_PRG32_MULTIPLAYER_SERVER_URL "ws://([0-9.]+):(\d+)', text)
    if not m:
        raise SystemExit("the QEMU firmware has no ws://IP:PORT server address compiled in; "
                         "set one with `python3 -m prg32 multiplayer set-url` and rebuild")
    return m.group(1), int(m.group(2))


def start_relay(tmp: Path, log_path: Path) -> subprocess.Popen:
    env = dict(os.environ, HOST="127.0.0.1", PORT=str(RELAY_PORT), DATA_DIR=str(tmp / "relay-data"),
               DEVICE_ID_SECRET=secrets.token_hex(24), ADMIN_TOKEN=secrets.token_hex(24), LOG_LEVEL="info")
    proc = subprocess.Popen(["node", "src/server.js"], cwd=SERVER, env=env,
                            stdout=open(log_path, "wb"), stderr=subprocess.STDOUT)
    for _ in range(50):
        try:
            with urllib.request.urlopen(f"http://127.0.0.1:{RELAY_PORT}/healthz", timeout=1):
                return proc
        except OSError:
            time.sleep(0.2)
    proc.kill()
    raise SystemExit(f"local relay did not start; see {log_path}")


def relay_stats() -> dict:
    with urllib.request.urlopen(f"http://127.0.0.1:{RELAY_PORT}/readyz", timeout=2) as r:
        return json.load(r)


class Console:
    """One QEMU console with its own ports, flash, QMP and key line."""

    def __init__(self, n: int, tmp: Path, cart: Path, game_off: int, lay: dict, fw: dict, net: str, fwd: str,
                 out: Path):
        self.n, self.lay, self.fw, self.out = n, lay, fw, out
        self.dir = tmp / f"c{n}"
        self.dir.mkdir()
        base = 4600 + 20 * n
        self.ports = {"audio": base, "console": base + 1, "qmp": base + 2}
        flash, efuse = self.dir / "flash.bin", self.dir / "efuse.bin"
        shutil.copy2(PRG32 / "build-qemu/qemu_flash.bin", flash)
        shutil.copy2(PRG32 / "build-qemu/qemu_efuse.bin", efuse)
        with open(flash, "r+b") as f:  # own identity, no saved server address
            f.seek(NVS[0])
            f.write(b"\xff" * NVS[1])
        subprocess.run([sys.executable, "-m", "prg32", "qemu", "upload", str(cart), "--flash", str(flash)],
                       cwd=PRG32, check=True, stdout=subprocess.DEVNULL)
        cmd = [q.find_qemu(), "-M", "esp32c3", "-m", "4M",
               "-drive", f"file={flash},if=mtd,format=raw",
               "-drive", f"file={efuse},if=none,format=raw,id=efuse",
               "-global", "driver=nvram.esp32c3.efuse,property=drive,value=efuse",
               "-global", "driver=timer.esp32c3.timg,property=wdt_disable,value=true",
               "-nic", f"user,model=open_eth,restrict=on,net={net},guestfwd={fwd}",
               "-display", "sdl",
               "-qmp", f"tcp:127.0.0.1:{self.ports['qmp']},server=on,wait=off",
               "-serial", f"tcp:127.0.0.1:{self.ports['console']},server=on,wait=off,nodelay=on",
               "-serial", f"tcp:127.0.0.1:{self.ports['audio']},server=on,wait=on,nodelay=on"]
        env = dict(os.environ, SDL_VIDEODRIVER=os.environ.get("SDL_VIDEODRIVER", "offscreen"))
        self.proc = subprocess.Popen(cmd, stdout=open(out / f"qemu{n}.log", "wb"), stderr=subprocess.STDOUT, env=env)
        self.stop = threading.Event()
        self.pcm, self.transcript = bytearray(), bytearray()
        audio = q.connect(self.ports["audio"], self.proc)
        threading.Thread(target=q.pump, args=(audio, self.stop, self.pcm, True), daemon=True).start()
        self.sock = q.connect(self.ports["console"], self.proc)
        threading.Thread(target=q.pump, args=(self.sock, self.stop, self.transcript, False), daemon=True).start()
        self.qmp = q.Qmp(q.connect(self.ports["qmp"], self.proc), self.dir)
        self.game = fw["prg32_cart_exec"] + game_off
        self.last: dict = {}

    def state(self) -> q.State:
        return q.State(self.qmp.read([(self.game, self.lay["sizeof_game"])])[0], self.lay)

    def peers(self, s: q.State) -> list[dict]:
        L, out = self.lay, []
        for k in range(L["mp_peers"]):
            b = L["peer"] + k * L["sizeof_peer"]
            pid = struct.unpack_from("<I", s.raw, b + L["peer_id"])[0]
            if not pid:
                continue
            x, y = struct.unpack_from("<hh", s.raw, b + L["peer_x"])
            out.append({"id": pid, "x": x, "y": y, "city": s.raw[b + L["peer_city"]], "team": s.raw[b + L["peer_team"]],
                        "she": s.raw[b + L["peer_she"]]})
        return out

    def key(self, name: str, gap: float = 0.22) -> None:
        # A+B+DOWN together is the firmware's restart hotkey; QEMU holds keys 120 ms
        if name in ("a", "b", "down"):
            others = [self.last.get(k, 0.0) for k in ("a", "b", "down") if k != name]
            wait = max((0.16 - (time.monotonic() - t) for t in others), default=0)
            if wait > 0:
                time.sleep(wait)
        self.sock.sendall(q.KEYS[name].encode())
        self.last[name] = time.monotonic()
        time.sleep(gap)

    def press_mode(self, name: str, mode: str, timeout: float = 12.0) -> q.State:
        deadline = time.monotonic() + timeout
        while True:
            self.key(name, 0.1)
            t = time.monotonic() + 0.9
            while time.monotonic() < t:
                s = self.state()
                if s.mode == q.MODE[mode]:
                    return s
                time.sleep(0.05)
            if time.monotonic() > deadline:
                raise RuntimeError(f"console {self.n}: pressing {name}, expected {mode}, still {s.mode}")

    def boot(self) -> None:
        t0 = time.monotonic()
        while True:
            if self.proc.poll() is not None:
                raise SystemExit(f"QEMU {self.n} exited")
            if time.monotonic() - t0 > 120:
                raise SystemExit(f"console {self.n}: cartridge did not start")
            if b"loaded cartridge" in self.transcript:
                s = self.state()
                if s.mode == q.MODE["TITLE"] and s.u32("frame") > 20:
                    return
            elif b"setup_menu" in self.transcript and time.monotonic() - t0 > 8:
                self.sock.sendall(q.KEYS["b"].encode())  # BACK leaves SETUP and autoloads
            time.sleep(0.7)

    def shot(self, name: str) -> None:
        fb, pal = self.qmp.read([(self.fw["g_game_fb"], 64000), (self.fw["g_palette"], 512)], pause=True)
        q.indexed_image(fb, pal).save(self.out / f"{name}_c{self.n}.png")

    def close(self) -> None:
        self.stop.set()
        self.proc.terminate()
        try:
            self.proc.wait(5)
        except subprocess.TimeoutExpired:
            self.proc.kill()
        (self.out / f"console{self.n}.log").write_bytes(bytes(self.transcript))


def until(c: Console, key: str, cond, what: str, tries: int = 12) -> None:
    """Press key until cond(state) holds; a key can land on a frame that ignores it."""
    for _ in range(tries):
        if cond(c.state()):
            return
        c.key(key, 0.45)
    if not cond(c.state()):
        raise RuntimeError(f"console {c.n}: {what} not reached")


def lobby(c: Console, versus: bool, team: int) -> None:
    """Title (console 1 picks the other nerd) > MULTIPLAYER > lobby: mode, team, START."""
    until(c, "right", lambda s: s.u8("she") == (c.n == 1), "the other nerd" if c.n == 1 else "the first nerd")
    until(c, "down", lambda s: s.u8("cur") == 2, "MULTIPLAYER")   # CONTINUE is skipped with no save
    c.press_mode("a", "LOBBY")
    time.sleep(0.5)
    until(c, "up", lambda s: s.u8("cur") == 0, "lobby row MODE")
    until(c, "right", lambda s: (s.u8("mp_mode") == 2) == versus, "VERSUS" if versus else "TEAMS")
    if not versus:
        until(c, "down", lambda s: s.u8("cur") == 1, "lobby row TEAM")
        until(c, "right", lambda s: s.u8("mp_team") == team, f"team {team}")
    start = 1 if versus else 2
    until(c, "down", lambda s: s.u8("cur") == start, "START THE TOUR")
    c.press_mode("a", "INTRO")
    c.press_mode("a", "EXPO")


def wait_online(cs: list[Console], timeout: float = 40.0) -> dict:
    deadline = time.monotonic() + timeout
    while True:
        states = [c.state() for c in cs]
        seen = [c.peers(s) for c, s in zip(cs, states)]
        ids = [s.u32("mp_id") for s in states]
        ok = all(s.u8("mp_status") == 2 for s in states) and all(
            any(p["id"] == ids[1 - i] for p in seen[i]) for i in range(2))
        # the nerd look bit rides on flags page 3: wait until both sides have it
        ok = ok and all(any(p["id"] == ids[1 - i] and p["she"] == (1 - i) for p in seen[i]) for i in range(2))
        if ok:
            return {"ids": [hex(i) for i in ids], "peers": seen,
                    "she": [s.u8("s_player_she") for s in states]}
        if time.monotonic() > deadline:
            raise RuntimeError(f"not online together: status {[s.u8('mp_status') for s in states]}, "
                               f"ids {[hex(i) for i in ids]}, peers {seen}")
        time.sleep(0.5)


def walk(c: Console, axis: int, target: float, timeout: float = 10.0) -> q.State:
    deadline = time.monotonic() + timeout
    last, stuck = None, 0
    while True:
        s = c.state()
        p = s.pos[axis]
        if abs(p - target) <= 3 or time.monotonic() > deadline:
            return s
        stuck = stuck + 1 if last is not None and abs(p - last) < 0.2 else 0
        if stuck > 12:
            return s
        last = p
        c.key((("left", "right"), ("up", "down"))[axis][p < target], 0.05)


def tracking(a: Console, b: Console) -> dict:
    """Does b's view of a follow a's real feet?"""
    sa, sb = a.state(), b.state()
    me = sa.u32("mp_id")
    peer = next((p for p in b.peers(sb) if p["id"] == me), None)
    real = sa.pos
    err = None if peer is None else max(abs(peer["x"] - real[0]), abs(peer["y"] - real[1]))
    return {"real": [round(real[0]), round(real[1])], "seen": peer and [peer["x"], peer["y"]], "error_px": err}


def run(mode: str, cs: list[Console], report: dict) -> None:
    versus = mode == "versus"
    for i, c in enumerate(cs):
        lobby(c, versus, team=i)
    r = report[mode] = {"online": wait_online(cs), "relay": relay_stats()}
    for c in cs:
        c.shot(f"{mode}_hall")
    # bring console 1 next to console 0, then let console 0 walk: console 1 must see it move
    a, b = cs
    ax, ay = a.state().pos
    walk(b, 1, ay)
    walk(b, 0, ax + 40)
    walk(b, 1, ay)
    time.sleep(0.8)
    r["meet"] = tracking(b, a)
    for c in cs:
        c.shot(f"{mode}_meet")
    walk(a, 1, ay - 48)
    time.sleep(0.8)
    r["follow"] = tracking(a, b)
    walk(a, 1, ay)
    if versus:
        # console 0 faces console 1 and throws knowledge
        bx = b.state().pos[0]
        a.key("right" if bx > a.state().pos[0] else "left", 0.15)
        stunned = 0
        for _ in range(16):
            a.key("a", 0.18)
            stunned = max(stunned, b.state().u8("stun"))
            if stunned:
                break
        r["stun_on_hit"] = stunned
        for c in cs:
            c.shot("versus_hit")
    r["relay_end"] = relay_stats()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cart", type=Path, default=ROOT / "dist/overclocking-nerds-qemu.prg32")
    ap.add_argument("--out", type=Path, default=ROOT / "build/qemu-mp")
    ap.add_argument("--modes", default="teams,versus")
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    ip, port = compiled_server()
    fwd = f"tcp:{ip}:{port}-tcp:127.0.0.1:{RELAY_PORT}"
    net = ".".join(ip.split(".")[:3]) + ".0/24"   # a guestfwd address must be inside the guest network
    fw = q.firmware_symbols("g_game_fb", "g_palette", "prg32_cart_exec")
    lay = q.game_layout()
    report: dict = {"relay": f"127.0.0.1:{RELAY_PORT} (local)", "guestfwd": fwd, "network": f"restrict=on, {net}"}
    with tempfile.TemporaryDirectory(prefix="onerd-mp-") as tmp_s:
        tmp = Path(tmp_s)
        game_off = q.cart_symbols(tmp)["game"]
        relay = start_relay(tmp, args.out / "relay.log")
        for mode in args.modes.split(","):
            cs: list[Console] = []
            try:
                cs = [Console(n, tmp, args.cart.resolve(), game_off, lay, fw, net, fwd, args.out) for n in range(2)]
                threads = [threading.Thread(target=c.boot) for c in cs]
                for t in threads:
                    t.start()
                for t in threads:
                    t.join()
                run(mode, cs, report)
                print(mode, json.dumps(report[mode]))
            except Exception as e:  # keep the evidence of a failed mode
                report[mode + "_error"] = str(e)
                print(mode, "FAILED:", e)
                for c in cs:
                    try:
                        c.shot(f"{mode}_failed")
                    except Exception:
                        pass
            finally:
                for c in cs:
                    c.close()
                for c in cs:
                    shutil.rmtree(c.dir, ignore_errors=True)
        relay.terminate()
    (args.out / "mp.json").write_text(json.dumps(report, indent=1))
    ok = all(k in report and f"{k}_error" not in report for k in args.modes.split(","))
    print("multiplayer on QEMU:", "ok" if ok else "FAILED", f"(report {args.out / 'mp.json'})")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
