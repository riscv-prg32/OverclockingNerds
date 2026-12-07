/* The exhibition hall: a 60x40-cell map (960x640 pixels, three screens by
 * three) generated per city from a seed. Four rows of six booth plots are
 * separated by aisles; every hardware brand and the four open-source
 * community booths get a plot, the last two go to rival companies. Below them: the
 * coffee bar, the info desk, the keynote stage, and the exit doors. */
#include "on.h"
#include "gen/assets.h"

#define BX0 4
#define BDX 9
#define BY0 4
#define BDY 7
#define B_COFFEE_ID 22
#define B_INFO_ID 23

static uint8_t max_gen(uint8_t city) { return (uint8_t)(city >= 12 ? 3 : city / 3); }

static int is_solid_tile(uint8_t t) {
  return t == TL_WALLTOP || t == TL_WALLFACE || t == TL_WINDOW || t == TL_POSTER ||
         t == TL_DOOR || t == TL_BOOTHBACK || t == TL_BOOTHSCREEN || t == TL_BOOTHFLOOR ||
         t == TL_COUNTERL || t == TL_COUNTERM || t == TL_COUNTERR || t == TL_STAGE;
}

static void booth_tiles(World *w, const Booth *b, int lounge) {
  int x, y;
  for (y = 0; y < 4; ++y)
    for (x = 0; x < 6; ++x) {
      uint8_t t;
      if (lounge) continue;
      if (y == 0) t = (x == 4) ? TL_BOOTHSCREEN : TL_BOOTHBACK;
      else if (y < 3) t = TL_BOOTHFLOOR;
      else t = x == 0 ? TL_COUNTERL : (x == 5 ? TL_COUNTERR : TL_COUNTERM);
      w->base[b->y + y][b->x + x] = t;
    }
}

static void stock_booth(World *w, Booth *b, uint8_t city, uint32_t *seed) {
  uint8_t cand[32], n = 0, i, mg = max_gen(city);
  const Brand *br = &on_brands[b->brand];
  for (i = 0; i < on_item_count && n < 32; ++i)
    if (on_items[i].brand == b->brand && on_items[i].gen <= mg) cand[n++] = i;
  /* software booths: shuffle, but the essential packages (a working
     MPI + BLAS + HPL + scheduler stack, the GPU runtimes, UCX, Lustre)
     are always on the shelf */
  if (n > BOOTH_ITEMS) {
    uint8_t k = 0;
    for (i = 0; i < n; ++i) {
      uint8_t j = (uint8_t)on_range(seed, 0, n - 1u), t = cand[i];
      cand[i] = cand[j];
      cand[j] = t;
    }
    for (i = 0; i < n; ++i) {
      uint16_t x = on_items[cand[i]].d;
      if (x == SWX_OMPI || x == SWX_OPENBLAS || x == SWX_HPL || x == SWX_SLURM || x == SWX_ROCM ||
          x == SWX_L0 || x == SWX_UCX || x == SWX_LUSTRE) {
        uint8_t t = cand[k]; cand[k] = cand[i]; cand[i] = t; k++;
      }
    }
    n = BOOTH_ITEMS;
  }
  /* order by catalogue index (keeps categories together) */
  for (i = 1; i < n; ++i) {
    uint8_t k = i;
    while (k > 0 && cand[k - 1] > cand[k]) { uint8_t t = cand[k]; cand[k] = cand[k - 1]; cand[k - 1] = t; k--; }
  }
  b->nitems = n;
  for (i = 0; i < n; ++i) {
    const Item *it = &on_items[cand[i]];
    uint32_t base;
    b->item[i] = cand[i];
    if (br->kind == BRAND_SW) { b->stock[i] = 999; continue; }
    /* stock grows with the market; flagships are scarce */
    base = it->price > 50000u ? 2u : it->price > 10000u ? 8u : it->price > 2000u ? 16u : 40u;
    base = base * (2u + city) * (2u + city) / 4u; /* the market grows list after list */
    if (base > 600u) base = 600u;
    if (it->gen + 1u < mg) base += base; /* old stock clearance */
    b->stock[i] = (uint16_t)on_range(seed, base / 2u, base + base / 2u);
    /* sold out, but never the first (oldest, cheapest) part of a category on
       this shelf: every hall can build a node */
    if (on_range(seed, 0, 9) == 0 && i > 0 && on_items[cand[i - 1]].cat == it->cat) b->stock[i] = 0;
  }
  b->offer_slot = 0xFF;
  b->vendor_look = (uint8_t)on_range(seed, 0, 255);
}

