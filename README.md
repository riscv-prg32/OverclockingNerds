# Overclocking Nerds

![Overclocking Nerds title screen](docs/images/title.png)

A retro game for the [PRG32](https://github.com/riscv-prg32) RISC-V console.
You are an HPC nerd, a he-nerd or a she-nerd as you choose on the title
screen, with €100,000 and a dream: a cluster of your own on the TOP500.

Walk the scrolling halls of thirteen fictional supercomputing expos, from
Lisbon (June 2027) through Madrid, Paris, Brussels, Amsterdam, Copenhagen,
Stockholm, Helsinki, Warsaw, Prague, Vienna and Rome, to the final list in
Hamburg (June 2033).

▶ **Trailer:** [assets/store/preview.mp4](assets/store/preview.mp4), 60 s of
real gameplay recorded on QEMU with the game's own music and sound.

* **Shop** at the booths of fictional hardware brands: walk up to a counter
  and the hint tells you what it sells ("A:SHOP GPUs", "A:SHOP Storage").
  Prices move with the market, flash sales come and go, and every expo
  brings newer parts.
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
  **knowledge and culture** with A. Every expo has CEO bosses to teach (the
  Emperor, the Cloud Baroness, the Overmind and the Sole Supplier); in
  Hamburg all four are waiting.
* **Beware of spies**, who serve nobody and hunt CEOs and nerds alike for
  industrial secrets: a spy agent in a trench coat, and the honey-trap
  agents, **swallows** (she-spies) and **ravens** (he-spies), who charm
  your tuning notes (experience) or blueprints (money) out of you. A secret
  leaked from a CEO weakens them. Knowledge shoos a spy away; the AT-Field
  keeps them out.
* **Meet** professors and researchers who give knowledge, experience,
  inspiration and strength, and find the eight retro machines hidden in the
  halls.
* **Play together**: up to eight consoles in teams (federated Rmax) or
  versus (knowledge duels). See [docs/MULTIPLAYER.md](docs/MULTIPLAYER.md).

The cluster model is functionally correct; see
[docs/HPC_MODEL.md](docs/HPC_MODEL.md). Brands, expos, rivals and their CEOs
are fictional. Software names are real open-source projects.

## Screenshots

All screenshots are real frames from the cartridge running in the PRG32
firmware on QEMU (`make preview`, `make qemu-mp`).

| | |
|---|---|
| ![The Lisbon expo intro](docs/images/intro.png) | ![The Lisbon hall: a booth hint, a professor and a flash sale](docs/images/hall.png) |
| **Thirteen expos**, each with its budget, the #500 entry to beat and its CEO bosses. | **The halls** scroll; booths say what they sell, professors give knowledge, flash sales come and go. |
| ![An HPC tip at the info desk](docs/images/tip.png) | ![A retro machine found in the hall](docs/images/retro.png) |
| **HPC tips** at the info desk explain the model behind the game. | **Eight retro machines** are hidden in the halls, ending with the PRG32 pad. |
| ![The cluster builder, hardware tab](docs/images/build.png) | ![The cluster builder, software tab](docs/images/stack.png) |
| **The builder**: the node bottom-up, from rack and power to accelerators and network… | …then the **open-source stack** layer by layer, from Rocky Linux to HPL. |
| ![The cluster report with diagnostics](docs/images/report.png) | ![The TOP500 June 2027 list and the map of the tour](docs/images/travel.png) |
| **The cluster report** gives Rmax, efficiency and power, and diagnoses problems like an HPC engineer. | **The list**: TOP500 and Green500 after every expo, renting income, and the next city. |
| ![The Madrid hall with the Cloud Baroness](docs/images/madrid_hall.png) | ![A hall full of booths](docs/images/hall_gpus.png) |
| **Rival companies** have booths, agents and CEOs; raise the AT-Field and talk back. | **Fictional brands** sell CPUs, GPUs, memory, storage, network and more. |
| ![The Hamburg Summit intro](docs/images/hamburg.png) | ![The Hamburg hall](docs/images/hamburg_hall.png) |
| **Hamburg, June 2033**: the final list, with all four rival CEOs. | Every hall has its own look, from Lisbon's red carpet to Hamburg's blue. |

**Multiplayer**, two QEMU consoles side by side:

![Teams: each console sees the other player, a he-nerd or a she-nerd, with name and team colour](docs/images/mp_teams.png)

![Versus: a knowledge duel stuns the opponent](docs/images/mp_versus.png)

## Controls

| Input | Action |
|---|---|
| D-pad | Walk the hall; move in menus; LEFT/RIGHT on the title: he-nerd or she-nerd |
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
make store-art   # the Store screenshot from that tour's captures
make store       # the Cartridge Store bundle in dist/ (validated, never published)
```

The cartridge is portable (`--portable`), uses a 128 KiB RAM window and
optionally the multiplayer feature. `make qemu` needs the PRG32 patched QEMU
(`PRG32_QEMU`, or `../espressif-qemu/build`): Espressif QEMU releases older
than esp-develop-9.2.2-20260417 drop interrupts and stall the firmware.
`make qemu-mp` runs a local PRG32-Multiplayer-Server and never reaches the
public one. After `make preview`, `python3 scripts/qemu_run.py
--remaster-audio --out build/qemu-preview` redoes the trailer's soundtrack
without recording the tour again.

## Where it runs

| Target | Tested |
|---|---|
| PRG32 firmware on QEMU | the full tour to Hamburg; two consoles in teams and versus |
| ESP32-C6 board | about 3 minutes in the halls, no reset, about 21 frames/s |
| PRG32-QT | 600 frames in the headless runner |
| PRG32-iOS | the core's lockstep test on both cartridges (the app itself not run) |
| ESP32-P4 | bring-up only: the game ran without a reset; not a supported target |

## Layout

| Path | Content |
|---|---|
| `src/` | the game in portable C99: model (`hpc.c`), world, game logic, multiplayer, rendering, audio, the PRG32 bridge |
| `tools/` | asset and music generators, host tests, bundle validator |
| `scripts/` | cartridge build, QEMU driver and recorder, Store bundle packer |
| `metadata/` | Store metadata and colophon |
| `docs/` | the HPC model, multiplayer, and the README screenshots (`docs/images/`) |
| `assets/store/` | the Store icon, screenshot and trailer |

## License

MIT. See [LICENSE](LICENSE).
