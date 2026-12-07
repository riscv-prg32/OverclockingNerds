#!/usr/bin/env bash
# Build the Overclocking Nerds cartridges for every PRG32 target.
#
#   scripts/build.sh            # esp32c6 + qemu
#   scripts/build.sh qemu       # one architecture
#
# Environment:
#   PRG32_REPO   path to the PRG32 repository (default ../PRG32)
#
# Outputs dist/overclocking-nerds-<arch>.prg32 with the Store trailer
# (metadata, icon, screenshot, colophon), dist/SHA256SUMS, and prints the
# budgets. Packaging success is not evidence of runtime success: run
# scripts/qemu_run.py for QEMU and test the hardware by hand.
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
prg32_repo="$(cd "${PRG32_REPO:-"$repo_dir/../PRG32"}" && pwd)"
name="overclocking-nerds"
cart_ram_kib=128         # the PRG32 default cartridge window
package_limit=131072     # one cartridge slot: image, AUDIO block and Store trailer

if ! command -v riscv32-esp-elf-gcc >/dev/null 2>&1; then
  toolchain="$(ls -d "$HOME"/.espressif/tools/riscv32-esp-elf/*/riscv32-esp-elf/bin 2>/dev/null | tail -1 || true)"
  [[ -n "$toolchain" ]] && export PATH="$toolchain:$PATH"
fi
command -v riscv32-esp-elf-gcc >/dev/null 2>&1 || {
  echo "error: riscv32-esp-elf-gcc not found; install ESP-IDF or its RISC-V toolchain" >&2
  exit 2
}

archs=("$@")
[[ ${#archs[@]} -eq 0 ]] && archs=(esp32c6 qemu)
build_dir="$repo_dir/build"
dist_dir="$repo_dir/dist"
mkdir -p "$build_dir" "$dist_dir"
prg32() { (cd "$prg32_repo" && python3 -m prg32 "$@"); }
# Minimal freestanding string.h shim for the cartridge translation unit.
export CPATH="$repo_dir/sdk${CPATH:+:$CPATH}"

# 1. Generated tables, music and SFX instruments (deterministic; committed).
python3 "$repo_dir/tools/gen_assets.py" >/dev/null
python3 "$repo_dir/tools/gen_music.py" >/dev/null
python3 "$prg32_repo/tools/prg32audio_pack.py" "$repo_dir/audio/audio.json" \
  --out "$build_dir/audio.block" >/dev/null

# 2. Portable cartridges carry no relocations: prove the image is load-address independent.
PRG32_REPO="$prg32_repo" python3 "$repo_dir/tools/check_relocatable.py" | tail -1

for arch in "${archs[@]}"; do
  raw="$build_dir/$name-$arch.raw.prg32"
  out="$dist_dir/$name-$arch.prg32"
  log="$build_dir/$name-$arch.build.log"
  # 3. Nothing is required: without saves, MOD music, buses, keys or a mouse
  # the game still runs (silent music, no CONTINUE, D-pad only).
  prg32 cartridge build "$repo_dir/src/cartridge_all.c" \
    --portable \
    --optional-feature audio \
    --optional-feature audio_plus \
    --optional-feature audio_buses \
    --optional-feature audio_mod \
    --optional-feature saves \
    --optional-feature sprites \
    --optional-feature read_key \
    --optional-feature read_mouse \
    --optional-feature multiplayer \
    --multiplayer \
    --entry-prefix onerd \
    --name "Overclocking Nerds" \
    --architecture "$arch" \
    --cart-ram-kib "$cart_ram_kib" \
    --audio-block "$build_dir/audio.block" \
    --out "$raw" > "$log" 2>&1 || { cat "$log" >&2; exit 1; }
  mem="$(grep -o 'mem=[0-9]*' "$log" | tail -1 | cut -d= -f2)"

  if [[ -f "$repo_dir/assets/store/icon.png" && -f "$repo_dir/assets/store/screenshot.png" ]]; then
    prg32 store attach-metadata "$raw" --out "$out" \
      --metadata "$repo_dir/metadata/metadata.json" \
      --icon "$repo_dir/assets/store/icon.png" \
      --screenshot "$repo_dir/assets/store/screenshot.png" \
      --colophon "$repo_dir/metadata/colophon.json" \
      --architecture "$arch" >/dev/null
  else
    echo "note: assets/store art missing; $out has no Store trailer" >&2
    cp "$raw" "$out"
  fi
  size=$(wc -c < "$out" | tr -d ' ')
  echo "$out: package $size/$package_limit, RAM $mem/$(( cart_ram_kib * 1024 ))"
  (( size <= package_limit )) || { echo "error: package too large" >&2; exit 1; }
  (( mem <= cart_ram_kib * 1024 )) || { echo "error: executable RAM exceeded" >&2; exit 1; }
  prg32 cartridge summary "$out" > "$build_dir/$name-$arch.summary.json"
done
(cd "$dist_dir" && shasum -a 256 $name-*.prg32 > SHA256SUMS)
echo "summaries in build/*.summary.json; checksums in dist/SHA256SUMS"
