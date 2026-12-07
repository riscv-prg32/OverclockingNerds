/* Game state machine: title, city intro, exhibition floor, shop, inventory,
 * cluster builder, travel with the TOP500 list, and the Hamburg finale.
 * Deterministic for a given seed and input sequence; time advances by the
 * dt_ms the platform passes (clamped). */
#include "on.h"
#include "gen/assets.h"
#include "ui_layout.h"

#define FIX 16
#define DAY_GAME_MS (9u * 3600u * 1000u)  /* 09:00 to 18:00 */
#define DAY_REAL_MS 240000u               /* four real minutes */
#define HALF_YEAR_H 4380u

static const uint16_t qty_steps[10] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};

void game_sfx(Game *g, uint8_t id) {
  if (g->nsfx < 4) g->sfx[g->nsfx++] = id;
}

void game_message(Game *g, const char *text, uint8_t col) {
  on_strcpy(g->msg, text, (int)sizeof(g->msg));
  g->msg_t = 150;
  g->msg_col = col;
}

static void set_mode(Game *g, uint8_t m) {
  g->prev_mode = g->mode;
  g->mode = m;
  g->mode_t = 0;
}

void game_eval(Game *g) {
  hpc_evaluate(&g->s.design, g->s.inv, g->s.city, &g->ev);
  g->ev_dirty = 0;
}

void game_init(Game *g, uint32_t seed) {
  int i;
  on_memset(g, 0, sizeof(*g));
  g->rng = seed ? seed : 0xC0FFEEu;
  g->mode = MODE_TITLE;
  g->music = MUS_TITLE;
  for (i = 0; i < SL_COUNT; ++i) { g->s.design.hw[i] = NOITEM; g->s.design.n[i] = 1; }
  for (i = 0; i < LY_COUNT; ++i) g->s.design.sw[i] = NOITEM;
  g->ev_dirty = 1;
}

void game_new(Game *g) {
  int i;
  SaveData *s = &g->s;
  on_memset(s, 0, sizeof(*s));
  s->magic = SAVE_MAGIC;
  s->version = SAVE_VERSION;
  s->money = 100000;
  s->seed = on_rand(&g->rng);
  s->started = 1;
  s->player_she = g->she;   /* chosen on the title: a he-nerd or a she-nerd */
  s->player_skin = g->she ? CR_SKIN_B : CR_SKIN_A;
  s->player_hair = g->she ? CR_HAIR_R : CR_HAIR_B;
  s->player_shirt = CR_CL_GREEN;
  for (i = 0; i < SL_COUNT; ++i) { s->design.hw[i] = NOITEM; s->design.n[i] = 1; }
  for (i = 0; i < LY_COUNT; ++i) s->design.sw[i] = NOITEM;
  game_start_city(g, 0);
}

int game_load(Game *g, const SaveData *sd) {
  if (sd->magic != SAVE_MAGIC || sd->version != SAVE_VERSION || sd->city >= CITY_COUNT) return 0;
  g->s = *sd;
  hpc_fix_design(&g->s.design);
  game_start_city(g, g->s.city);
  return 1;
}

/* ---- market -------------------------------------------------------------- */
static void market_init(Game *g) {
  uint8_t i, mg = (uint8_t)(g->s.city >= 12 ? 3 : g->s.city / 3);
  for (i = 0; i < on_item_count; ++i) {
    uint32_t idx = 1024u;
    int age = (int)mg - (int)on_items[i].gen;
    while (age-- > 0) idx = idx * 82u / 100u; /* a new generation pushes old prices down */
    idx = on_muldiv(idx, on_range(&g->rng, 92, 110), 100u);
    g->price_idx[i] = (uint16_t)idx;
    g->trend[i] = 0;
  }
}

int32_t game_price(const Game *g, uint8_t item, const Booth *b, int slot) {
  const Item *it = &on_items[item];
  uint32_t p;
  if (it->cat == CAT_SW) return 0;
  p = on_muldiv(it->price, g->price_idx[item], 1024u);
  if (b && slot >= 0) {
    if (b->stock[slot] > 0 && b->stock[slot] < 3) p = p * 110u / 100u;
    if (b->offer_slot == slot && b->offer_left) p = p * (100u - b->offer_pct) / 100u;
  }
  return (int32_t)(p ? p : 1u);
}

int32_t game_sell_price(const Game *g, uint8_t item) {
  if (on_items[item].cat == CAT_SW) return 0;
  return (int32_t)on_muldiv(on_items[item].price, g->price_idx[item], 1024u) * 55 / 100;
}

static void market_tick(Game *g) {
  uint8_t i;
  for (i = 0; i < on_item_count; ++i) {
    int32_t idx = g->price_idx[i];
    int32_t step = (int32_t)on_range(&g->rng, 0, 24) - 12; /* +-1.2% */
    int32_t target = 1024;
    uint8_t mg = (uint8_t)(g->s.city >= 12 ? 3 : g->s.city / 3);
    int age = (int)mg - (int)on_items[i].gen;
    while (age-- > 0) target = target * 82 / 100;
    step += (target - idx) / 64;
    idx += idx * step / 1000;
    if (idx < target * 60 / 100) idx = target * 60 / 100;
    if (idx > target * 170 / 100) idx = target * 170 / 100;
    g->trend[i] = (int8_t)(step > 2 ? 1 : step < -2 ? -1 : 0);
    g->price_idx[i] = (uint16_t)idx;
  }
}

static void offers_tick(Game *g, uint32_t dt) {
  uint8_t i;
  for (i = 0; i < g->world.nbooth; ++i) {
    Booth *b = &g->world.booth[i];
    if (b->offer_left) {
      b->offer_left = (uint16_t)(b->offer_left > dt ? b->offer_left - dt : 0);
      if (!b->offer_left) { b->offer_slot = 0xFF; if (g->offer_booth == i) g->offer_booth = 0xFF; }
    }
  }
  if (g->offer_timer > dt) { g->offer_timer = (uint16_t)(g->offer_timer - dt); return; }
  g->offer_timer = (uint16_t)on_range(&g->rng, 18000, 32000); /* 18 to 32 s */
  for (i = 0; i < 12; ++i) {
    uint8_t bi = (uint8_t)on_range(&g->rng, 0, g->world.nbooth - 1u);
    Booth *b = &g->world.booth[bi];
    uint8_t sl;
    if (b->brand == 0xFF || on_brands[b->brand].kind != BRAND_HW || b->nitems == 0 || b->offer_left) continue;
    sl = (uint8_t)on_range(&g->rng, 0, b->nitems - 1u);
    if (b->stock[sl] == 0) continue;
    b->offer_slot = sl;
    b->offer_pct = (uint8_t)(on_range(&g->rng, 4, 10) * 5u);
    b->offer_left = 30000; /* ms */
    g->offer_booth = bi;
    {
      char m[48];
      char pct[6];
      on_strcpy(m, "FLASH SALE! ", 48);
      on_strcat(m, on_brands[b->brand].name, 48);
      on_strcat(m, " -", 48);
      on_fmt_u(pct, b->offer_pct);
      on_strcat(m, pct, 48);
      on_strcat(m, "%", 48);
      game_message(g, m, K_GOLD4);
    }
    game_sfx(g, SFX_OFFER);
    break;
  }
}

/* ---- buying and selling ------------------------------------------------- */
int game_buy(Game *g, uint8_t bi, uint8_t slot, uint32_t qty) {
  Booth *b = &g->world.booth[bi];
  uint8_t item = b->item[slot];
  int32_t unit, total;
  if (slot >= b->nitems || qty == 0) return 0;
  if (on_items[item].cat == CAT_SW) {
    if (g->s.inv[item]) { game_message(g, "Already in your stack collection.", K_STEEL6); return 0; }
    if (!b->stock[slot]) { game_message(g, "Closed by the Empire! Try another expo.", K_RED3); game_sfx(g, SFX_ERR); return 0; }
    g->s.inv[item] = 1;
    game_sfx(g, SFX_PICK);
    game_message(g, "Open source: free to take. Thanks!", K_GREEN4);
    g->ev_dirty = 1;
    return 1;
  }
  if (b->stock[slot] < qty) qty = b->stock[slot];
  if (qty == 0) { game_message(g, "Sold out!", K_RED3); game_sfx(g, SFX_ERR); return 0; }
  unit = game_price(g, item, b, slot);
  if ((uint32_t)unit * qty / qty != (uint32_t)unit || (int32_t)(unit * (int32_t)qty) < 0) return 0;
  total = unit * (int32_t)qty;
  if (total > g->s.money) {
    game_message(g, "Not enough budget for that.", K_RED3);
    game_sfx(g, SFX_ERR);
    return 0;
  }
  if ((uint32_t)g->s.inv[item] + qty > 60000u) return 0;
  g->s.money -= total;
  g->s.total_spent += (uint32_t)total;
  g->s.inv[item] = (uint16_t)(g->s.inv[item] + qty);
  b->stock[slot] = (uint16_t)(b->stock[slot] - qty);
  {
    /* demand pushes the price up */
    uint32_t bump = qty * 1024u / (b->stock[slot] + 40u);
    if (bump > 120u) bump = 120u;
    g->price_idx[item] = (uint16_t)(g->price_idx[item] + bump / 4u);
    if (bump) g->trend[item] = 1;
  }
  game_sfx(g, SFX_BUY);
  g->ev_dirty = 1;
  return 1;
}

int game_sell(Game *g, uint8_t item, uint32_t qty) {
  int32_t unit;
  if (on_items[item].cat == CAT_SW) { game_message(g, "Open source can't be sold - share it!", K_STEEL6); return 0; }
  if (qty > g->s.inv[item]) qty = g->s.inv[item];
  if (!qty) return 0;
  unit = game_sell_price(g, item);
  g->s.inv[item] = (uint16_t)(g->s.inv[item] - qty);
  g->s.money += unit * (int32_t)qty;
  g->ev_dirty = 1;
  game_sfx(g, SFX_SELL);
  return 1;
}

