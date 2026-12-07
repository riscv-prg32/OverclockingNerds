# Multiplayer

Up to eight consoles play together through the PRG32 Multiplayer Server.
Choose MULTIPLAYER on the title screen, then TEAMS or VERSUS and, for teams,
team A or B.

* **Teams** (room `overclocking-nerds-teams`): teammates who meet in a hall
  share TEAM SPIRIT (the AT-Field recharges and inspiration speeds up
  throwing; at most once every 600 frames). A team ranks with its federated Rmax: the sum
  of its members' clusters.
* **Versus** (room `overclocking-nerds-versus`): every player for
  themself. Knowledge thrown at an opponent stuns them for 40 frames unless
  their AT-Field is up or a researcher's strength protects them.

Every console runs its own game; multiplayer games share one world seed, so
all halls are the same. The travel and finale screens show the standings.

## What goes over the relay

The relay carries x, y, a 16-bit sprite, 16-bit flags and a 7-bit input
value (the server refuses larger inputs), sampled about every 50 ms
(`src/mp.c`):

| Field | Content |
|---|---|
| x, y | feet in the hall; x = -32768 outside a hall |
| sprite | city:4, dir:2, moving:1, AT-Field:1, team:1, versus:1, shirt:3, page:3 |
| flags, page 0 | TOP500 rank:9, CEOs taught:4, retro machines:3 (capped at 7) |
| flags, page 1 | Rmax in 0.1 TFLOP/s, low 16 bits |
| flags, page 2 | Rmax high 8 bits, experience:8 |
| flags, page 3 | retro machines:4 (0..8), nerd look:1 (the character picked on the title) |
| input | hit tag (player id % 127 + 1) of the opponent just hit, held 400 ms |

A peer not heard from for 4 s leaves the hall. `tools/host_test.c
multiplayer` wires two games together through this encoding.

## Testing without the public server

`make qemu-mp` (`scripts/qemu_mp.py`) plays two QEMU consoles against a local
PRG32-Multiplayer-Server (`../PRG32-Multiplayer-Server`, or
`$PRG32_MP_SERVER`; Node 22 or newer), started on 127.0.0.1 with throwaway
secrets:

* each console has its own flash copy with the NVS erased, so its own
  multiplayer identity and no saved server address;
* QEMU's user network runs with `restrict=on` and a single `guestfwd` that
  sends the firmware's compiled server address
  (`CONFIG_PRG32_MULTIPLAYER_SERVER_URL`, which must be `ws://IP:PORT`) to the
  local relay; the guest network is put on that address's /24. The public
  fallback server cannot be reached.

It checks, in teams and then versus, that both consoles are ONLINE in one
room, that each sees the other in Lisbon (on the other team, in teams), that
the feet a console reports to the other are within a pixel of its real
position, and, in versus, that thrown knowledge stuns the opponent. Screens
of both consoles and `mp.json` go to `build/qemu-mp`.
