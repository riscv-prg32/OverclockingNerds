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
| flags, page 3 | retro machines:4 (0..8) |
| input | hit tag (player id % 127 + 1) of the opponent just hit, held 400 ms |

A peer not heard from for 4 s leaves the hall. `tools/host_test.c
multiplayer` wires two games together through this encoding.

## Testing without the public server

Run a local PRG32-Multiplayer-Server (`npm start`, Node 22, port 8081) and
point the consoles at it; the QEMU firmware's compiled server address can be
forwarded to the local server with QEMU's `guestfwd`.