/* ---- city ---------------------------------------------------------------- */
static void spawn_npc(Game *g, Npc *n, int faction) {
  int tries;
  for (tries = 0; tries < 60; ++tries) {
    int cx = (int)on_range(&g->rng, 2, MAP_W - 3), cy = (int)on_range(&g->rng, 3, MAP_H - 8);
    if (world_solid(&g->world, cx * 16 + 8, cy * 16 + 12)) continue;
    n->x = (cx * 16 + 8) * FIX;
    n->y = (cy * 16 + 12) * FIX;
    break;
  }
  n->tx = (int16_t)(n->x / FIX / 16);
  n->ty = (int16_t)(n->y / FIX / 16);
  n->rival = (uint8_t)faction;
  n->boss = 0;
  n->stun = 0;
  n->spy = SPY_NONE;
  n->she = (uint8_t)on_range(&g->rng, 0, 1);   /* as many she-nerds as he-nerds */
  n->skin = (uint8_t)on_range(&g->rng, CR_SKIN_A, CR_SKIN_C);
  n->hair = (uint8_t)on_range(&g->rng, CR_HAIR_K, CR_HAIR_G);
  n->shirt = (uint8_t)on_range(&g->rng, CR_CL_BLUE, CR_CL_WHITE);
  n->pants = (uint8_t)(on_range(&g->rng, 0, 2) == 0 ? CR_CL_KHAKI : on_range(&g->rng, 0, 1) ? CR_CL_JEANS : CR_CL_DARK);
  /* faction suits */
  if (faction == FACTION_EMPIRE) { n->shirt = CR_CL_RED; n->pants = CR_CL_DARK; n->hair = CR_HAIR_K; }
  if (faction == FACTION_CLOUD) { n->shirt = CR_CL_WHITE; n->pants = CR_CL_STEEL; }
  if (faction == FACTION_SKAINET) { n->shirt = CR_CL_DARK; n->pants = CR_CL_DARK; n->hair = CR_HAIR_K; }
  if (faction == FACTION_ACIDGREEN) { n->shirt = CR_CL_GREEN; n->pants = CR_CL_DARK; }
  n->hp = n->hp_max = faction ? 2 : 0;
  n->fire = (uint8_t)on_range(&g->rng, 40, 120);
  n->flash = 0;
  n->ally = 0;
  n->dir = 0;
}

/* Every expo ends with a boss fight: the CEOs of one or more rival
   companies walk the hall. One CEO for the first five expos, two up to
   Vienna, three after, and all four at the Hamburg list. */
static uint8_t ceo_mask(uint8_t city) {
  uint8_t n = (uint8_t)(city >= 12 ? 4 : 1u + city / 5u), m = 0, k;
  for (k = 0; k < n; ++k) m |= (uint8_t)(1u << (1u + (city + k) % 4u));
  return m;
}
/* agents: the Empire from the start, the others join one expo at a time */
static int faction_active(uint8_t city, uint8_t faction) {
  static const uint8_t from[FACTION_COUNT] = {0, 0, 1, 2, 3};
  return city >= from[faction] || (ceo_mask(city) >> faction & 1u);
}
static int max_gen_city(uint8_t city) { return city >= 12 ? 3 : city / 3; }

void game_start_city(Game *g, uint8_t city) {
  uint8_t i;
  g->s.city = city;
  world_build(&g->world, city, g->s.seed + city * 101u);
  market_init(g);
  g->px = (29 * 16 + 16) * FIX;
  g->py = (37 * 16 + 12) * FIX;
  g->pdir = 1;
  g->cam_x = 29 * 16 + 16 - SCR_W / 2;
  g->cam_y = MAP_H * 16 - SCR_H;
  g->clock_ms = 0;
  g->day_ms = DAY_GAME_MS;
  g->coffee = 0;
  g->offer_booth = 0xFF;
  g->offer_timer = 6000;
  g->shield_cd = 0; g->shield_t = 0; g->stun = 0;
  g->boon_know = g->boon_insp = g->boon_str = 0;
  {
    /* one hidden retro machine per hall: the first not yet found; the
       PRG32 pad waits in Hamburg */
    uint8_t r, t;
    g->retro_id = 0xFF;
    g->retro_t = 0;
    if (city == CITY_COUNT - 1) { if (!(g->s.retro >> (RETRO_COUNT - 1) & 1u)) g->retro_id = RETRO_COUNT - 1; }
    else for (r = 0; r < RETRO_COUNT - 1; ++r) if (!(g->s.retro >> r & 1u)) { g->retro_id = r; break; }
    for (t = 0; t < 80 && g->retro_id != 0xFF; ++t) {
      int cx = (int)on_range(&g->rng, 2, MAP_W - 3), cy = (int)on_range(&g->rng, 3, 29);
      uint8_t b = g->world.base[cy][cx];
      if (world_solid(&g->world, cx * 16 + 8, cy * 16 + 8) || b == TL_AISLE) continue;
      g->retro_x = (uint8_t)cx; g->retro_y = (uint8_t)cy;
      break;
    }
  }
  on_memset(g->shot, 0, sizeof(g->shot));
  g->fire_cd = 0;
  g->boss_bar = 0xFF;
  g->ceo_total = g->ceo_left = 0;
  {
    /* CEOs first, standing at their booths, then agents, then visitors */
    uint8_t f, k = 0, per = (uint8_t)(1u + city / 5u), m = ceo_mask(city);
    for (f = 1; f < FACTION_COUNT; ++f) {
      Npc *n = &g->npc[k];
      const Booth *b = &g->world.booth[g->world.evil[f]];
      if (!(m >> f & 1u)) continue;
      spawn_npc(g, n, f);
      n->boss = 1;
      n->she = on_boss_she[f];
      n->hp = n->hp_max = (uint8_t)(city >= 12 ? 16 : 6 + city);
      n->hair = f == FACTION_CLOUD ? CR_HAIR_Y : f == FACTION_SKAINET ? CR_HAIR_K : CR_HAIR_G;
      n->tx = (int16_t)(b->x + 2); n->ty = (int16_t)(b->y + 4);
      n->x = (n->tx * 16 + 8) * FIX; n->y = (n->ty * 16 + 12) * FIX;
      n->fire = 60;
      k++;
    }
    g->ceo_total = g->ceo_left = k;
    for (f = 1; f < FACTION_COUNT; ++f) {
      uint8_t j;
      if (!faction_active(city, f)) continue;
      for (j = 0; j < per && k < NPC_MAX; ++j, ++k) spawn_npc(g, &g->npc[k], f);
    }
    g->nnpc = (uint8_t)(k + 6u + (city > 4 ? 4 : city));
    if (g->nnpc > NPC_MAX) g->nnpc = NPC_MAX;
    for (i = k; i < g->nnpc; ++i) {
      Npc *n = &g->npc[i];
      uint8_t acad = (uint8_t)(city >= 12 ? 4u : 1u + city / 4u), spies = (uint8_t)(city < 2 ? 1u : city < 6 ? 2u : 3u);
      spawn_npc(g, n, FACTION_NONE);
      if (i >= k + acad && i < k + acad + spies) {
        /* spies: a swallow, a raven and a spy agent in a trench coat */
        static const uint8_t kind[3] = {SPY_SWALLOW, SPY_RAVEN, SPY_AGENT};
        n->spy = kind[(i - k - acad + city) % 3u];
        if (n->spy == SPY_SWALLOW) {        /* she-spy in an evening dress */
          n->she = 1; n->shirt = n->pants = CR_CL_MAGENTA;
          n->hair = (uint8_t)(on_range(&g->rng, 0, 1) ? CR_HAIR_Y : CR_HAIR_K);
        } else if (n->spy == SPY_RAVEN) {   /* he-spy in a dinner jacket */
          n->she = 0; n->shirt = n->pants = CR_CL_DARK;
          n->hair = (uint8_t)(on_range(&g->rng, 0, 1) ? CR_HAIR_B : CR_HAIR_K);
        } else { n->shirt = CR_CL_KHAKI; n->pants = CR_CL_DARK; n->hair = CR_HAIR_K; }
        n->hp = SPY_PLAYER;
        n->fire = (uint8_t)on_range(&g->rng, 150, 255);   /* a while before the first hunt */
      } else if (i < k + acad) {
        /* academics: professors in purple gowns, researchers in lab coats */
        n->ally = (uint8_t)(1u + (i & 1u));
        n->shirt = n->ally == 1 ? CR_CL_PURPLE : CR_CL_WHITE;
        n->pants = n->ally == 1 ? CR_CL_PURPLE : CR_CL_JEANS;
        if (n->ally == 1) n->hair = CR_HAIR_G;
        n->fire = (uint8_t)on_range(&g->rng, 0, 60);
      }
    }
  }
  g->ev_dirty = 1;
  game_eval(g);
  set_mode(g, MODE_INTRO);
  g->music = MUS_EXPO;
}

uint32_t game_score(const Game *g) {
  uint32_t sc = 0;
  if (g->s.best_top) sc += (501u - g->s.best_top) * 1000u;
  if (g->s.best_green) sc += (501u - g->s.best_green) * 200u;
  if (g->s.money > 0) sc += (uint32_t)g->s.money / 10000u;
  return sc;
}

void game_travel_apply(Game *g) {
  uint8_t c = g->s.city;
  int32_t net;
  game_eval(g);
  g->s.last_top = g->ev.top_rank;
  g->s.last_green = g->ev.green_rank;
  g->s.hist_top[c] = g->ev.top_rank;
  g->s.hist_green[c] = g->ev.green_rank;
  g->s.hist_rmax[c] = g->ev.can_submit ? g->ev.rmax_ctf : 0;
  if (g->ev.top_rank && (!g->s.best_top || g->ev.top_rank < g->s.best_top)) g->s.best_top = g->ev.top_rank;
  if (g->ev.green_rank && (!g->s.best_green || g->ev.green_rank < g->s.best_green)) g->s.best_green = g->ev.green_rank;
  if (c + 1u < CITY_COUNT) {
    g->travel_income = on_muldiv(g->ev.income_h, HALF_YEAR_H, 100u);
    g->travel_cost = on_muldiv(g->ev.cost_h, HALF_YEAR_H, 100u);
  } else {
    g->travel_income = g->travel_cost = 0;
  }
  net = (int32_t)g->travel_income - (int32_t)g->travel_cost;
  if (net > 0 && g->s.money > 0x7FFFFFFF - net) g->s.money = 0x7FFFFFFF;
  else g->s.money += net;
  g->s.total_income += g->travel_income;
}

