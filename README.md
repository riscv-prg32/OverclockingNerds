# Overclocking Nerds

A retro game for the [PRG32](https://github.com/riscv-prg32) RISC-V console.
You are an HPC nerd with €100,000 and a dream: a cluster of your own on the
TOP500.

Walk the scrolling halls of thirteen fictional supercomputing expos, from
Lisbon (June 2027) through Madrid, Paris, Brussels, Amsterdam, Copenhagen,
Stockholm, Helsinki, Warsaw, Prague, Vienna and Rome, to the final list in
Hamburg (June 2033).

* **Shop** at the booths of fictional hardware brands. Prices move with the
  market, flash sales come and go, and every expo brings newer parts.
* **Collect** a real open-source software stack at the community booths:
  Linux, Warewulf, ROCm, UCX, Open MPI, Lustre, Slurm, OpenBLAS, HPL, Spack
  and more.
* **Build** the cluster bottom-up in the builder: rack, power, board,
  cooling, CPU, memory, accelerators and network, then the software layers in
  the right order. The cluster report explains every problem the way an HPC
  engineer would.
* **Rank** on the TOP500 (HPL Rmax) and the Green500 (GFLOPS per watt).
  **Rent** nodes through the scheduler to pay for the next upgrade.
  RISC-V CPUs, vector accelerators and DPUs earn an open-ISA research bonus.
* **Fight back** against four fictional rival companies: the Hardware
  Empire, The Cloud Co., skAInet and The AcidGreen Corp. Their agents and
  CEOs throw money temptations. Raise your **AT-Field** with B and throw
  **knowledge and culture** with A. Every expo ends with a CEO boss fight.
* **Meet** professors and researchers who give knowledge, experience,
  inspiration and strength, and find the eight retro machines hidden in the
  halls.
* **Play together**: up to eight consoles in teams (federated Rmax) or
  versus (knowledge duels). See [docs/MULTIPLAYER.md](docs/MULTIPLAYER.md).

The cluster model is functionally correct; see
[docs/HPC_MODEL.md](docs/HPC_MODEL.md). Brands, expos, rivals and their CEOs
are fictional. Software names are real open-source projects.

## Controls

| Input | Action |
|---|---|
| D-pad | Walk the hall; move in menus |
| A | Shop, take software, talk, choose; elsewhere throw knowledge (hold to keep throwing) |
| B | AT-Field; back in menus |
| C | Inventory: sell parts |
| D | Cluster builder |
| L / R | Shops: smallest / largest quantity; builder: previous / next tab |
| START | Pause: report, HPC tip, save, leave the expo |

## Building

You need the ESP-IDF RISC-V toolchain (`riscv32-esp-elf-gcc`) and a
PRG32 checkout next to this one (`../PRG32`, or set `PRG32_REPO`).

```sh
make test        # host tests: model, smoke, rivals, multiplayer, balance
make shots       # host screenshots into build/shots
make cartridge   # dist/overclocking-nerds-{esp32c6,qemu}.prg32
make qemu        # drive two expos on QEMU, screens in build/qemu-check
make qemu-mp     # two QEMU consoles in teams and versus on a local relay
make preview     # the full tour on QEMU, recording assets/store/preview.mp4
make store       # the Cartridge Store bundle in dist/
```

The cartridge is portable (`--portable`), uses a 128 KiB RAM window and
optionally the multiplayer feature. `make qemu` needs the PRG32 patched QEMU
(`PRG32_QEMU`, or `../espressif-qemu/build`): Espressif QEMU releases older
than esp-develop-9.2.2-20260417 drop interrupts and stall the firmware.

## Layout

| Path | Content |
|---|---|
| `src/` | the game in portable C99: model (`hpc.c`), world, game logic, multiplayer, rendering, audio, the PRG32 bridge |
| `tools/` | asset and music generators, host tests, bundle validator |
| `scripts/` | cartridge build, QEMU driver and recorder, Store bundle packer |
| `metadata/` | Store metadata and colophon |
| `docs/` | the HPC model and multiplayer |

## License

MIT. See [LICENSE](LICENSE).
