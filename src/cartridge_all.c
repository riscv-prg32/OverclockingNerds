/* Single translation unit for the PRG32 cartridge builder (it takes one
 * source file). no-tree-loop-distribute-patterns keeps GCC from turning
 * loops into memset/memcpy calls: a cartridge has no C library. */
#pragma GCC optimize ("no-tree-loop-distribute-patterns")
#include "util.c"
#include "data.c"
#include "hpc.c"
#include "gfx.c"
#include "world.c"
#include "game.c"
#include "mp.c"
#include "ui.c"
#include "audio.c"
#include "prg32_cartridge.c"