/* ---- input ----------------------------------------------------------------- */
static void read_input(Game *g, uint32_t in) {
  uint32_t dirs = IN_UP | IN_DOWN | IN_LEFT | IN_RIGHT;
  g->in_prev = g->in;
  g->in = in;
  g->in_press = in & ~g->in_prev;
  g->in_rep = g->in_press;
  if (in & dirs) {
    if (g->in_press & dirs) g->rep_timer = 0;
    else if (++g->rep_timer > 14 && (g->rep_timer & 3) == 0) g->in_rep |= in & dirs;
  }
}
#define PRESS(b) (g->in_press & (b))
#define REP(b) (g->in_rep & (b))

/* ---- exhibition ----------------------------------------------------------- */
static int box_free(const Game *g, int32_t x, int32_t y) {
  int px = x / FIX, py = y / FIX;
  return !world_solid(&g->world, px - 5, py - 5) && !world_solid(&g->world, px + 5, py - 5) &&
         !world_solid(&g->world, px - 5, py) && !world_solid(&g->world, px + 5, py);
}

/* What a rival does to the player when an agent catches them or a money
   temptation hits: each company pursues its own business model. */
static void rival_effect(Game *g, uint8_t faction, uint8_t boss) {
  char m[48];
  int i, hits = boss ? 2 : 1;
  game_sfx(g, SFX_HIT);
  if (faction == FACTION_EMPIRE) {
    /* lock-in: an installed open-source package is closed */
    int closed = 0;
    for (i = 0; i < LY_COUNT && closed < hits; ++i) {
      uint8_t l = (uint8_t)((g->frame + (uint32_t)i * 7u) % LY_COUNT), it = g->s.design.sw[l];
      if (it == NOITEM) continue;
      g->s.design.sw[l] = NOITEM;
      g->s.inv[it] = 0;
      hpc_fix_design(&g->s.design);
      on_strcpy(m, "Lock-in! They closed your ", 48);
      on_strcat(m, on_items[it].name, 48);
      closed++;
    }
    if (!closed) on_strcpy(m, "EMPIRE: \"Our stack is closed. Buy it!\"", 48);
    g->ev_dirty = 1;
    game_message(g, m, K_RED4);
  } else if (faction == FACTION_CLOUD) {
    g->clock_ms += boss ? 3600000u : 1800000u;   /* a long sales pitch */
    game_message(g, boss ? "BARONESS: \"Why own? Rent!\" -1h" : "CLOUD: \"Just rent from us!\" -30min", K_CYAN4);
  } else if (faction == FACTION_SKAINET) {
    for (i = 0; i < on_item_count; ++i) {
      uint8_t c = on_items[i].cat;
      if (c == CAT_GPU || c == CAT_NPU || c == CAT_FPGA)
        g->price_idx[i] = (uint16_t)(g->price_idx[i] + (boss ? 300u : 150u));
    }
    game_message(g, "skAInet: \"AI chips must be costly!\"", K_MAGENTA4);
  } else {
    /* the monopolist marks up every newest-generation part */
    int mg = max_gen_city(g->s.city);
    for (i = 0; i < on_item_count; ++i)
      if (on_items[i].cat != CAT_SW && on_items[i].gen == mg)
        g->price_idx[i] = (uint16_t)(g->price_idx[i] + (boss ? 240u : 120u));
    game_message(g, "ACIDGREEN: \"Newest parts? Pay our price!\"", K_GREEN4);
  }
}

/* An agent reached the player. */
static void agent_contact(Game *g, Npc *n) {
  g->stun = (uint8_t)(n->boss ? 50 : 30);
  n->wait = 150;            /* satisfied for a while */
  n->bubble = 60;
  rival_effect(g, n->rival, n->boss);
}

/* A rival throws a money temptation at the player. */
static void fire_temptation(Game *g, Npc *n, int spread) {
  int k, d;
  int32_t dx = g->px - n->x, dy = (g->py - 8 * FIX) - (n->y - 12 * FIX);
  int32_t ad = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
  if (ad < FIX) return;
  for (d = -spread; d <= spread; ++d) {
    Shot *s = 0;
    int32_t sp = n->boss ? 52 : 40;  /* 1/16 px per frame */
    for (k = 0; k < SHOT_MAX; ++k) if (!g->shot[k].life) { s = &g->shot[k]; break; }
    if (!s) return;
    s->x = n->x; s->y = n->y - 12 * FIX;
    s->vx = (int16_t)(dx * sp / ad - dy * sp * d / ad / 4);
    s->vy = (int16_t)(dy * sp / ad + dx * sp * d / ad / 4);
    s->kind = (uint8_t)(n->boss ? SHOT_BILL : SHOT_COIN);
    s->faction = n->rival;
    s->boss = n->boss;
    s->life = 70;
  }
  n->bubble = 0;
  game_sfx(g, SFX_TEMPT);
}

/* A CEO has been taught enough: the company opens up, its agents go home. */
static void ceo_defeated(Game *g, Npc *n) {
  char m[48];
  uint8_t f = n->rival, k;
  int i;
  int32_t grant = 10000 + (int32_t)g->s.city * 6000;
  for (k = 0; k < g->nnpc; ++k)
    if (g->npc[k].rival == f) {
      g->npc[k].rival = FACTION_NONE;  /* converted: visitors now */
      g->npc[k].boss = 0;
      g->npc[k].stun = 40;
      g->npc[k].shirt = CR_CL_GREEN;
    }
  if (f == FACTION_EMPIRE) {
    /* the Empire reopens the community booths */
    for (k = 0; k < g->world.nbooth; ++k) {
      Booth *b = &g->world.booth[k];
      if (b->brand < BRAND_COUNT && on_brands[b->brand].kind == BRAND_SW)
        for (i = 0; i < b->nitems; ++i) b->stock[i] = 999;
    }
  }
  for (i = 0; i < on_item_count; ++i) {
    uint8_t c = on_items[i].cat;
    int hit = (f == FACTION_SKAINET && (c == CAT_GPU || c == CAT_NPU || c == CAT_FPGA)) ||
              (f == FACTION_ACIDGREEN && c != CAT_SW && on_items[i].gen == max_gen_city(g->s.city)) ||
              (f == FACTION_CLOUD && c != CAT_SW);
    if (hit && g->price_idx[i] > 900u) g->price_idx[i] = (uint16_t)(900u + (g->price_idx[i] - 900u) / 3u);
  }
  if (f == FACTION_CLOUD)  /* the Cloud releases its hoard */
    for (k = 0; k < g->world.nbooth; ++k) {
      Booth *b = &g->world.booth[k];
      if (b->brand < BRAND_COUNT && on_brands[b->brand].kind == BRAND_HW)
        for (i = 0; i < b->nitems; ++i) b->stock[i] = (uint16_t)(b->stock[i] + 4u + b->stock[i] / 2u);
    }
  g->s.money += grant;
  if (g->ceo_left) g->ceo_left--;
  if (g->s.ceos < 255) g->s.ceos++;
  on_strcpy(m, on_boss_name[f], 48);
  on_strcat(m, g->ceo_left ? " goes open! Grant +" : " goes open! HALL FREE +", 48);
  { char v[16]; on_fmt_money(v, grant); on_strcat(m, v, 48); }
  game_message(g, m, K_GOLD4);
  game_sfx(g, g->ceo_left ? SFX_BOSSDOWN : SFX_RANK);
  g->boss_bar = 0xFF;
}

/* Knowledge and culture hit a rival. */
static void knowledge_hit(Game *g, Npc *n, uint8_t power) {
  n->flash = 6;
  if (n->boss) {
    n->hp = (uint8_t)(n->hp > power ? n->hp - power : 0);
    n->stun = 8;
    g->boss_bar = (uint8_t)(n - g->npc);
    if (!n->hp) ceo_defeated(g, n);
    else game_sfx(g, SFX_BOSSHIT);
    return;
  }
  n->hp = (uint8_t)(n->hp > 1 ? n->hp - 1 : 0);
  n->stun = 60;
  n->wait = 0;
  if (!n->hp) {
    /* convinced: the agent joins the open-source community */
    n->rival = FACTION_NONE;
    n->shirt = CR_CL_GREEN;
    n->bubble = 0;
    game_message(g, "An agent read the docs and went open!", K_GREEN4);
    game_sfx(g, SFX_OK);
  } else game_sfx(g, SFX_PICK);
}

static uint8_t owned_sw(const Game *g) {
  uint8_t owned = 0, k;
  for (k = 0; k < on_item_count; ++k) if (on_items[k].cat == CAT_SW && g->s.inv[k]) owned++;
  return owned;
}
static int32_t field_radius(const Game *g) {
  uint8_t o = owned_sw(g);
  return (int32_t)(28 + 3 * (o > 12 ? 12 : o) + 2 * g->s.xp) * FIX;
}

/* Academics: professors and researchers who meet the player share
   knowledge, experience, inspiration or strength. */
static const char ally_pool[] =
  "KNOWLEDGE! Prof: \"Profile first, then tune.\"" "\0"
  "KNOWLEDGE! Dr: \"Read the MPI standard!\"" "\0"
  "EXPERIENCE! Prof: \"Weak scaling is honest.\"" "\0"
  "EXPERIENCE! Dr: \"Bandwidth beats FLOPS.\"" "\0"
  "INSPIRATION! Prof: \"Publish code and data.\"" "\0"
  "INSPIRATION! Dr: \"Share your Slurm scripts!\"" "\0"
  "STRENGTH! Prof: \"Science is not for sale.\"" "\0"
  "STRENGTH! Dr: \"Open source is our shield.\"";