/* A rival company's booth: black, locked boxes and nothing to take. */
static void evil_booth(World *w, Booth *b, uint8_t faction) {
  b->brand = (uint8_t)(BRAND_EVIL0 + faction - 1u);
  b->nitems = 0;
  b->offer_slot = 0xFF;
  b->vendor_look = (uint8_t)(faction * 37u);
  w->evil[faction] = (uint8_t)(b - w->booth);
  booth_tiles(w, b, 0);
}

void world_build(World *w, uint8_t city, uint32_t seed) {
  int x, y, i;
  uint8_t order[24], ev[4] = {FACTION_EMPIRE, FACTION_CLOUD, FACTION_SKAINET, FACTION_ACIDGREEN};
  uint32_t s = seed ^ (0xA5A5u + city * 7919u);
  on_memset(w, 0, sizeof(*w));
  w->carpet = on_cities[city].carpet;
  for (y = 0; y < MAP_H; ++y)
    for (x = 0; x < MAP_W; ++x) {
      uint8_t t = TL_CARPET;
      if (on_range(&s, 0, 23) == 0) t = TL_CARPET2;
      if (x >= 28 && x <= 30) t = TL_AISLE;
      if (y == 9 || y == 16 || y == 23 || y == 30 || y == 37) t = TL_AISLE;
      if (y == 0 || y == MAP_H - 1 || x == 0 || x == MAP_W - 1) t = TL_WALLTOP;
      else if (y == 1) t = (x % 6 == 3) ? TL_WINDOW : (x % 12 == 9 ? TL_POSTER : TL_WALLFACE);
      w->base[y][x] = t;
      w->over[y][x] = 0xFF;
    }
  /* exit doors */
  w->exit_x = 29; w->exit_y = MAP_H - 1;
  w->base[MAP_H - 1][29] = TL_DOOR; w->base[MAP_H - 1][30] = TL_DOOR;
  w->base[MAP_H - 2][29] = TL_ENTRANCE; w->base[MAP_H - 2][30] = TL_ENTRANCE;
  w->base[MAP_H - 2][28] = TL_ENTRANCE;

  /* booth plots: 6 columns x 4 rows; plots in column 3 straddle the aisle,
     so use columns 0,1,2 left of it and 3,4,5 right of it */
  for (i = 0; i < 24; ++i) order[i] = (uint8_t)i;
  for (i = 23; i > 0; --i) {
    int j = (int)on_range(&s, 0, (uint32_t)i);
    uint8_t t = order[i]; order[i] = order[j]; order[j] = t;
  }
  for (i = 3; i > 0; --i) {
    int j = (int)on_range(&s, 0, (uint32_t)i);
    uint8_t t = ev[i]; ev[i] = ev[j]; ev[j] = t;
  }
  w->nbooth = 0;
  for (i = 0; i < 24; ++i) {
    int col = order[i] % 6, row = order[i] / 6;
    Booth *b = &w->booth[w->nbooth];
    b->x = (uint8_t)(BX0 + col * BDX + (col >= 3 ? 1 : 0));
    b->y = (uint8_t)(BY0 + row * BDY);
    b->offer_slot = 0xFF;
    if (i < 22) {
      b->brand = (uint8_t)i; /* brands 0..21: 18 hardware + 4 software */
      stock_booth(w, b, city, &s);
      booth_tiles(w, b, 0);
    } else {
      /* the first two rival companies take the last two plots */
      b->brand = 0xFF;
      evil_booth(w, b, ev[i - 22]);
    }
    w->nbooth++;
  }
  /* the other two rival booths sit on the bottom row */
  {
    Booth *b = &w->booth[w->nbooth++];
    b->x = 12; b->y = 32; evil_booth(w, b, ev[2]);
    b = &w->booth[w->nbooth++];
    b->x = 32; b->y = 32; evil_booth(w, b, ev[3]);
  }
  /* coffee bar (left) and info desk (centre) as booths */
  {
    Booth *b = &w->booth[w->nbooth++];
    b->x = 4; b->y = 32; b->brand = B_COFFEE_ID; b->nitems = 0; b->offer_slot = 0xFF;
    b->vendor_look = 3;
    booth_tiles(w, b, 0);
    w->over[32][5] = TL_COFFEE; w->over[32][7] = TL_COFFEE;
    w->coffee_x = 4; w->coffee_y = 35;
  }
  {
    Booth *b = &w->booth[w->nbooth++];
    b->x = 21; b->y = 32; b->brand = B_INFO_ID; b->nitems = 0; b->offer_slot = 0xFF;
    b->vendor_look = 9;
    for (x = 0; x < 6; ++x) w->over[35][21 + x] = TL_INFODESK;
    w->over[33][21] = TL_PLANT; w->over[33][26] = TL_PLANT;
    w->info_x = 21; w->info_y = 35;
  }
  /* keynote stage with an exhibition rack and ropes */
  for (y = 31; y <= 35; ++y)
    for (x = 40; x <= 55; ++x) w->base[y][x] = TL_STAGE;
  w->over[31][44] = TL_RACKDISP; w->over[31][45] = TL_RACKDISP; w->over[31][46] = TL_RACKDISP;
  w->over[31][50] = TL_RACKDISP; w->over[31][51] = TL_RACKDISP;
  for (x = 41; x <= 54; x += 2) w->over[36][x] = TL_ROPE;
  /* decoration */
  w->over[3][2] = TL_PLANT; w->over[3][57] = TL_PLANT;
  w->over[37][2] = TL_CRATES; w->over[37][57] = TL_PLANT;
  w->over[36][19] = TL_BIN; w->over[36][39] = TL_BIN;
  w->over[2][28] = TL_PLANT; w->over[2][30] = TL_PLANT;
  for (y = 9; y <= 26; y += 8) { w->over[y][1] = TL_PILLAR; w->over[y][58] = TL_PILLAR; }
  w->over[37][14] = TL_PLANT; w->over[37][36] = TL_PLANT;
}

