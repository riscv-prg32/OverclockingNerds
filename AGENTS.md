# Notes for coding agents

## Ground rules

* The game is one portable PRG32 cartridge: C99, no libgcc (use `on_muldiv`
  and friends in `src/util.c` for wide products and division), no pointers in
  static data (tables hold indices, text lives in NUL-separated pools read with
  `on_str`), no floating point.
* Limits: the package (image, AUDIO block, Store trailer) ≤ 131,072 B and the
  RAM window ≤ 131,072 B. `scripts/build.sh` prints both; RAM is the tight
  one (about 280 B free). Static tables that are not written belong
  in `const`.
* `src/cartridge_all.c` builds everything as one translation unit; add a new
  source file there, in `Makefile` `SRCS` and in `scripts/qemu_run.py`
  (`game_layout`).
* Brands, rival companies, their CEOs and the expos are fictional; never use
  real company names, logos or likenesses. Software names are real
  open-source projects. The retro machines are generic homages without names
  or logos, except the PRG32 pad.
* The HPC model must stay functionally correct: it teaches. Change
  `src/hpc.c` together with `docs/HPC_MODEL.md` and `tools/host_test.c model`.

## Checks

```sh
make test       # must print model/rivals/multiplayer ok and a balance line
make shots      # look at the PNGs/PPMs you touched
make cartridge  # package and RAM within limits
make qemu       # two expos on QEMU with the PRG32 patched QEMU
make qemu-mp    # two QEMU consoles, teams and versus, on a local relay
```

On QEMU the firmware's restart hotkey is A+B+DOWN and keys are held 120 ms:
the driver keeps those three keys apart. Hardware tests overwrite cartridge
slots: always report which slots were written or erased. The ESP32-P4 is
bring-up only: never call a P4 feature supported.

## Multiplayer

Do not use the public multiplayer server in tests without the project lead's
approval; run a local PRG32-Multiplayer-Server instead
(`make qemu-mp`, `docs/MULTIPLAYER.md`). The relay refuses input values above 0x7f.