static void ally_meet(Game *g, Npc *n) {
  uint8_t boon = (uint8_t)on_range(&g->rng, 0, 3);
  if (boon == 1 && g->s.xp >= 9) boon = 0;
  if (boon == 0) g->boon_know = 600;
  else if (boon == 1) g->s.xp++;
  else if (boon == 2) { g->boon_insp = 600; g->shield_cd = 0; }
  else { g->boon_str = 450; g->stun = 0; }
  game_message(g, on_str(ally_pool, boon * 2u + (n->ally == 2)), boon == 0 ? K_CYAN4 : boon == 1 ? K_GOLD4 : boon == 2 ? K_MAGENTA4 : K_ORANGE4);
  game_sfx(g, SFX_RANK);
  n->fire = 255;          /* ready again later */
  n->wait = 60;
  n->bubble = 60;
  n->dir = 0;
}

static void spy_shoo(Game *g, Npc *n);

/* Projectiles: knowledge from the player, money from the rivals. */
static void shots_step(Game *g, uint32_t dt) {
  int k, j;
  int32_t r = field_radius(g);
  uint8_t power = (uint8_t)(1u + owned_sw(g) / 6u + g->s.xp / 3u + (g->boon_know ? 2u : 0u));
  for (k = 0; k < SHOT_MAX; ++k) {
    Shot *s = &g->shot[k];
    int32_t ddx, ddy;
    if (!s->life) continue;
    s->life--;
    s->x += s->vx * (int32_t)dt / 33;
    s->y += s->vy * (int32_t)dt / 33;
    if (world_solid(&g->world, s->x / FIX, s->y / FIX + 6) && s->kind >= SHOT_COIN) { s->life = 0; continue; }
    if (s->kind < SHOT_COIN) {
      if (world_solid(&g->world, s->x / FIX, s->y / FIX + 6)) { s->life = 0; continue; }
      if (g->mp_mode && mp_hit(g, s->x / FIX, s->y / FIX)) { s->life = 0; continue; }
      for (j = 0; j < g->nnpc; ++j) {
        Npc *n = &g->npc[j];
        ddx = s->x - n->x; ddy = s->y - (n->y - 10 * FIX);
        if (n->spy && !n->stun && ddx < 9 * FIX && ddx > -9 * FIX && ddy < 14 * FIX && ddy > -14 * FIX) {
          spy_shoo(g, n);
          s->life = 0;
          break;
        }
        if (!n->rival || ddx > 8 * FIX || ddx < -8 * FIX || ddy > 12 * FIX || ddy < -12 * FIX) continue;
        knowledge_hit(g, n, power);
        s->life = 0;
        break;
      }
      continue;
    }
    /* temptation: the AT-Field stops it, else it hits */
    ddx = s->x - g->px; ddy = s->y - (g->py - 8 * FIX);
    if (g->shield_t && ddx < r && ddx > -r && ddy < r && ddy > -r &&
        (ddx < 0 ? -ddx : ddx) + (ddy < 0 ? -ddy : ddy) < r + r / 3) {
      s->life = 0;
      continue;
    }
    if (ddx < 6 * FIX && ddx > -6 * FIX && ddy < 10 * FIX && ddy > -10 * FIX) {
      s->life = 0;
      if (g->boon_str) game_sfx(g, SFX_BLIP);   /* strength: it bounces off */
      else if (!g->stun) {
        g->stun = 20;
        rival_effect(g, s->faction, s->boss);
      }
    }
  }
}

static void throw_knowledge(Game *g) {
  int k;
  Shot *s = 0;
  static const int8_t vx[4] = {0, 0, -1, 1}, vy[4] = {1, -1, 0, 0};
  if (g->fire_cd) return;
  for (k = 0; k < SHOT_MAX; ++k) if (!g->shot[k].life) { s = &g->shot[k]; break; }
  if (!s) return;
  s->x = g->px + vx[g->pdir] * 6 * FIX;
  s->y = g->py - 10 * FIX + vy[g->pdir] * 6 * FIX;
  s->vx = (int16_t)(vx[g->pdir] * 72);
  s->vy = (int16_t)(vy[g->pdir] * 72);
  s->kind = (uint8_t)(g->frame % 3u);   /* a book, a scroll, a disk of code */
  s->faction = 0;
  s->boss = 0;
  s->life = 40;
  g->fire_cd = 9;
  game_sfx(g, SFX_FIRE);
}


/* ---- spies --------------------------------------------------------------- */
/* What a spy gets: from the player the tuning notes (experience) or the
   blueprints (money); from a CEO a secret leaked to the press, which
   weakens them but never defeats them. */
static const char spy_name[4][8] = {"", "A SPY", "SWALLOW", "RAVEN"};
static void spy_steal(Game *g, Npc *n) {
  char m[48];
  if (n->hp != SPY_PLAYER && n->hp < g->nnpc) {
    Npc *c = &g->npc[n->hp];
    if (c->hp > 1) c->hp = (uint8_t)(c->hp - 1u - (c->hp > 4 && g->s.city >= 6));
    c->flash = 6;
    c->stun = 40;
    on_strcpy(m, spy_name[n->spy], 48);
    on_strcat(m, n->spy == SPY_AGENT ? " cracked " : " charmed ", 48);
    on_strcat(m, on_boss_name[c->rival], 48);
    on_strcat(m, "!", 48);
    game_message(g, m, K_MAGENTA4);
    game_sfx(g, SFX_BOSSHIT);
  } else {
    g->stun = 25;
    on_strcpy(m, n->spy == SPY_SWALLOW ? "Honey trap! A swallow got your " : n->spy == SPY_RAVEN ? "Honey trap! A raven got your " : "A spy copied your ", 48);
    if (g->s.xp) {
      g->s.xp--;
      on_strcat(m, n->spy == SPY_AGENT ? "notes! XP-1" : "notes!", 48);
    } else {
      int32_t loss = 1500 + (int32_t)g->s.city * 1500;
      if (loss > g->s.money / 20) loss = g->s.money > 0 ? g->s.money / 20 : 0;
      g->s.money -= loss;
      on_strcat(m, "blueprints!", 48);
    }
    game_message(g, m, K_MAGENTA4);
    game_sfx(g, SFX_TEMPT);
  }
  n->bubble = 60;
  n->wait = 30;
  n->fire = (uint8_t)on_range(&g->rng, 180, 255);   /* lie low for a while */
  n->hp = SPY_PLAYER;
}

/* Knowledge shows a spy that the secrets are published anyway. */
static void spy_shoo(Game *g, Npc *n) {
  n->stun = 50;
  n->flash = 6;
  n->fire = 255;
  n->hp = SPY_PLAYER;
  game_message(g, n->spy == SPY_AGENT ? "Spy: \"It's all on GitHub already?\"" : "Open science: no secrets to steal!", K_GREEN4);
  game_sfx(g, SFX_OK);
}

/* One chase step towards (tx, ty) in 1/16 px; 1 when there. */
static int chase(Game *g, Npc *n, int32_t tx, int32_t ty, int32_t sp, uint32_t dt) {
  int32_t dx = tx - n->x, dy = ty - n->y, nx = n->x, ny = n->y;
  int32_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
  if (adx < 9 * FIX && ady < 7 * FIX) return 1;
  if (adx > ady) { nx += dx > 0 ? sp : -sp; n->dir = dx > 0 ? 3 : 2; }
  else { ny += dy > 0 ? sp : -sp; n->dir = dy > 0 ? 0 : 1; }
  if (box_free(g, nx, ny)) { n->x = nx; n->y = ny; }
  else if (adx > ady && box_free(g, n->x, n->y + (dy > 0 ? sp : -sp))) n->y += dy > 0 ? sp : -sp;
  else if (box_free(g, n->x + (dx > 0 ? sp : -sp), n->y)) n->x += dx > 0 ? sp : -sp;
  n->anim = (uint16_t)(n->anim + dt);
  n->tx = (int16_t)(n->x / FIX / 16); n->ty = (int16_t)(n->y / FIX / 16);
  return 0;
}

/* 1 when the spy hunted this frame; 0 to stroll like a visitor */
static int spy_step(Game *g, Npc *n, uint32_t dt) {
  int32_t sp = (int32_t)((n->spy == SPY_AGENT ? 46 : 52) * FIX * (int32_t)dt / 1000);
  int32_t dx = g->px - n->x, dy = g->py - n->y;
  int32_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
  if (g->mode != MODE_EXPO) return 0;
  if (n->fire) { if (g->frame & 1) n->fire--; return 0; }
  if (n->hp == SPY_PLAYER) {
    /* pick a mark: the player when near, else a CEO still in business */
    if (adx > 150 * FIX || ady > 110 * FIX || on_range(&g->rng, 0, 3) == 0) {
      uint8_t k;
      for (k = 0; k < g->nnpc; ++k)
        if (g->npc[k].boss && g->npc[k].rival && g->npc[k].hp > 1) { n->hp = k; break; }
      if (n->hp == SPY_PLAYER && (adx > 150 * FIX || ady > 110 * FIX)) { n->fire = 60; return 0; }
    }
  }
  if (n->hp != SPY_PLAYER) {
    Npc *c = n->hp < g->nnpc ? &g->npc[n->hp] : 0;
    if (!c || !c->boss || !c->rival || c->hp <= 1) { n->hp = SPY_PLAYER; n->fire = 40; return 0; }
    if (chase(g, n, c->x, c->y, sp, dt)) spy_steal(g, n);
    return 1;
  }
  if (g->shield_t) {   /* the AT-Field keeps spies out too */
    int32_t r = field_radius(g);
    if (adx < r && ady < r) { n->fire = 90; n->wait = 20; n->bubble = 0; return 0; }
  }
  if (chase(g, n, g->px, g->py, sp, dt)) {
    if (g->boon_str || g->stun) { n->fire = 90; n->wait = 30; game_sfx(g, SFX_BLIP); }
    else spy_steal(g, n);
  }
  return 1;
}