int world_solid(const World *w, int px, int py) {
  int cx = px >> 4, cy = py >> 4;
  uint8_t o;
  if (cx < 0 || cy < 0 || cx >= MAP_W || cy >= MAP_H) return 1;
  if (is_solid_tile(w->base[cy][cx])) return 1;
  o = w->over[cy][cx];
  return o != 0xFF && o != TL_SHADOW;
}

/* booth whose counter is at cell (cx, cy), or -1 */
int world_booth_at_counter(const World *w, int cx, int cy) {
  int i;
  for (i = 0; i < w->nbooth; ++i) {
    const Booth *b = &w->booth[i];
    if (b->brand == 0xFF) continue;
    if (cy == b->y + 3 && cx >= b->x && cx < b->x + 6) return i;
  }
  return -1;
}

uint8_t world_cell_accent(const World *w, int cx, int cy) {
  int i;
  uint8_t t = w->base[cy][cx];
  if (t == TL_CARPET || t == TL_CARPET2) return w->carpet;
  if (t == TL_BOOTHBACK || t == TL_BOOTHSCREEN || t == TL_BOOTHFLOOR || t == TL_COUNTERL ||
      t == TL_COUNTERM || t == TL_COUNTERR) {
    for (i = 0; i < w->nbooth; ++i) {
      const Booth *b = &w->booth[i];
      if (cx >= b->x && cx < b->x + 6 && cy >= b->y && cy < b->y + 4 && b->brand != 0xFF)
        return on_brands[b->brand].accent;
    }
  }
  return 0xFF;
}