static void npc_step(Game *g, Npc *n, uint32_t dt) {
  int cx = n->x / FIX / 16, cy = n->y / FIX / 16;
  int32_t sp = (int32_t)((n->rival ? (n->boss ? 62 : 48) : 40) * FIX * (int32_t)dt / 1000);
  int32_t tx = (n->tx * 16 + 8) * FIX, ty = (n->ty * 16 + 12) * FIX, nx = n->x, ny = n->y;
  if (n->flash) n->flash--;
  if (n->stun) { n->stun--; n->anim = 0; return; }
  if ((n->rival || n->spy) && g->shield_t) {
    /* the AT-Field pushes rivals and spies out */
    int32_t dx = n->x - g->px, dy = n->y - g->py, r = field_radius(g);
    if (dx < r && dx > -r && dy < r && dy > -r) {
      int32_t nx2 = n->x + (dx > 0 ? 3 : -3) * FIX, ny2 = n->y + (dy > 0 ? 3 : -3) * FIX;
      if (box_free(g, nx2, n->y)) n->x = nx2;
      if (box_free(g, n->x, ny2)) n->y = ny2;
      n->wait = 0;
      n->anim = 0;
      n->tx = (int16_t)(n->x / FIX / 16); n->ty = (int16_t)(n->y / FIX / 16);
      return;
    }
  }
  if (n->wait) { n->wait--; n->anim = 0; if (n->bubble) n->bubble--; return; }
  if (n->spy && spy_step(g, n, dt)) return;
  if (n->ally && g->mode == MODE_EXPO) {
    /* a ready academic walks up to the player to help */
    int32_t dx = g->px - n->x, dy = g->py - n->y;
    int32_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if ((g->frame & 1) && n->fire) n->fire--;
    if (!n->fire && adx < 100 * FIX && ady < 80 * FIX) {
      if (adx < 10 * FIX && ady < 8 * FIX) { ally_meet(g, n); return; }
      chase(g, n, g->px, g->py, sp, dt);
      return;
    }
  }
  /* agents and CEOs chase a player who comes near, and throw money */
  if (n->rival && g->mode == MODE_EXPO) {
    int32_t dx = g->px - n->x, dy = g->py - n->y;
    int32_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int32_t range = (n->boss ? 130 : 80) * FIX;
    if (adx < (range + 40 * FIX) && ady < range) {
      if (n->fire) n->fire--;
      else {
        fire_temptation(g, n, n->boss && g->s.city >= 6 ? 1 : 0);
        n->fire = (uint8_t)(n->boss ? on_range(&g->rng, 34, 56) : on_range(&g->rng, 80, 140));
      }
    }
    if (n->boss) {
      /* a CEO keeps to its booth's front unless the player is close */
      const Booth *b = &g->world.booth[g->world.evil[n->rival]];
      int32_t hx = (b->x * 16 + 40) * FIX, hy = (b->y * 16 + 76) * FIX;
      int32_t hdx = g->px - hx, hdy = g->py - hy;
      if (hdx < 0) hdx = -hdx;
      if (hdy < 0) hdy = -hdy;
      if (hdx > 170 * FIX || hdy > 130 * FIX) range = 0;
    }
    if (adx < range && ady < range) {
      if (adx < 9 * FIX && ady < 7 * FIX && !g->stun && !g->boon_str) { agent_contact(g, n); return; }
      chase(g, n, g->px, g->py, sp, dt);
      return;
    }
  }
  if (cx == n->tx && cy == n->ty && (n->x - tx) / FIX == 0 && (n->y - ty) / FIX == 0) {
    /* arrived: rivals buy at the counter above, visitors pick a new target */
    if (n->rival) {
      int bi = world_booth_at_counter(&g->world, cx, cy - 1);
      if (bi >= 0) {
        Booth *b = &g->world.booth[bi];
        uint8_t sl = b->offer_left && b->offer_slot != 0xFF ? b->offer_slot : (uint8_t)on_range(&g->rng, 0, b->nitems ? b->nitems - 1u : 0u);
        uint8_t cat = b->nitems ? on_items[b->item[sl]].cat : 0;
        int ai = cat == CAT_GPU || cat == CAT_NPU || cat == CAT_FPGA;
        int newest = b->nitems && on_items[b->item[sl]].gen == max_gen_city(g->s.city);
        if (b->nitems && on_brands[b->brand].kind == BRAND_SW && n->rival == FACTION_EMPIRE && b->stock[sl]) {
          b->stock[sl] = 0;    /* the Empire closes an open-source package */
          n->bubble = 40;
        } else if (b->nitems && on_brands[b->brand].kind == BRAND_HW && b->stock[sl] > ON_RESERVE &&
                   (n->rival != FACTION_SKAINET || ai) && (n->rival != FACTION_ACIDGREEN || newest)) {
          /* the Cloud buys in bulk; skAInet hoards accelerators and inflates them */
          uint16_t div = n->rival == FACTION_CLOUD ? 2u : 3u;
          uint16_t take = (uint16_t)on_range(&g->rng, 1, 1u + b->stock[sl] / div);
          if (n->boss) take = (uint16_t)(take * 2u);
          /* vendors keep a reserve for walk-in customers: rivals can make parts
             scarce and dear, never impossible to buy (no softlock without a rack) */
          if (b->stock[sl] > ON_RESERVE)
            b->stock[sl] = (uint16_t)(b->stock[sl] - take > ON_RESERVE && take < b->stock[sl] ? b->stock[sl] - take : ON_RESERVE);
          g->price_idx[b->item[sl]] = (uint16_t)(g->price_idx[b->item[sl]] + (n->rival == FACTION_SKAINET || n->rival == FACTION_ACIDGREEN ? 40u : 6u));
          n->bubble = 40;
        }
      }
      n->dir = 1; /* face up at the counter */
    }
    n->wait = (uint8_t)on_range(&g->rng, 20, 90);
    if (n->boss) {
      const Booth *b = &g->world.booth[g->world.evil[n->rival]];
      n->tx = (int16_t)(b->x + on_range(&g->rng, 0, 5)); n->ty = (int16_t)(b->y + 4 + on_range(&g->rng, 0, 1));
      return;
    }
    if (n->rival) {
      /* next: the booth on sale, else a random booth */
      int bi = g->offer_booth != 0xFF && on_range(&g->rng, 0, 1) ? g->offer_booth
                                                               : (int)on_range(&g->rng, 0, g->world.nbooth - 1u);
      const Booth *b = &g->world.booth[bi];
      if (b->brand != 0xFF && on_brands[b->brand].kind != BRAND_EVIL) { n->tx = (int16_t)(b->x + 1 + on_range(&g->rng, 0, 3)); n->ty = (int16_t)(b->y + 4); return; }
    }
    {
      int k;
      for (k = 0; k < 20; ++k) {
        int ttx = (int)on_range(&g->rng, 2, MAP_W - 3), tty = (int)on_range(&g->rng, 3, MAP_H - 3);
        if (!world_solid(&g->world, ttx * 16 + 8, tty * 16 + 12)) { n->tx = (int16_t)ttx; n->ty = (int16_t)tty; break; }
      }
    }
    return;
  }
  /* walk: horizontal first along the aisle, then vertical */
  if (n->x / FIX != tx / FIX) {
    nx += n->x < tx ? sp : -sp;
    if ((n->x < tx && nx > tx) || (n->x > tx && nx < tx)) nx = tx;
    n->dir = n->x < tx ? 3 : 2;
  } else {
    ny += n->y < ty ? sp : -sp;
    if ((n->y < ty && ny > ty) || (n->y > ty && ny < ty)) ny = ty;
    n->dir = n->y < ty ? 0 : 1;
  }
  if (box_free(g, nx, ny)) { n->x = nx; n->y = ny; n->anim = (uint16_t)(n->anim + dt); }
  else {
    /* blocked: step around vertically / horizontally, else re-target */
    int32_t ax = n->x, ay = n->y + ((n->y / FIX / 16) & 1 ? sp : -sp);
    if (n->dir >= 2 && box_free(g, ax, ay)) n->y = ay;
    else n->tx = (int16_t)cx, n->ty = (int16_t)cy, n->x = (cx * 16 + 8) * FIX, n->y = (cy * 16 + 12) * FIX;
    if (!box_free(g, n->x, n->y)) {
      Npc keep = *n;
      spawn_npc(g, n, n->rival);
      n->boss = keep.boss; n->hair = keep.hair; n->hp = keep.hp; n->hp_max = keep.hp_max; n->shirt = keep.shirt;
      n->ally = keep.ally; n->pants = keep.pants; n->fire = keep.fire; n->she = keep.she; n->spy = keep.spy;
    }
  }
}

static void open_shop(Game *g, int bi) {
  const Booth *b = &g->world.booth[bi];
  uint8_t kind = on_brands[b->brand].kind;
  if (kind == BRAND_COFFEE) {
    if (g->s.money < 4) { game_message(g, "No money even for coffee...", K_RED3); return; }
    g->s.money -= 4;
    g->coffee = 900;
    game_sfx(g, SFX_COFFEE);
    game_message(g, "Espresso! Caffeine overclock: speed up.", K_GOLD4);
    return;
  }
  if (kind == BRAND_EVIL) {
    g->evil_f = (uint8_t)(b->brand - BRAND_EVIL0 + 1u);
    set_mode(g, MODE_TIP);
    game_sfx(g, SFX_TEMPT);
    return;
  }
  if (kind == BRAND_INFO) {
    g->tip = (uint8_t)((g->tip + 1u) % on_tip_count);
    set_mode(g, MODE_TIP);
    game_sfx(g, SFX_OK);
    return;
  }
  g->shop_booth = (uint8_t)bi;
  g->cur = 0;
  g->qty_step = 0;
  if (b->offer_left && b->offer_slot != 0xFF) g->cur = b->offer_slot;
  set_mode(g, MODE_SHOP);
  game_sfx(g, SFX_OK);
}

static void leave_expo(Game *g) {
  game_travel_apply(g);
  set_mode(g, MODE_TRAVEL);
  g->music = MUS_TITLE;
  game_sfx(g, SFX_TRAVEL);
}

static void update_expo(Game *g, uint32_t dt) {
  int dx = 0, dy = 0;
  int32_t sp, nx, ny;
  int px, py, i;
  if (PRESS(IN_START)) { set_mode(g, MODE_PAUSE); g->cur = 0; game_sfx(g, SFX_OK); return; }
  if (PRESS(IN_C)) { set_mode(g, MODE_INVENTORY); g->cur = 0; g->scroll = 0; g->qty_step = 0; return; }
  if (PRESS(IN_D)) { set_mode(g, MODE_BUILD); g->tab = 0; g->cur = 0; g->panel = 0; g->carry = NOITEM; return; }
  if (g->shield_cd) g->shield_cd--;
  if (g->shield_t) g->shield_t--;
  if (g->fire_cd) g->fire_cd--;
  if (g->boon_know) g->boon_know--;
  if (g->boon_insp) g->boon_insp--;
  if (g->boon_str) g->boon_str--;
  if (g->boon_insp && g->shield_cd > 2) g->shield_cd = (uint16_t)(g->shield_cd - 2);  /* inspiration: fast recharge */
  if (PRESS(IN_B)) {
    /* AT-Field: an absolute barrier against temptation; open-source
       packages you own widen it */
    if (g->shield_cd) game_message(g, "AT-Field recharging...", K_STEEL6);
    else {
      g->shield_cd = 240;
      g->shield_t = 45;
      game_sfx(g, SFX_SHIELD);
    }
  }
  if (g->stun) { g->stun--; g->moving = 0; g->panim = 0; goto camera; }
  if (g->in & IN_LEFT) dx = -1;
  if (g->in & IN_RIGHT) dx = 1;
  if (g->in & IN_UP) dy = -1;
  if (g->in & IN_DOWN) dy = 1;
  sp = (int32_t)((g->coffee ? 130 : 84) * FIX * (int32_t)dt / 1000);
  if (dx && dy) sp = sp * 181 / 256;
  g->moving = (uint8_t)(dx || dy);
  if (dy > 0) g->pdir = 0;
  if (dy < 0) g->pdir = 1;
  if (dx < 0) g->pdir = 2;
  if (dx > 0) g->pdir = 3;
  nx = g->px + dx * sp;
  ny = g->py + dy * sp;
  if (box_free(g, nx, g->py)) g->px = nx;
  if (box_free(g, g->px, ny)) g->py = ny;
  if (g->moving) g->panim = (uint16_t)(g->panim + dt); else g->panim = 0;
  if (g->coffee) g->coffee = (uint16_t)(g->coffee > dt / 33u + 1u ? g->coffee - (dt / 33u + 1u) : 0);

camera:
  /* camera: scroll when the player nears the screen border */
  px = g->px / FIX; py = g->py / FIX;
  if (px - g->cam_x < 110) g->cam_x = px - 110;
  if (px - g->cam_x > SCR_W - 110) g->cam_x = px - (SCR_W - 110);
  if (py - g->cam_y < 74) g->cam_y = py - 74;
  if (py - g->cam_y > SCR_H - 56) g->cam_y = py - (SCR_H - 56);
  if (g->cam_x < 0) g->cam_x = 0;
  if (g->cam_y < 0) g->cam_y = 0;
  if (g->cam_x > MAP_W * 16 - SCR_W) g->cam_x = MAP_W * 16 - SCR_W;
  if (g->cam_y > MAP_H * 16 - SCR_H) g->cam_y = MAP_H * 16 - SCR_H;

  /* interact */
  if (PRESS(IN_A)) {
    int fx = px + (g->pdir == 2 ? -12 : g->pdir == 3 ? 12 : 0);
    int fy = py - 4 + (g->pdir == 1 ? -12 : g->pdir == 0 ? 12 : 0);
    int bi = world_booth_at_counter(&g->world, fx >> 4, fy >> 4);
    if (bi < 0 && g->pdir == 1) bi = world_booth_at_counter(&g->world, px >> 4, (py - 14) >> 4);
    if (bi >= 0) open_shop(g, bi);
    else if ((fy >> 4) >= MAP_H - 1 && (fx >> 4) >= 28 && (fx >> 4) <= 31) {
      set_mode(g, MODE_CONFIRM); g->confirm_kind = 0; g->cur = 1; game_sfx(g, SFX_OK);
    } else if (!g->stun) throw_knowledge(g);
  } else if ((g->in & IN_A) && !g->stun && g->fire_cd == 0 && (g->in_prev & IN_A)) {
    /* hold A to keep throwing (slower) */
    throw_knowledge(g);
    g->fire_cd = (uint8_t)(g->boon_insp ? 7 : 16);
  }
  g->shield_r = field_radius(g);
  if (g->mp_mode) mp_hall_step(g);
  if (g->retro_t) g->retro_t--;
  if (g->retro_id != 0xFF) {
    int32_t rx = (g->retro_x * 16 + 8) * FIX - g->px, ry = (g->retro_y * 16 + 10) * FIX - g->py;
    if (rx < 11 * FIX && rx > -11 * FIX && ry < 9 * FIX && ry > -9 * FIX) {
      /* found a hidden retro machine: nostalgia is a power-up */
      char m[48], v[16];
      uint8_t id = g->retro_id;
      int32_t bonus = id == RETRO_COUNT - 1 ? 100000 : 5000 * (int32_t)(id + 1u) * (1 + g->s.city / 3);
      g->s.retro = (uint8_t)(g->s.retro | 1u << id);
      g->s.money += bonus;
      if (g->s.xp < 9) g->s.xp++;
      g->boon_insp = 600; g->shield_cd = 0;
      if (id == RETRO_COUNT - 1) { g->boon_know = 900; g->boon_str = 600; if (g->s.xp < 9) g->s.xp++; }
      on_strcpy(m, "RETRO BONUS! ", 48); on_strcat(m, on_retro_name[id], 48);
      on_strcat(m, " +", 48); on_fmt_money(v, bonus); on_strcat(m, v, 48);
      game_message(g, m, K_GOLD4);
      game_sfx(g, SFX_RANK);
      g->retro_t = 120;
      g->retro_x = id;       /* the banner shows this one */
      g->retro_id = 0xFF;
    }
  }
  shots_step(g, dt);
  /* world simulation */
  for (i = 0; i < g->nnpc; ++i) npc_step(g, &g->npc[i], dt);
}

static void update_world_time(Game *g, uint32_t dt) {
  uint32_t game_dt = dt * (DAY_GAME_MS / DAY_REAL_MS);
  int32_t net_h = (int32_t)g->ev.income_h - (int32_t)g->ev.cost_h; /* cents per hour */
  int32_t cents;
  g->clock_ms += game_dt;
  /* live rent: cents per game hour */
  cents = (int32_t)on_muldiv((uint32_t)(net_h < 0 ? -net_h : net_h), game_dt, 36000u); /* x100 */
  g->income_acc += net_h < 0 ? -cents : cents;
  while (g->income_acc >= 10000) { g->s.money += 1; g->income_acc -= 10000; }
  while (g->income_acc <= -10000) { g->s.money -= 1; g->income_acc += 10000; }
  g->market_tick = (uint16_t)(g->market_tick + dt);
  if (g->market_tick >= 1500u) { g->market_tick = 0; market_tick(g); }
  offers_tick(g, dt);
  if (g->clock_ms >= g->day_ms - 1800000u && g->clock_ms - game_dt < g->day_ms - 1800000u)
    game_message(g, "The hall closes in 30 minutes!", K_ORANGE4);
}

/* ---- menus ------------------------------------------------------------------ */
static void update_shop(Game *g) {
  Booth *b = &g->world.booth[g->shop_booth];
  if (PRESS(IN_B) || PRESS(IN_START)) { set_mode(g, MODE_EXPO); game_sfx(g, SFX_CLOSE); return; }
  if (REP(IN_UP) && g->cur > 0) { g->cur--; game_sfx(g, SFX_BLIP); }
  if (REP(IN_DOWN) && g->cur + 1 < b->nitems) { g->cur++; game_sfx(g, SFX_BLIP); }
  if (REP(IN_RIGHT) && g->qty_step < 9) { g->qty_step++; game_sfx(g, SFX_BLIP); }
  if (REP(IN_LEFT) && g->qty_step > 0) { g->qty_step--; game_sfx(g, SFX_BLIP); }
  if (PRESS(IN_R) && g->qty_step < 9) g->qty_step = 9;
  if (PRESS(IN_L)) g->qty_step = 0;
  if (PRESS(IN_A) && b->nitems) game_buy(g, g->shop_booth, g->cur, qty_steps[g->qty_step]);
  if (PRESS(IN_D)) { set_mode(g, MODE_BUILD); g->tab = 0; g->cur = 0; g->panel = 0; g->carry = NOITEM; }
}

static uint8_t owned_list(const Game *g, uint8_t *out, int filter) {
  /* filter: 0 all, 1 hardware, 2 software */
  uint8_t i, n = 0;
  for (i = 0; i < on_item_count; ++i) {
    int sw = on_items[i].cat == CAT_SW;
    if (!g->s.inv[i]) continue;
    if ((filter == 1 && sw) || (filter == 2 && !sw)) continue;
    out[n++] = i;
  }
  return n;
}

static void update_inventory(Game *g) {
  uint8_t list[ITEM_MAX], n = owned_list(g, list, 0);
  if (PRESS(IN_B) || PRESS(IN_C)) { set_mode(g, MODE_EXPO); game_sfx(g, SFX_CLOSE); return; }
  if (REP(IN_UP) && g->cur > 0) { g->cur--; game_sfx(g, SFX_BLIP); }
  if (REP(IN_DOWN) && g->cur + 1 < n) { g->cur++; game_sfx(g, SFX_BLIP); }
  if (REP(IN_RIGHT) && g->qty_step < 9) g->qty_step++;
  if (REP(IN_LEFT) && g->qty_step > 0) g->qty_step--;
  if (g->cur >= n) g->cur = n ? (uint8_t)(n - 1) : 0;
  if (g->cur < g->scroll) g->scroll = g->cur;
  if (g->cur >= g->scroll + UI_INV_ROWS) g->scroll = (int16_t)(g->cur - UI_INV_ROWS + 1);
  if (PRESS(IN_A) && n) {
    uint8_t it = list[g->cur];
    if (game_sell(g, it, qty_steps[g->qty_step])) {
      char m[48];
      on_strcpy(m, "Sold. Market value: ", 48);
      {
        char v[16];
        on_fmt_money(v, game_sell_price(g, it));
        on_strcat(m, v, 48);
        on_strcat(m, " each", 48);
      }
      game_message(g, m, K_GREEN4);
      hpc_fix_design(&g->s.design);
    }
  }
  if (PRESS(IN_D)) { set_mode(g, MODE_BUILD); g->tab = 0; g->cur = 0; g->panel = 0; g->carry = NOITEM; }
}

static uint8_t bin_list(const Game *g, uint8_t *out) {
  return owned_list(g, out, g->tab == 1 ? 2 : 1);
}

static void build_drop(Game *g) {
  Design *d = &g->s.design;
  uint8_t r;
  if (g->tab == 0) r = hpc_place_hw(d, g->cur, g->carry);
  else r = hpc_place_sw(d, g->cur, g->carry);
  if (r != PL_OK) {
    game_message(g, on_place_text(r, 0), K_RED3);
    game_sfx(g, SFX_ERR);
    return;
  }
  if (g->tab == 0) {
    d->hw[g->cur] = g->carry;
    d->n[g->cur] = hpc_count_max(d, g->cur);
    if (g->cur == SL_RAM && d->hw[SL_CPU] != NOITEM) {
      uint32_t want = (uint32_t)on_items[d->hw[SL_CPU]].d * d->n[SL_CPU];
      if (want < d->n[SL_RAM]) d->n[SL_RAM] = (uint8_t)want;
    }
    if (g->cur == SL_NIC) d->n[SL_NIC] = 1;
    if (g->cur == SL_STORAGE) d->n[SL_STORAGE] = (uint8_t)(g->s.inv[g->carry] > 16 ? 16 : g->s.inv[g->carry]);
  } else {
    d->sw[g->cur] = g->carry;
  }
  hpc_fix_design(d);
  {
    char m[48];
    on_strcpy(m, "Installed ", 48);
    on_strcat(m, on_items[g->carry].name, 48);
    game_message(g, m, K_GREEN4);
  }
  g->carry = NOITEM;
  g->ev_dirty = 1;
  game_sfx(g, SFX_OK);
}

static void update_build(Game *g) {
  Design *d = &g->s.design;
  uint8_t list[ITEM_MAX], n = bin_list(g, list);
  uint8_t rows = g->tab == 0 ? SL_COUNT : LY_COUNT;
  /* mouse: hover selects, left click acts like A */
  int click = 0;
  if (g->mouse_on) {
    int mx = g->mouse_x, my = g->mouse_y;
    if (mx < UI_BIN_X - 4 && my >= UI_SLOT_Y && my < UI_SLOT_Y + rows * UI_SLOT_H && g->tab < 2) {
      g->panel = 0; g->cur = (uint8_t)(rows - 1 - (my - UI_SLOT_Y) / UI_SLOT_H);
    } else if (mx >= UI_BIN_X && my >= UI_BIN_Y && my < UI_BIN_Y + UI_BIN_ROWS * UI_BIN_H && g->tab < 2 && g->carry == NOITEM) {
      int k = g->scroll2 + (my - UI_BIN_Y) / UI_BIN_H;
      if (k < n) { g->panel = 1; g->cur2 = (uint8_t)k; }
    }
    click = (g->mouse_btn & 1) && !(g->mouse_prev & 1);
  }
  if (PRESS(IN_L)) { g->tab = (uint8_t)((g->tab + 2) % 3); g->cur = 0; g->panel = 0; g->carry = NOITEM; g->scroll = 0; game_sfx(g, SFX_BLIP); return; }
  if (PRESS(IN_R)) { g->tab = (uint8_t)((g->tab + 1) % 3); g->cur = 0; g->panel = 0; g->carry = NOITEM; g->scroll = 0; game_sfx(g, SFX_BLIP); return; }
  if (g->tab == 2) {
    if (PRESS(IN_B) || PRESS(IN_D)) { set_mode(g, MODE_EXPO); game_sfx(g, SFX_CLOSE); }
    if (REP(IN_DOWN) && g->scroll < (int16_t)g->ev.ndiag) g->scroll++;
    if (REP(IN_UP) && g->scroll > 0) g->scroll--;
    return;
  }
  if (g->panel == 0) {
    if (PRESS(IN_B)) {
      if (g->carry != NOITEM) { g->carry = NOITEM; game_sfx(g, SFX_CLOSE); }
      else { set_mode(g, MODE_EXPO); game_sfx(g, SFX_CLOSE); }
      return;
    }
    if (PRESS(IN_D) && g->carry == NOITEM) {
      if (g->tab == 0 && d->hw[g->cur] != NOITEM) { d->hw[g->cur] = NOITEM; hpc_fix_design(d); g->ev_dirty = 1; game_sfx(g, SFX_CLOSE); }
      else if (g->tab == 1 && d->sw[g->cur] != NOITEM) { d->sw[g->cur] = NOITEM; hpc_fix_design(d); g->ev_dirty = 1; game_sfx(g, SFX_CLOSE); }
      return;
    }
    /* the stack is drawn bottom-up: UP climbs the hierarchy */
    if (REP(IN_DOWN)) { g->cur = (uint8_t)(g->cur ? g->cur - 1 : rows - 1); game_sfx(g, SFX_BLIP); }
    if (REP(IN_UP)) { g->cur = (uint8_t)((g->cur + 1) % rows); game_sfx(g, SFX_BLIP); }
    if (g->tab == 0 && d->hw[g->cur] != NOITEM && (REP(IN_LEFT) || REP(IN_RIGHT))) {
      uint8_t mx = hpc_count_max(d, g->cur);
      if (REP(IN_RIGHT) && d->n[g->cur] < mx) d->n[g->cur]++;
      if (REP(IN_LEFT) && d->n[g->cur] > 1) d->n[g->cur]--;
      g->ev_dirty = 1;
      game_sfx(g, SFX_BLIP);
    }
    if (PRESS(IN_A) || click) {
      if (g->carry != NOITEM) build_drop(g);
      else if (n) {
        /* open the parts bin at the first part that fits this slot */
        uint8_t k;
        g->panel = 1;
        g->cur2 = 0;
        for (k = 0; k < n; ++k) {
          uint8_t it = list[k];
          if ((g->tab == 0 && hpc_slot_for_item(it) == g->cur) ||
              (g->tab == 1 && on_items[it].kind == g->cur)) { g->cur2 = k; break; }
        }
        g->carry_from = g->cur;
        game_sfx(g, SFX_OK);
      } else {
        game_message(g, g->tab == 0 ? "No hardware yet: shop at the booths!" : "No software yet: visit open source booths!", K_ORANGE4);
        game_sfx(g, SFX_ERR);
      }
    }
  } else {
    if (PRESS(IN_B)) { g->panel = 0; game_sfx(g, SFX_CLOSE); return; }
    if (REP(IN_UP) && g->cur2 > 0) { g->cur2--; game_sfx(g, SFX_BLIP); }
    if (REP(IN_DOWN) && g->cur2 + 1 < n) { g->cur2++; game_sfx(g, SFX_BLIP); }
    if ((PRESS(IN_A) || click) && n) {
      g->carry = list[g->cur2 < n ? g->cur2 : n - 1];
      g->panel = 0;
      g->cur = g->carry_from;
      game_sfx(g, SFX_PICK);
    }
  }
  if (g->cur2 < g->scroll2) g->scroll2 = g->cur2;
  if (g->cur2 >= g->scroll2 + UI_BIN_ROWS) g->scroll2 = (int16_t)(g->cur2 - UI_BIN_ROWS + 1);
}

static void update_pause(Game *g) {
  if (PRESS(IN_B) || PRESS(IN_START)) { set_mode(g, MODE_EXPO); return; }
  if (REP(IN_UP)) { g->cur = (uint8_t)(g->cur ? g->cur - 1 : 7); game_sfx(g, SFX_BLIP); }
  if (REP(IN_DOWN)) { g->cur = (uint8_t)((g->cur + 1) % 8); game_sfx(g, SFX_BLIP); }
  if (!PRESS(IN_A)) return;
  game_sfx(g, SFX_OK);
  switch (g->cur) {
    case 0: set_mode(g, MODE_EXPO); break;
    case 1: set_mode(g, MODE_INVENTORY); g->cur = 0; g->scroll = 0; g->qty_step = 0; g->prev_mode = MODE_EXPO; break;
    case 2: set_mode(g, MODE_BUILD); g->tab = 0; g->cur = 0; g->panel = 0; g->carry = NOITEM; break;
    case 3: set_mode(g, MODE_BUILD); g->tab = 2; g->cur = 0; g->scroll = 0; g->carry = NOITEM; break;
    case 4: g->tip = (uint8_t)((g->tip + 1u) % on_tip_count); set_mode(g, MODE_TIP); break;
    case 5: g->want_save = 1; game_message(g, "Game saved.", K_GREEN4); set_mode(g, MODE_EXPO); break;
    case 6: set_mode(g, MODE_CONFIRM); g->confirm_kind = 0; g->cur = 1; break;
    default: set_mode(g, MODE_CONFIRM); g->confirm_kind = 1; g->cur = 1; break;
  }
}

static void update_confirm(Game *g) {
  if (REP(IN_LEFT) || REP(IN_RIGHT) || REP(IN_UP) || REP(IN_DOWN)) { g->cur ^= 1; game_sfx(g, SFX_BLIP); }
  if (PRESS(IN_B)) { set_mode(g, MODE_EXPO); return; }
  if (PRESS(IN_A)) {
    if (g->cur == 1) { set_mode(g, MODE_EXPO); game_sfx(g, SFX_CLOSE); return; }
    if (g->confirm_kind == 0) leave_expo(g);
    else { set_mode(g, MODE_TITLE); g->music = MUS_TITLE; g->cur = 0; }
  }
}

static void update_title(Game *g) {
  uint8_t items = 5;
  if (REP(IN_UP)) { g->cur = (uint8_t)(g->cur ? g->cur - 1 : items - 1); game_sfx(g, SFX_BLIP); }
  if (REP(IN_DOWN)) { g->cur = (uint8_t)((g->cur + 1) % items); game_sfx(g, SFX_BLIP); }
  if (g->cur == 1 && !g->has_save && (REP(IN_DOWN) || REP(IN_UP))) g->cur = (uint8_t)(REP(IN_DOWN) ? 2 : 0);
  if (REP(IN_LEFT) || REP(IN_RIGHT)) { g->she ^= 1u; g->cur = 0; game_sfx(g, SFX_BLIP); }   /* he-nerd or she-nerd */
  if (PRESS(IN_A) || PRESS(IN_START)) {
    game_sfx(g, SFX_OK);
    switch (g->cur) {
      case 0: g->mp_mode = MP_SOLO; g->mp_want = 0; game_new(g); break;
      case 1: if (g->has_save) { g->mp_mode = MP_SOLO; g->mp_want = 0; g->want_load = 1; } break;
      case 2:
        set_mode(g, MODE_LOBBY); g->cur = 0;
        if (g->mp_mode == MP_SOLO) g->mp_mode = MP_TEAM;
        g->mp_want = 1;
        break;
      case 3: set_mode(g, MODE_HELP); g->scroll = 0; break;
      default: set_mode(g, MODE_CREDITS); break;
    }
  }
}

/* the multiplayer lobby: mode, team, start */
static void update_lobby(Game *g) {
  uint8_t rows = g->mp_mode == MP_TEAM ? 3 : 2;
  if (PRESS(IN_B)) { g->mp_want = 0; g->mp_mode = MP_SOLO; set_mode(g, MODE_TITLE); g->cur = 2; game_sfx(g, SFX_CLOSE); return; }
  if (REP(IN_UP)) { g->cur = (uint8_t)(g->cur ? g->cur - 1 : rows - 1); game_sfx(g, SFX_BLIP); }
  if (REP(IN_DOWN)) { g->cur = (uint8_t)((g->cur + 1) % rows); game_sfx(g, SFX_BLIP); }
  if (g->cur >= rows) g->cur = (uint8_t)(rows - 1);
  if (REP(IN_LEFT) || REP(IN_RIGHT) || (PRESS(IN_A) && g->cur + 1 < rows)) {
    if (g->cur == 0) { g->mp_mode = g->mp_mode == MP_TEAM ? MP_VERSUS : MP_TEAM; on_memset(g->peer, 0, sizeof(g->peer)); }
    else if (g->cur == 1 && rows == 3) g->mp_team ^= 1u;
    game_sfx(g, SFX_BLIP);
    return;
  }
  if (PRESS(IN_A) || PRESS(IN_START)) {
    uint8_t mode = g->mp_mode, team = g->mp_team;
    game_sfx(g, SFX_OK);
    game_new(g);
    g->mp_mode = mode; g->mp_team = team; g->mp_want = 1;
    g->s.seed = MP_SEED;                 /* the same halls for every player */
    g->s.player_shirt = mode == MP_TEAM ? (team ? CR_CL_BLUE : CR_CL_RED) : CR_CL_GREEN;
    game_start_city(g, 0);
  }
}

void game_step(Game *g, uint32_t input, uint32_t dt) {
  if (dt > 100u) dt = 100u;
  if (dt == 0) dt = 1;
  read_input(g, input);
  g->frame++;
  g->mode_t++;
  g->nsfx = 0;
  if (g->msg_t) g->msg_t--;
  g->music_duck = 0;
  /* typed-key shortcuts (PRG32 read_key) */
  if (g->key && (g->mode == MODE_EXPO)) {
    if (g->key == 'i' || g->key == 'I') { set_mode(g, MODE_INVENTORY); g->cur = 0; g->scroll = 0; }
    else if (g->key == 'b' || g->key == 'B') { set_mode(g, MODE_BUILD); g->tab = 0; g->cur = 0; g->panel = 0; g->carry = NOITEM; }
    else if (g->key == 'r' || g->key == 'R') { set_mode(g, MODE_BUILD); g->tab = 2; g->scroll = 0; g->carry = NOITEM; }
  }
  g->key = 0;
  switch (g->mode) {
    case MODE_TITLE: update_title(g); break;
    case MODE_LOBBY: update_lobby(g); break;
    case MODE_HELP:
      if (REP(IN_DOWN) && g->scroll < HELP_PAGES - 1) g->scroll++;
      if (REP(IN_UP) && g->scroll > 0) g->scroll--;
      if (PRESS(IN_B) || PRESS(IN_A) || PRESS(IN_START)) { if (PRESS(IN_A) && g->scroll < HELP_PAGES - 1) g->scroll++; else set_mode(g, MODE_TITLE); }
      break;
    case MODE_CREDITS:
      if (PRESS(IN_B) || PRESS(IN_A) || PRESS(IN_START)) set_mode(g, MODE_TITLE);
      break;
    case MODE_INTRO:
      if (g->mode_t > 20 && (PRESS(IN_A) || PRESS(IN_START))) { set_mode(g, MODE_EXPO); game_sfx(g, SFX_OK); }
      break;
    case MODE_EXPO:
      update_expo(g, dt);
      if (g->mode == MODE_EXPO || g->mode == MODE_SHOP) update_world_time(g, dt);
      if (g->clock_ms >= g->day_ms && g->mode == MODE_EXPO) leave_expo(g);
      break;
    case MODE_SHOP:
      g->music_duck = 1;
      update_shop(g);
      update_world_time(g, dt);
      break;
    case MODE_PAUSE: g->music_duck = 1; update_pause(g); break;
    case MODE_CONFIRM: g->music_duck = 1; update_confirm(g); break;
    case MODE_TIP:
      g->music_duck = 1;
      if (PRESS(IN_A) || PRESS(IN_B) || PRESS(IN_START)) { set_mode(g, MODE_EXPO); g->evil_f = 0; }
      break;
    case MODE_INVENTORY: g->music_duck = 1; update_inventory(g); break;
    case MODE_BUILD: g->music_duck = 1; update_build(g); break;
    case MODE_TRAVEL:
      if (g->mode_t > 60 && (PRESS(IN_A) || PRESS(IN_START))) {
        game_sfx(g, SFX_OK);
        if (g->s.money < -250000) { set_mode(g, MODE_GAMEOVER); break; }
        if (g->s.city + 1u >= CITY_COUNT) { set_mode(g, MODE_FINALE); g->music = MUS_FINALE; g->reveal = 0; g->want_score = 1; g->s.finished = 1; }
        else { game_start_city(g, (uint8_t)(g->s.city + 1u)); g->want_save = 1; }
      }
      break;
    case MODE_FINALE:
      if (g->reveal < 1000) g->reveal = (uint16_t)(g->reveal + 4);
      if (g->mode_t == 40 || g->mode_t == 300) game_sfx(g, SFX_RANK);
      if (g->mode_t > 320 && (PRESS(IN_A) || PRESS(IN_START))) { set_mode(g, MODE_CREDITS); g->music = MUS_TITLE; }
      break;
    case MODE_GAMEOVER:
      if (g->mode_t > 60 && (PRESS(IN_A) || PRESS(IN_START))) { set_mode(g, MODE_TITLE); g->music = MUS_TITLE; }
      break;
    default: break;
  }
  if (g->mode == MODE_TITLE || g->mode == MODE_CREDITS || g->mode == MODE_HELP) {
    if (g->music != MUS_TITLE && g->mode != MODE_CREDITS) g->music = MUS_TITLE;
  }
  if (g->ev_dirty) game_eval(g);
  g->mouse_prev = g->mouse_btn;
}

/* ---- status bands ------------------------------------------------------------ */
void game_status(const Game *g, char *top, char *bottom, int cap) {
  char t[24];
  top[0] = bottom[0] = 0;
  if (g->mode == MODE_TITLE || g->mode == MODE_HELP || g->mode == MODE_CREDITS) {
    on_strcpy(top, "OVERCLOCKING NERDS", cap);
    on_strcpy(bottom, "Scale the TOP500 with your own cluster", cap);
    return;
  }
  on_strcpy(top, on_cities[g->s.city].name, cap);
  on_strcat(top, "  ", cap);
  {
    uint32_t mins = g->clock_ms / 60000u, h = 9u + mins / 60u, m = mins % 60u;
    if (h > 18u) { h = 18u; m = 0u; }
    on_fmt_u(t, h); on_strcat(top, t, cap); on_strcat(top, ":", cap);
    if (m < 10u) on_strcat(top, "0", cap);
    on_fmt_u(t, m); on_strcat(top, t, cap);
  }
  on_strcat(top, "  ", cap);
  on_fmt_money(t, g->s.money);
  on_strcat(top, t, cap);
  if (g->ev.income_h) {
    on_strcat(top, "  +", cap);
    on_fmt_money(t, (int32_t)(g->ev.income_h / 100u));
    on_strcat(top, t, cap);
    on_strcat(top, "/h", cap);
  }
  on_strcpy(bottom, "Rmax ", cap);
  on_fmt_flops(t, g->ev.can_submit ? g->ev.rmax_ctf : 0);
  on_strcat(bottom, t, cap);
  on_strcat(bottom, "  TOP500 ", cap);
  if (g->ev.top_rank) { on_strcat(bottom, "#", cap); on_fmt_u(t, g->ev.top_rank); on_strcat(bottom, t, cap); }
  else on_strcat(bottom, "-", cap);
  on_strcat(bottom, "  GREEN500 ", cap);
  if (g->ev.green_rank) { on_strcat(bottom, "#", cap); on_fmt_u(t, g->ev.green_rank); on_strcat(bottom, t, cap); }
  else on_strcat(bottom, "-", cap);
}
