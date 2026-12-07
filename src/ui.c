/* Every screen of the game, drawn into the current strip. ui_draw() reads
 * the game state and never changes it. */
#include "on.h"
#include "gen/assets.h"
#include "ui_layout.h"

#define FIX 16
static const char month_name[13][5] = {"", "JAN", "FEB", "MAR", "APR", "MAY", "JUNE", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
static const char sock_name[8][4] = {"", "QX4", "QX5", "QX6", "NA1", "NA2", "RV1", "RV2"};
static const char api_name[5][7] = {"", "HIP", "SYCL", "XLA", "OpenCL"};
static const char cool_name[4][10] = {"", "air", "liquid", "immersion"};

/* ---- helpers --------------------------------------------------------------- */
static void catu(char *d, uint32_t v, int cap) { char t[12]; on_fmt_u(t, v); on_strcat(d, t, cap); }

static int text_c(int cx, int y, const char *s, uint8_t c) {
  return gfx_text(cx - gfx_text_w(s) / 2, y, s, c);
}
static void text_cs(int cx, int y, const char *s, uint8_t c) {
  gfx_text_sh(cx - gfx_text_w(s) / 2, y, s, c, K_INK0);
}
static void text_r(int rx, int y, const char *s, uint8_t c) { gfx_text(rx - gfx_text_w(s), y, s, c); }

/* Word-wrap s into lines of at most w pixels; returns the lines drawn. */
static int text_wrap(int x, int y, int w, const char *s, uint8_t c, int max_lines) {
  int per = w / 6, lines = 0;
  while (*s && lines < max_lines) {
    char l[64];
    int len = on_strlen(s), n = len > per ? per : len;
    if (n > 63) n = 63;
    if (n < len) { int k = n; while (k > 0 && s[k] != ' ') k--; if (k > 0) n = k; }
    on_memcpy(l, s, (size_t)n); l[n] = 0;
    gfx_text(x, y + lines * 9, l, c);
    s += n; while (*s == ' ') s++;
    lines++;
  }
  return lines;
}

uint8_t ui_item_icon(uint8_t id, uint8_t *acc) {
  const Item *it = &on_items[id];
  *acc = it->cat == CAT_SW ? (uint8_t)(it->kind % 9) : on_brands[it->brand].accent;
  switch (it->cat) {
    case CAT_CPU: return IC_CPU;
    case CAT_BOARD: *acc = ACC_PCB; return IC_BOARD;
    case CAT_RAM: return IC_RAM;
    case CAT_GPU: return IC_GPU;
    case CAT_NPU: return IC_NPU;
    case CAT_FPGA: return IC_FPGA;
    case CAT_NIC: return IC_NIC;
    case CAT_SWITCH: return IC_SWITCH;
    case CAT_COOL: return it->kind == COOL_AIR ? IC_AIRCOOL : it->kind == COOL_DLC ? IC_LIQUID : IC_IMMERSE;
    case CAT_PSU: return IC_PSU;
    case CAT_RACK: return IC_RACK;
    case CAT_STORAGE: return IC_STORAGE;
    default: return IC_DISC;
  }
}

static void item_spec(uint8_t id, char *o, int cap) {
  const Item *it = &on_items[id];
  char t[16];
  o[0] = 0;
  switch (it->cat) {
    case CAT_CPU:
      catu(o, it->a, cap); on_strcat(o, " cores ", cap);
      on_fmt_fix2(t, it->b / 10u); on_strcat(o, t, cap); on_strcat(o, "GHz ", cap);
      catu(o, it->c, cap); on_strcat(o, "FLOP/c ", cap);
      catu(o, it->d, cap); on_strcat(o, "ch ", cap);
      on_strcat(o, sock_name[it->kind], cap);
      break;
    case CAT_BOARD:
      catu(o, it->a, cap); on_strcat(o, (it->d >> 8) == RAM_DDR4 ? "S DDR4x" : "S DDR5x", cap);
      catu(o, it->b, cap); on_strcat(o, " PCIe x", cap); catu(o, it->c, cap);
      on_strcat(o, " ", cap); catu(o, it->d & 0xFFu, cap); on_strcat(o, "U ", cap);
      on_strcat(o, sock_name[it->kind], cap);
      return;
    case CAT_RAM:
      catu(o, it->a, cap); on_strcat(o, it->kind == RAM_DDR4 ? " GB DDR4 " : " GB DDR5 ", cap);
      catu(o, it->b, cap); on_strcat(o, " MT/s", cap);
      return;
    case CAT_GPU: case CAT_NPU: case CAT_FPGA:
      on_strcat(o, "FP64 ", cap);
      if (it->a) { char f[12]; on_fmt_u(f, it->a / 10u); on_strcat(o, f, cap); on_strcat(o, ".", cap); catu(o, it->a % 10u, cap); on_strcat(o, "TF ", cap); }
      else on_strcat(o, "NONE ", cap);
      catu(o, it->b, cap); on_strcat(o, "GB AI ", cap);
      catu(o, it->c, cap); on_strcat(o, "TF ", cap);
      on_strcat(o, api_name[it->kind], cap);
      break;
    case CAT_NIC:
      catu(o, it->a, cap); on_strcat(o, it->kind == FAB_IB ? " Gb/s InfiniBand" : " Gb/s Ethernet", cap);
      break;
    case CAT_SWITCH:
      catu(o, it->a, cap); on_strcat(o, " ports ", cap); catu(o, it->b, cap);
      on_strcat(o, it->kind == FAB_IB ? "G InfiniBand" : "G Ethernet", cap);
      break;
    case CAT_COOL:
      on_strcat(o, cool_name[it->kind], cap); on_strcat(o, " max ", cap); catu(o, it->a, cap);
      on_strcat(o, "W PUE ", cap); on_fmt_fix2(t, it->b); on_strcat(o, t, cap);
      break;
    case CAT_PSU:
      catu(o, it->a, cap); on_strcat(o, " W  ", cap); catu(o, it->b, cap); on_strcat(o, "% efficient", cap);
      return;
    case CAT_RACK:
      catu(o, it->a, cap); on_strcat(o, "U  ", cap); catu(o, it->b, cap); on_strcat(o, " kW max", cap);
      return;
    case CAT_STORAGE:
      catu(o, it->a, cap); on_strcat(o, " TB  ", cap); catu(o, it->b, cap); on_strcat(o, " GB/s", cap);
      break;
    default:
      on_strcat(o, on_layer_name[it->kind], cap);
      if (it->a & (1u << LY_MPI)) on_strcat(o, (it->a & (1u << LY_BLAS)) ? " needs MPI+BLAS" : " needs MPI", cap);
      else if (it->kind != LY_OS) on_strcat(o, " needs an OS", cap);
      else on_strcat(o, " - the base layer", cap);
      return;
  }
  if (it->watts) { on_strcat(o, " ", cap); catu(o, it->watts, cap); on_strcat(o, "W", cap); }
}

static void money_text(char *o, int32_t v) { on_fmt_money(o, v); }

static uint8_t walk_frame(uint8_t dir, uint16_t anim, int moving, int *flip) {
  static const uint8_t seq[4] = {0, 1, 0, 2};
  uint8_t f = moving ? seq[(anim / 130u) & 3u] : 0;
  *flip = 0;
  if (dir == 0) return (uint8_t)(CH_DOWN0 + f);
  if (dir == 1) return (uint8_t)(CH_UP0 + f);
  if (dir == 2) *flip = 1;
  return (uint8_t)(CH_SIDE0 + f);
}

/* ---- exhibition floor ------------------------------------------------------- */
typedef struct { int16_t x, y; uint8_t kind, idx; } Drawable;

static void draw_person(int fx, int fy, uint8_t dir, uint16_t anim, int moving, int she, const uint8_t *pal) {
  int flip;
  uint8_t fr = (uint8_t)(walk_frame(dir, anim, moving, &flip) + (she ? CH_FEM : 0));
  gfx_dither(fx - 6, fy - 1, 12, 3, K_INK0);
  gfx_char(fr, fx - 8, fy - 23, flip, pal);
}

/* retro machine drawing ops: {op, x, y, w, h, colour}; op 0 rect, 1 key grid (w x h keys, 2 px
   apart, odd rows shifted), 2 key row 3 px apart, 3 checkered ball, 9 end */
static const uint8_t retro_ops[][6] = {
  /* black wedge, grey rubber keys, a rainbow flash in the corner */
  {0, 0, 5, 24, 9, K_INK0}, {0, 0, 5, 24, 1, K_STEEL2}, {0, 0, 14, 24, 1, K_STEEL1}, {1, 2, 7, 10, 4, K_STEEL5},
  {0, 19, 13, 1, 1, K_RED3}, {0, 20, 12, 1, 1, K_RED3}, {0, 20, 13, 1, 1, K_GOLD4}, {0, 21, 12, 1, 1, K_GOLD4},
  {0, 21, 13, 1, 1, K_GREEN3}, {0, 22, 12, 1, 1, K_GREEN3}, {0, 22, 13, 1, 1, K_CYAN3}, {0, 23, 12, 1, 1, K_CYAN3},
  {9, 0, 0, 0, 0, 0},
  /* the beige-brown breadbin: dark keys, function keys, LED */
  {0, 1, 5, 22, 1, K_WOOD4}, {0, 0, 6, 24, 8, K_WOOD3}, {0, 0, 14, 24, 1, K_WOOD1}, {1, 2, 7, 8, 4, K_WOOD0},
  {0, 20, 7, 2, 1, K_GOLD2}, {0, 20, 9, 2, 1, K_GOLD2}, {0, 20, 11, 2, 1, K_GOLD2}, {0, 20, 13, 2, 1, K_GOLD2},
  {0, 7, 13, 8, 1, K_WOOD0}, {0, 21, 5, 1, 1, K_RED4},
  {9, 0, 0, 0, 0, 0},
  /* off-white wedge, side floppy slot, a red-white checkered ball */
  {3, 4, 4, 3, 0, 0}, {0, 6, 8, 18, 7, K_STEEL6}, {0, 6, 8, 18, 1, K_STEEL7}, {0, 6, 15, 18, 1, K_STEEL3},
  {1, 8, 10, 7, 3, K_STEEL4}, {0, 22, 11, 2, 1, K_INK0},
  {9, 0, 0, 0, 0, 0},
  /* grey wedge, slanted function keys, keypad block */
  {0, 0, 5, 24, 9, K_STEEL5}, {0, 0, 5, 24, 1, K_STEEL6}, {0, 0, 14, 24, 1, K_STEEL2},
  {2, 2, 7, 5, 1, K_STEEL2}, {2, 3, 6, 5, 1, K_STEEL2}, {1, 2, 9, 7, 3, K_STEEL7}, {0, 18, 8, 4, 5, K_STEEL3},
  {0, 19, 9, 1, 1, K_STEEL7}, {0, 21, 9, 1, 1, K_STEEL7}, {0, 19, 11, 1, 1, K_STEEL7}, {0, 21, 11, 1, 1, K_STEEL7},
  {9, 0, 0, 0, 0, 0},
  /* a grey pocket brick: green screen, cross pad, two buttons */
  {0, 6, 0, 12, 16, K_STEEL5}, {0, 6, 0, 12, 1, K_STEEL6}, {0, 17, 15, 1, 1, K_STEEL3}, {0, 7, 1, 10, 7, K_STEEL2},
  {0, 8, 2, 8, 5, K_CGREEN2}, {0, 9, 3, 3, 1, K_CGREEN0}, {0, 13, 5, 2, 1, K_CGREEN0}, {0, 8, 10, 3, 1, K_INK0},
  {0, 9, 9, 1, 3, K_INK0}, {0, 14, 10, 2, 2, K_MAGENTA2}, {0, 16, 9, 1, 2, K_MAGENTA2}, {0, 15, 9, 1, 1, K_MAGENTA2},
  {0, 10, 13, 1, 1, K_STEEL3}, {0, 12, 13, 1, 1, K_STEEL3},
  {9, 0, 0, 0, 0, 0},
  /* a silver clamshell: two screens, one of them touch */
  {0, 4, 0, 16, 7, K_STEEL6}, {0, 6, 1, 12, 5, K_BLUE3}, {0, 7, 2, 4, 1, K_CYAN4}, {0, 4, 7, 16, 1, K_STEEL3},
  {0, 4, 8, 16, 8, K_STEEL6}, {0, 8, 9, 8, 6, K_BLUE2}, {0, 9, 10, 1, 1, K_CYAN3}, {0, 5, 11, 1, 3, K_INK0},
  {0, 4, 12, 3, 1, K_INK0}, {0, 18, 11, 1, 1, K_INK0}, {0, 17, 12, 1, 1, K_INK0}, {0, 19, 12, 1, 1, K_INK0},
  {0, 18, 13, 1, 1, K_INK0},
  {9, 0, 0, 0, 0, 0},
  /* a 1984 beige compact: all-in-one box, small black-and-white screen with
     a menu bar and a window, floppy slot under it, a one-button mouse */
  {0, 5, 0, 14, 16, K_STEEL6}, {0, 5, 0, 14, 1, K_STEEL7}, {0, 18, 1, 1, 15, K_STEEL4}, {0, 6, 15, 12, 1, K_STEEL3},
  {0, 7, 2, 10, 8, K_STEEL3}, {0, 8, 3, 8, 6, K_WHITE0}, {0, 8, 4, 8, 1, K_STEEL4}, {0, 9, 5, 5, 3, K_INK0},
  {0, 10, 6, 3, 1, K_WHITE0}, {0, 11, 12, 5, 1, K_INK0}, {0, 7, 13, 2, 1, K_STEEL4},
  {0, 20, 12, 3, 4, K_STEEL6}, {0, 20, 12, 3, 1, K_STEEL7}, {0, 20, 13, 3, 1, K_STEEL4}, {0, 19, 11, 1, 1, K_STEEL4},
  {9, 0, 0, 0, 0, 0},
  /* PRG32 pad: light-grey shell on a dark base, black screen with the
     glowing logo, stick on the left, dark and red buttons in a diamond */
  {0, 3, 3, 3, 1, K_STEEL5}, {0, 18, 3, 3, 1, K_STEEL5}, {0, 0, 6, 6, 9, K_NIGHT2}, {0, 18, 6, 6, 9, K_NIGHT2},
  {0, 6, 6, 12, 7, K_NIGHT2}, {0, 1, 4, 22, 9, K_STEEL6}, {0, 0, 5, 24, 8, K_STEEL6}, {0, 0, 12, 6, 2, K_STEEL6},
  {0, 18, 12, 6, 2, K_STEEL6}, {0, 1, 4, 22, 1, K_STEEL7}, {0, 7, 5, 10, 7, K_STEEL4}, {0, 8, 6, 8, 5, K_INK0},
  {0, 9, 8, 3, 1, K_CYAN4}, {0, 12, 8, 3, 1, K_MAGENTA4}, {0, 2, 8, 3, 3, K_INK0}, {0, 3, 7, 1, 1, K_INK0},
  {0, 3, 11, 1, 1, K_INK0}, {0, 2, 8, 1, 1, K_NIGHT3}, {0, 19, 6, 2, 2, K_NIGHT1}, {0, 21, 6, 2, 1, K_RED3},
  {0, 21, 7, 1, 1, K_RED2}, {0, 22, 7, 1, 1, K_RED3}, {0, 18, 8, 2, 2, K_NIGHT1}, {0, 20, 8, 2, 2, K_RED3},
  {9, 0, 0, 0, 0, 0},
};

/* Hidden retro machines: 24x16 pixel homages, scale 1 or 2. Generic shapes
   and colours only - no logos or names. */
static void ui_retro(uint8_t id, int x, int y, int sc) {
  const uint8_t (*o)[6] = retro_ops;
  int r, c;
  while (id) { if ((*o)[0] == 9) id--; o++; }
  for (; (*o)[0] != 9; ++o) {
    int ox = (*o)[1], oy = (*o)[2], w = (*o)[3], h = (*o)[4];
    uint8_t col = (*o)[5];
    switch ((*o)[0]) {
      case 0: gfx_rect(x + ox * sc, y + oy * sc, w * sc, h * sc, col); break;
      case 3:
        for (r = -3; r <= 3; ++r) for (c = -3; c <= 3; ++c)
          if (r * r + c * c <= 10)
            gfx_rect(x + (ox + c) * sc, y + (oy + r) * sc, sc, sc, ((r + 3) / 2 + (c + 3) / 2) & 1 ? K_WHITE0 : K_RED3);
        break;
      default:
        for (r = 0; r < h; ++r) for (c = 0; c < w; ++c)
          gfx_rect(x + ((*o)[0] == 1 ? ox + c * 2 + (r & 1) : ox + c * 3) * sc, y + (oy + r * 2) * sc, sc, sc, col);
        break;
    }
  }
}

static const uint8_t faction_badge[FACTION_COUNT] = {ACC_STEEL, ACC_GOLD, ACC_CYAN, ACC_MAGENTA, ACC_GREEN};
static uint8_t faction_col(uint8_t f) {
  return f == FACTION_EMPIRE ? K_RED4 : f == FACTION_CLOUD ? K_CYAN4 : f == FACTION_SKAINET ? K_MAGENTA4 : K_GREEN4;
}
static const char faction_tag[FACTION_COUNT][10] = {"", "EMPIRE", "CLOUD", "skAInet", "ACIDGREEN"};

/* the CEO fight bar under the HUD */
static void draw_boss_bar(const Game *g) {
  const Npc *n;
  int w, x;
  if (g->boss_bar == 0xFF || g->boss_bar >= g->nnpc) return;
  n = &g->npc[g->boss_bar];
  if (!n->boss || !n->hp_max) return;
  gfx_shade(60, 13, 200, 11);
  gfx_text(64, 15, on_boss_name[n->rival], faction_col(n->rival));
  x = 148; w = 106;
  gfx_rect(x, 16, w, 5, K_NIGHT1);
  gfx_rect(x, 16, w * n->hp / n->hp_max, 5, n->flash ? K_WHITE0 : K_RED3);
  gfx_rect(x, 16, w * n->hp / n->hp_max, 1, K_RED4);
  gfx_frame(x - 1, 15, w + 2, 7, K_STEEL4);
}

static void draw_hud(const Game *g) {
  char t[48], u[24];
  gfx_shade(0, 0, SCR_W, 11);
  gfx_rect(0, 11, SCR_W, 1, gfx_accent(on_cities[g->s.city].carpet, 3));
  on_strcpy(t, on_cities[g->s.city].name, 48);
  gfx_text(3, 2, t, K_GOLD4);
  {
    uint32_t mins = g->clock_ms / 60000u, h = 9u + mins / 60u, m = mins % 60u;
    if (h >= 18u) { h = 18u; m = 0u; }
    on_fmt_u(t, h); on_strcat(t, m < 10u ? ":0" : ":", 48); catu(t, m, 48);
    gfx_text(72, 2, t, g->clock_ms > g->day_ms - 1800000u && (g->frame & 16) ? K_RED4 : K_STEEL7);
  }
  money_text(t, g->s.money);
  gfx_text(110, 2, t, g->s.money < 0 ? K_RED4 : K_GREEN4);
  if (g->ev.income_h) {
    u[0] = '+'; money_text(u + 1, (int32_t)(g->ev.income_h / 100u)); on_strcat(u, "/h", 24);
    gfx_text(166, 2, u, K_GREEN3);
  }
  on_strcpy(t, "TOP500 ", 48);
  if (g->ev.top_rank) { on_strcat(t, "#", 48); catu(t, g->ev.top_rank, 48); } else on_strcat(t, "--", 48);
  text_r(SCR_W - 3, 2, t, g->ev.top_rank ? K_CYAN4 : K_STEEL5);
  if (g->coffee) gfx_icon(IC_COFFEECUP, 218, -3, 0xFF);
  /* AT-Field charge */
  gfx_rect(236, 3, 18, 5, K_NIGHT1);
  gfx_rect(236, 3, 18 - (int)(g->shield_cd * 18u / 240u), 5, g->shield_cd ? K_ORANGE1 : K_ORANGE4);
  gfx_frame(235, 2, 20, 7, K_STEEL3);
  /* CEOs still in the hall, and the academics' gifts */
  {
    int k, x = 4;
    for (k = 0; k < g->ceo_total; ++k) {
      uint8_t c = k < g->ceo_left ? K_GOLD4 : K_STEEL2;
      gfx_rect(x + k * 8, 186, 6, 3, c);
      gfx_pixel(x + k * 8, 185, c); gfx_pixel(x + k * 8 + 3, 184, c); gfx_pixel(x + k * 8 + 5, 185, c);
    }
    x = SCR_W - 4;
    if (g->boon_know) { x -= 8; gfx_rect(x, 184, 6, 5, K_CYAN3); gfx_vline(x + 3, 184, 188, K_WHITE0); }
    if (g->boon_insp) { x -= 8; gfx_circle(x + 3, 186, 2, K_MAGENTA4); }
    if (g->boon_str) { x -= 8; gfx_rect(x, 184, 6, 5, K_ORANGE3); gfx_frame(x, 184, 6, 5, K_ORANGE4); }
    if (g->mp_mode) {
      char t2[16];
      on_strcpy(t2, g->mp_mode == MP_TEAM ? (g->mp_team ? "TEAM B " : "TEAM A ") : "VS ", 16);
      catu(t2, mp_count(g), 16); on_strcat(t2, "P", 16);
      gfx_text(40, 183, t2, g->mp_status == 2 ? (g->mp_mode == MP_TEAM ? (g->mp_team ? K_CYAN4 : K_RED4) : K_ORANGE4) : K_STEEL4);
    }
    if (g->s.xp) { char t2[6]; t2[0] = 'X'; t2[1] = 'P'; on_fmt_u(t2 + 2, g->s.xp); text_r(x - 3, 183, t2, K_GOLD4); }
  }
  draw_boss_bar(g);
  if (g->retro_t) {
    uint8_t id = g->retro_x;
    gfx_panel(56, 26, 208, 74, ACC_GOLD);
    text_cs(160, 31, "RETRO BONUS!", (g->frame >> 2) & 1 ? K_GOLD4 : K_WHITE0);
    ui_retro(id, 136, 42, 2);
    text_c(160, 76, on_retro_name[id], K_CYAN4);
    text_c(160, 87, on_retro_info[id], K_STEEL6);
  }
}

static void draw_offer_arrow(const Game *g) {
  const Booth *b;
  int bx, by, ax, ay;
  if (g->offer_booth == 0xFF) return;
  b = &g->world.booth[g->offer_booth];
  if (!b->offer_left) return;
  bx = b->x * 16 + 48 - g->cam_x;
  by = b->y * 16 + 32 - g->cam_y;
  if (bx >= 0 && bx < SCR_W && by >= 12 && by < SCR_H) return;
  ax = bx < 14 ? 14 : bx > SCR_W - 14 ? SCR_W - 14 : bx;
  ay = by < 26 ? 26 : by > SCR_H - 14 ? SCR_H - 14 : by;
  if ((g->frame >> 3) & 1) {
    gfx_circle(ax, ay, 9, K_GOLD3);
    gfx_circle(ax, ay, 7, K_RED2);
    gfx_text(ax - 2, ay - 3, "$", K_WHITE0);
    if (bx < 14) gfx_tri(ax - 13, ay, ax - 9, ay - 4, ax - 9, ay + 4, K_GOLD4);
    if (bx > SCR_W - 14) gfx_tri(ax + 13, ay, ax + 9, ay - 4, ax + 9, ay + 4, K_GOLD4);
    if (by < 26) gfx_tri(ax, ay - 13, ax - 4, ay - 9, ax + 4, ay - 9, K_GOLD4);
    if (by > SCR_H - 14) gfx_tri(ax, ay + 13, ax - 4, ay + 9, ax + 4, ay + 9, K_GOLD4);
  }
}


/* "A:SHOP CPUs/GPUs": the first two kinds a booth sells, "+" when there are more */
static const char *booth_hint(const Booth *b, char *out) {
  int i, j, n = 0, more = 0;
  uint8_t seen[2];
  on_strcpy(out, "A:SHOP", 32);
  for (i = 0; i < b->nitems && i < BOOTH_ITEMS; i++) {
    uint8_t cat;
    if (b->item[i] == NOITEM) continue;
    cat = on_items[b->item[i]].cat;
    if (cat == CAT_SWITCH) cat = CAT_NIC;   /* both are "Network" */
    for (j = 0; j < n; j++) if (seen[j] == cat) break;
    if (j < n) continue;
    if (n == 2) { more = 1; break; }
    seen[n++] = cat;
    on_strcat(out, n == 1 ? " " : "/", 32);
    on_strcat(out, on_cat_kind(cat), 32);
  }
  if (more) on_strcat(out, "+", 32);
  return out;
}

static void draw_expo(const Game *g) {
  const World *w = &g->world;
  int tx0 = g->cam_x >> 4, ox = -(g->cam_x & 15);
  int ty0 = (g->cam_y + on_clip_y0) >> 4, ty1 = (g->cam_y + on_clip_y1 - 1) >> 4;
  int tx, ty, i, n = 0;
  Drawable dr[BOOTH_MAX + NPC_MAX + MP_PEERS + 1];
  uint8_t pal[16];
  for (ty = ty0; ty <= ty1 && ty < MAP_H; ++ty) {
    int sy = ty * 16 - g->cam_y;
    for (tx = 0; tx <= SCR_W / 16; ++tx) {
      int cx = tx0 + tx, sx = ox + tx * 16;
      uint8_t o;
      if (cx >= MAP_W) break;
      gfx_tile(w->base[ty][cx], sx, sy, world_cell_accent(w, cx, ty), 0);
      o = w->over[ty][cx];
      if (o != 0xFF) gfx_tile(o, sx, sy, o == TL_SOFA ? ACC_PURPLE : o == TL_ROLLUP ? ACC_CYAN : 0xFF, 1);
    }
  }
  /* booth signs, products and sale stickers */
  for (i = 0; i < w->nbooth; ++i) {
    const Booth *b = &w->booth[i];
    int sx = b->x * 16 - g->cam_x, sy = b->y * 16 - g->cam_y, k, shown = 0;
    uint8_t acc;
    if (b->brand == 0xFF || sx > SCR_W || sx < -100 || sy > on_clip_y1 || sy < on_clip_y0 - 70) continue;
    acc = on_brands[b->brand].accent;
    if (on_brands[b->brand].kind != BRAND_INFO) {
      int tw = gfx_text_w(on_brands[b->brand].name) + 6;
      gfx_rect(sx + 34 - tw / 2, sy + 2, tw, 10, gfx_accent(acc, 0));
      gfx_rect(sx + 34 - tw / 2, sy + 11, tw, 1, K_INK0);
      gfx_text(sx + 37 - tw / 2, sy + 3, on_brands[b->brand].name, K_WHITE0);
    } else {
      gfx_rect(sx + 12, sy + 36, 72, 10, K_BLUE1);
      text_c(sx + 48, sy + 37, "i  INFO DESK", K_WHITE0);
    }
    if (on_brands[b->brand].kind == BRAND_EVIL) {
      /* closed black boxes with padlocks */
      for (k = 0; k < 3; ++k) {
        int bx = sx + 18 + k * 20, by = sy + 40;
        gfx_rect(bx, by, 14, 12, K_INK0);
        gfx_frame(bx, by, 14, 12, gfx_accent(acc, 2));
        gfx_pixel(bx + 3, by + 3, (g->frame >> 3) + (uint32_t)k & 1 ? K_RED4 : K_RED1);
        gfx_rect(bx + 5, by + 6, 5, 4, K_GOLD3);
        gfx_frame(bx + 6, by + 3, 3, 4, K_GOLD4);
      }
    }
    for (k = 0; k < b->nitems && shown < 4; ++k) {
      uint8_t a2, ic;
      if (b->stock[k] == 0) continue;
      ic = ui_item_icon(b->item[k], &a2);
      gfx_icon(ic, sx + 16 + shown * 16, sy + 40, a2);
      shown++;
    }
    if (b->offer_left && b->offer_slot != 0xFF) {
      char t[12];
      t[0] = '-'; on_fmt_u(t + 1, b->offer_pct); on_strcat(t, "%", 12);
      gfx_rect(sx + 62, sy + 14, 34, 11, (g->frame >> 2) & 1 ? K_RED2 : K_GOLD2);
      gfx_frame(sx + 62, sy + 14, 34, 11, K_INK0);
      gfx_text(sx + 66, sy + 16, t, K_WHITE0);
    }
    dr[n].x = (int16_t)(b->x * 16 + 48); dr[n].y = (int16_t)(b->y * 16 + 44);
    dr[n].kind = 0; dr[n].idx = (uint8_t)i; n++;
  }
  for (i = 0; i < g->nnpc; ++i) {
    dr[n].x = (int16_t)(g->npc[i].x / FIX); dr[n].y = (int16_t)(g->npc[i].y / FIX);
    dr[n].kind = 1; dr[n].idx = (uint8_t)i; n++;
  }
  dr[n].x = (int16_t)(g->px / FIX); dr[n].y = (int16_t)(g->py / FIX); dr[n].kind = 2; dr[n].idx = 0; n++;
  for (i = 0; i < MP_PEERS; ++i) {   /* the other players in this hall */
    const MpPeer *p = &g->peer[i];
    if (!p->id || p->x == -32768 || p->city != g->s.city) continue;
    dr[n].x = p->x; dr[n].y = p->y; dr[n].kind = 3; dr[n].idx = (uint8_t)i; n++;
  }
  for (i = 1; i < n; ++i) {
    int k = i;
    while (k > 0 && dr[k - 1].y > dr[k].y) { Drawable t = dr[k]; dr[k] = dr[k - 1]; dr[k - 1] = t; k--; }
  }
  for (i = 0; i < n; ++i) {
    int fx = dr[i].x - g->cam_x, fy = dr[i].y - g->cam_y;
    if (fy < on_clip_y0 - 2 || fy - 44 > on_clip_y1 || fx < -40 || fx > SCR_W + 40) continue;
    if (dr[i].kind == 0) {
      const Booth *b = &w->booth[dr[i].idx];
      uint8_t lk = b->vendor_look;
      gfx_char_pal(pal, (uint8_t)(CR_SKIN_A + lk % 3u), (uint8_t)(CR_HAIR_K + (lk >> 2) % 5u),
                   (uint8_t)(CR_CL_BLUE + (lk >> 4) % 10u), CR_CL_DARK, on_brands[b->brand].accent);
      if (on_brands[b->brand].kind == BRAND_HW || on_brands[b->brand].kind == BRAND_SW)
        for (tx = 0; tx < 3; ++tx) pal[8 + tx] = gfx_accent(on_brands[b->brand].accent, 1 + tx);
      if (on_brands[b->brand].kind == BRAND_EVIL) {
        static const uint8_t suit[FACTION_COUNT] = {0, CR_CL_RED, CR_CL_WHITE, CR_CL_DARK, CR_CL_GREEN};
        gfx_char_pal(pal, (uint8_t)(CR_SKIN_A + lk % 3u), CR_HAIR_K, suit[b->brand - BRAND_EVIL0 + 1], CR_CL_DARK,
                     faction_badge[b->brand - BRAND_EVIL0 + 1]);
        pal[14] = K_INK0;
      }
      draw_person(fx, fy - 12, 0, 0, 0, (lk ^ (lk >> 3)) & 1u, pal);
    } else if (dr[i].kind == 1) {
      const Npc *p = &g->npc[dr[i].idx];
      uint8_t fc = faction_col(p->rival);
      gfx_char_pal(pal, p->skin, p->hair, p->shirt, p->pants, p->ally ? ACC_GOLD : faction_badge[p->rival]);
      if (p->rival) pal[14] = p->rival == FACTION_SKAINET ? K_RED3 : K_INK0;   /* dark glasses */
      if (p->ally == 2) pal[14] = K_CYAN4;                                      /* lab goggles */
      if (p->boss && p->rival == FACTION_ACIDGREEN) {  /* a black leather jacket with a sheen */
        pal[8] = K_INK0; pal[9] = K_STEEL0; pal[10] = K_STEEL3;
      }
      if (p->spy == SPY_AGENT) pal[14] = K_INK0;                               /* dark glasses */
      if (p->spy == SPY_SWALLOW) pal[15] = p->dir ? pal[9] : K_GOLD4;             /* a gold necklace */
      if (p->spy == SPY_RAVEN) pal[15] = p->dir ? pal[9] : K_WHITE0;              /* a white shirt front */
      if (p->boss) {
        gfx_circle(fx, fy - 2, 9 + (int)((g->frame >> 2) & 1), gfx_accent(faction_badge[p->rival], 3));
      }
      if (!(p->flash & 2)) draw_person(fx, fy, p->dir, p->anim, p->wait == 0 && p->stun == 0, p->she, pal);
      if (p->spy == SPY_AGENT) { /* the trench coat spy's hat */
        gfx_rect(fx - 6, fy - 24, 13, 1, K_WOOD1);
        gfx_rect(fx - 4, fy - 27, 9, 3, K_WOOD1);
        gfx_rect(fx - 4, fy - 25, 9, 1, K_INK0);
      }
      if (p->spy == SPY_RAVEN && !p->dir && !(p->flash & 2)) { /* bow tie */
        gfx_pixel(fx - 1, fy - 11, K_INK0); gfx_pixel(fx + 1, fy - 11, K_INK0); gfx_pixel(fx, fy - 11, K_STEEL1);
      }
      if (p->boss) { /* a crown of the evil corporate kind */
        gfx_rect(fx - 5, fy - 28, 11, 3, K_GOLD3);
        gfx_pixel(fx - 5, fy - 30, K_GOLD4); gfx_pixel(fx, fy - 31, K_GOLD4); gfx_pixel(fx + 5, fy - 30, K_GOLD4);
        gfx_rect(fx - 4, fy - 29, 9, 1, K_GOLD4);
      }
      if (p->ally == 1) { /* mortarboard and tassel */
        gfx_rect(fx - 6, fy - 27, 13, 2, K_INK0);
        gfx_rect(fx - 3, fy - 26, 7, 2, K_INK0);
        gfx_vline(fx + 5, fy - 26, fy - 22, K_GOLD4);
      }
      if (p->stun) {
        int k;
        for (k = 0; k < 3; ++k) gfx_pixel(fx - 6 + k * 6 + (int)((g->frame >> 2) % 3u), fy - 30 - (k & 1), K_GOLD4);
      } else if (p->bubble) {
        gfx_rect(fx - 6, fy - 37, 13, 10, K_WHITE0);
        gfx_frame(fx - 6, fy - 37, 13, 10, K_INK0);
        gfx_text(fx - 2, fy - 35, p->ally ? "!" : p->spy ? (p->spy == SPY_AGENT ? "?" : "\x04") : p->rival == FACTION_EMPIRE ? "X" : "\x7f",
                 p->ally ? K_GREEN2 : p->spy ? K_MAGENTA3 : K_RED2);
      } else if (p->boss) {
        text_c(fx, fy - 40, on_boss_name[p->rival], fc);
      } else if (p->ally && !p->fire) {
        text_c(fx, fy - 36, p->ally == 1 ? "PROF." : "DR.", (g->frame >> 4) & 1 ? K_GOLD4 : K_WHITE0);
      } else if (p->spy && !p->fire && ((g->frame >> 5) & 1)) {
        static const char spy_tag[4][8] = {"", "SPY", "SWALLOW", "RAVEN"};
        text_c(fx, fy - 36, spy_tag[p->spy], K_MAGENTA4);
      } else if (p->rival && ((g->frame >> 5) & 1)) {
        text_c(fx, fy - 36, faction_tag[p->rival], fc);
      }
    } else if (dr[i].kind == 3) {
      const MpPeer *p = &g->peer[dr[i].idx];
      char nm[8];
      uint8_t c = g->mp_mode == MP_VERSUS ? K_ORANGE4 : p->team ? K_CYAN4 : K_RED4;
      gfx_char_pal(pal, CR_SKIN_B, CR_HAIR_K, p->shirt, CR_CL_JEANS, mp_opponent(g, p) ? ACC_RED : ACC_GREEN);
      if (p->shield) gfx_circle(fx, fy - 8, 18 + (int)(g->frame & 3), K_ORANGE3);
      draw_person(fx, fy, p->dir, p->anim, p->moving, p->she, pal);
      mp_name(nm, p->id);
      gfx_rect(fx - 20, fy - 37, 40, 9, K_INK0);
      text_c(fx, fy - 36, nm, mp_opponent(g, p) ? c : K_GREEN4);
    } else {
      gfx_char_pal(pal, g->s.player_skin, g->s.player_hair, g->s.player_shirt, CR_CL_JEANS, ACC_GOLD);
      if (g->shield_t) {
        /* AT-Field: nested orange octagons, rippling outwards */
        int k, rr = (int)(g->shield_r / FIX);
        for (k = 0; k < 3; ++k) {
          int r = rr - k * 7 - (int)((45 - g->shield_t + k * 3) % 7), q;
          uint8_t c = k == 0 ? K_ORANGE4 : k == 1 ? K_ORANGE3 : K_ORANGE2;
          if (r < 6) continue;
          if (g->shield_t < 10 && (g->frame & 1)) continue;
          q = r * 5 / 12;
          gfx_line(fx - q, fy - 8 - r, fx + q, fy - 8 - r, c); gfx_line(fx + q, fy - 8 - r, fx + r, fy - 8 - q, c);
          gfx_line(fx + r, fy - 8 - q, fx + r, fy - 8 + q, c); gfx_line(fx + r, fy - 8 + q, fx + q, fy - 8 + r, c);
          gfx_line(fx + q, fy - 8 + r, fx - q, fy - 8 + r, c); gfx_line(fx - q, fy - 8 + r, fx - r, fy - 8 + q, c);
          gfx_line(fx - r, fy - 8 + q, fx - r, fy - 8 - q, c); gfx_line(fx - r, fy - 8 - q, fx - q, fy - 8 - r, c);
        }
      }
      if (g->boon_str && (g->frame & 2)) gfx_circle(fx, fy - 10, 13, K_GOLD3);
      if (g->boon_know && (g->frame & 4)) { gfx_pixel(fx - 8, fy - 24, K_CYAN4); gfx_pixel(fx + 8, fy - 20, K_CYAN4); }
      if (!(g->stun && (g->frame & 2))) draw_person(fx, fy, g->pdir, g->panim, g->moving, g->s.player_she, pal);
      if (g->coffee && (g->frame & 4)) { gfx_pixel(fx + 6, fy - 26, K_STEEL6); gfx_pixel(fx + 7, fy - 28, K_STEEL6); }
    }
  }
  /* the hidden retro machine: only a glint until you are close */
  if (g->retro_id != 0xFF) {
    int rx = g->retro_x * 16 + 8 - g->cam_x, ry = g->retro_y * 16 + 8 - g->cam_y;
    int ddx = g->retro_x * 16 + 8 - g->px / FIX, ddy = g->retro_y * 16 + 8 - g->py / FIX;
    if (ddx < 0) ddx = -ddx;
    if (ddy < 0) ddy = -ddy;
    if (ddx < 44 && ddy < 36) ui_retro(g->retro_id, rx - 12, ry - 8, 1);
    else if ((g->frame & 63) < 6) {
      gfx_pixel(rx, ry - 2, K_WHITE0); gfx_pixel(rx, ry + 2, K_WHITE0);
      gfx_pixel(rx - 2, ry, K_WHITE0); gfx_pixel(rx + 2, ry, K_WHITE0); gfx_pixel(rx, ry, K_GOLD4);
    }
  }
  /* projectiles */
  for (i = 0; i < SHOT_MAX; ++i) {
    const Shot *sh = &g->shot[i];
    int x, y;
    if (!sh->life) continue;
    x = sh->x / FIX - g->cam_x; y = sh->y / FIX - g->cam_y;
    if (x < -8 || x > SCR_W + 8 || y < on_clip_y0 - 8 || y > on_clip_y1 + 8) continue;
    switch (sh->kind) {
      case SHOT_BOOK:   /* a blue book with white pages */
        gfx_rect(x - 3, y - 3, 7, 6, K_BLUE3); gfx_rect(x - 2, y - 2, 5, 4, K_WHITE0); gfx_vline(x, y - 2, y + 1, K_BLUE2); break;
      case SHOT_SCROLL: /* a parchment scroll */
        gfx_rect(x - 3, y - 2, 7, 4, K_GOLD4); gfx_vline(x - 4, y - 3, y + 2, K_ORANGE2); gfx_vline(x + 4, y - 3, y + 2, K_ORANGE2); break;
      case SHOT_DISK:   /* a disk of open-source code */
        gfx_rect(x - 3, y - 3, 7, 7, K_GREEN2); gfx_rect(x - 1, y - 3, 3, 2, K_WHITE0); gfx_rect(x - 2, y + 1, 5, 2, K_INK0); break;
      case SHOT_COIN:   /* a gold coin */
        gfx_circle(x, y, 3, K_GOLD3); gfx_pixel(x, y, K_GOLD4); gfx_pixel(x - 1, y - 1, K_WHITE0); break;
      default:          /* a bundle of banknotes */
        gfx_rect(x - 5, y - 3, 11, 6, K_GREEN3); gfx_frame(x - 5, y - 3, 11, 6, K_GREEN1);
        gfx_text(x - 2, y - 3, "\x7f", K_GREEN1); break;
    }
  }
  /* prompt */
  {
    int px = g->px / FIX, py = g->py / FIX;
    int fxp = px + (g->pdir == 2 ? -12 : g->pdir == 3 ? 12 : 0);
    int fyp = py - 4 + (g->pdir == 1 ? -12 : g->pdir == 0 ? 12 : 0);
    int bi = world_booth_at_counter(w, fxp >> 4, fyp >> 4);
    const char *pr = 0;
    char hint[32];
    if (bi < 0 && g->pdir == 1) bi = world_booth_at_counter(w, px >> 4, (py - 14) >> 4);
    if (bi >= 0) {
      uint8_t k = on_brands[w->booth[bi].brand].kind;
      pr = k == BRAND_COFFEE ? "A:COFFEE \x7f" "4" : k == BRAND_INFO ? "A:ASK" : k == BRAND_SW ? "A:GET" : k == BRAND_EVIL ? "A:LISTEN" : "A:SHOP";
      if (k == BRAND_HW) pr = booth_hint(&w->booth[bi], hint);
    } else if ((fyp >> 4) >= MAP_H - 1 && (fxp >> 4) >= 28 && (fxp >> 4) <= 31) pr = "A:EXIT";
    if (pr) {
      int sx = px - g->cam_x, sy = py - g->cam_y - 38, tw = gfx_text_w(pr) + 6;
      gfx_rect(sx - tw / 2, sy, tw, 11, K_INK0);
      gfx_frame(sx - tw / 2, sy, tw, 11, K_GOLD3);
      gfx_text(sx - tw / 2 + 3, sy + 2, pr, K_GOLD4);
    }
  }
  draw_offer_arrow(g);
  draw_hud(g);
}

static void draw_toast(const Game *g) {
  int tw;
  if (!g->msg_t || !g->msg[0]) return;
  tw = gfx_text_w(g->msg) + 12;
  gfx_rect(160 - tw / 2, 172, tw, 14, K_INK0);
  gfx_frame(160 - tw / 2, 172, tw, 14, g->msg_col);
  gfx_text(160 - tw / 2 + 6, 176, g->msg, g->msg_col);
}

/* ---- shop ---------------------------------------------------------------- */
static void draw_shop(const Game *g) {
  const Booth *b = &g->world.booth[g->shop_booth];
  const Brand *br = &on_brands[b->brand];
  uint8_t acc = br->accent;
  int i, y;
  char t[48], u[24];
  static const uint16_t qs[10] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};
  gfx_shade(0, 0, SCR_W, SCR_H);
  gfx_panel(14, 14, 292, 172, acc);
  gfx_rect(16, 16, 288, 16, gfx_accent(acc, 1));
  gfx_text_sh(22, 20, br->name, K_WHITE0, K_INK0);
  if (br->kind == BRAND_SW) text_r(298, 20, "OPEN SOURCE - FREE", K_GREEN4);
  else { money_text(u, g->s.money); on_strcpy(t, "BUDGET ", 48); on_strcat(t, u, 48); text_r(298, 20, t, K_GREEN4); }
  y = 36;
  for (i = 0; i < b->nitems; ++i, y += 16) {
    uint8_t it = b->item[i], a2;
    int sel = i == g->cur;
    if (sel) { gfx_rect(18, y - 1, 284, 16, K_NIGHT2); gfx_frame(18, y - 1, 284, 16, K_GOLD3); }
    gfx_icon(ui_item_icon(it, &a2), 20, y - 1, a2);
    gfx_text(40, y + 3, on_items[it].name, sel ? K_WHITE0 : K_STEEL6);
    if (br->kind == BRAND_SW) {
      text_r(296, y + 3, g->s.inv[it] ? "OWNED" : b->stock[i] ? "FREE" : "CLOSED", g->s.inv[it] ? K_GREEN4 : b->stock[i] ? K_CYAN4 : K_RED4);
      continue;
    }
    money_text(u, game_price(g, it, b, i));
    text_r(232, y + 3, u, b->offer_left && b->offer_slot == i ? K_GOLD4 : K_STEEL7);
    if (g->trend[it] > 0) { u[0] = 1; u[1] = 0; gfx_text(236, y + 3, u, K_RED3); }
    if (g->trend[it] < 0) { u[0] = 2; u[1] = 0; gfx_text(236, y + 3, u, K_GREEN3); }
    if (b->stock[i]) { on_strcpy(u, "x", 24); catu(u, b->stock[i], 24); }
    else on_strcpy(u, "SOLD OUT", 24);
    text_r(296, y + 3, u, b->stock[i] ? K_STEEL5 : K_RED3);
    if (b->offer_left && b->offer_slot == i && ((g->frame >> 3) & 1)) gfx_text(150, y + 3, "SALE", K_GOLD4);
  }
  /* details */
  gfx_rect(18, 152, 284, 1, gfx_accent(acc, 2));
  if (b->nitems) {
    item_spec(b->item[g->cur], t, 48);
    gfx_text(22, 156, t, K_CYAN4);
  }
  if (br->kind == BRAND_SW) {
    gfx_text(22, 170, "A: TAKE A COPY   B: LEAVE", K_STEEL6);
  } else {
    on_strcpy(t, "QTY ", 48); catu(t, qs[g->qty_step], 48);
    gfx_text(22, 170, "<", K_GOLD3); gfx_text(30, 170, t, K_WHITE0);
    gfx_text(32 + gfx_text_w(t), 170, ">", K_GOLD3);
    if (b->nitems) {
      uint32_t q = qs[g->qty_step];
      if (q > b->stock[g->cur]) q = b->stock[g->cur];
      on_strcpy(t, "TOTAL ", 48);
      money_text(u, (int32_t)on_muldiv((uint32_t)game_price(g, b->item[g->cur], b, g->cur), q, 1u));
      on_strcat(t, u, 48);
      gfx_text(100, 170, t, K_GOLD4);
    }
    on_strcpy(t, "YOU OWN ", 48);
    if (b->nitems) catu(t, g->s.inv[b->item[g->cur]], 48);
    text_r(298, 170, t, K_STEEL6);
  }
}

/* ---- inventory ---------------------------------------------------------- */
static void draw_inventory(const Game *g) {
  uint8_t list[ITEM_MAX], n = 0, i;
  int y, k;
  char t[48], u[24];
  static const uint16_t qs[10] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};
  for (i = 0; i < on_item_count; ++i) if (g->s.inv[i]) list[n++] = i;
  gfx_fill(K_NIGHT0);
  gfx_panel(2, 2, 316, 196, ACC_CYAN);
  gfx_text_sh(10, 8, "INVENTORY", K_CYAN4, K_INK0);
  money_text(u, g->s.money);
  on_strcpy(t, "BUDGET ", 48); on_strcat(t, u, 48);
  text_r(310, 8, t, K_GREEN4);
  gfx_rect(6, 18, 308, 1, K_CYAN1);
  if (!n) { text_c(160, 90, "Empty. Visit the booths to shop!", K_STEEL6); return; }
  for (k = 0, y = 24; k < UI_INV_ROWS && g->scroll + k < n; ++k, y += 13) {
    uint8_t it = list[g->scroll + k];
    int sel = g->scroll + k == g->cur;
    if (sel) gfx_rect(6, y - 2, 176, 12, K_NIGHT2);
    gfx_text(10, y, on_cat_name[on_items[it].cat], K_STEEL4);
    gfx_text(58, y, on_items[it].name, sel ? K_WHITE0 : K_STEEL6);
    on_strcpy(u, "x", 24); catu(u, g->s.inv[it], 24);
    text_r(180, y, u, K_CYAN3);
  }
  if (n > UI_INV_ROWS) {
    gfx_rect(183, 24 + g->scroll * 150 / n, 2, 150 * UI_INV_ROWS / n, K_CYAN2);
  }
  /* detail */
  {
    uint8_t it = list[g->cur < n ? g->cur : n - 1], a2;
    const Item *p = &on_items[it];
    gfx_panel(190, 24, 124, 150, on_brands[p->brand].accent);
    gfx_icon(ui_item_icon(it, &a2), 196, 30, a2);
    gfx_text(216, 30, on_brands[p->brand].name, gfx_accent(on_brands[p->brand].accent, 3));
    gfx_text(216, 40, on_cat_name[p->cat], K_STEEL5);
    gfx_text(196, 54, p->name, K_WHITE0);
    item_spec(it, t, 48);
    text_wrap(196, 68, 114, t, K_CYAN4, 6);
    if (p->cat != CAT_SW) {
      on_strcpy(t, "Market ", 48); money_text(u, game_price(g, it, 0, -1)); on_strcat(t, u, 48);
      gfx_text(196, 124, t, K_STEEL6);
      on_strcpy(t, "Resale ", 48); money_text(u, game_sell_price(g, it)); on_strcat(t, u, 48);
      gfx_text(196, 134, t, K_GOLD4);
      on_strcpy(t, "< SELL ", 48); catu(t, qs[g->qty_step], 48); on_strcat(t, " >", 48);
      gfx_text(196, 156, t, K_WHITE0);
    } else {
      gfx_text(196, 134, "Open source: free", K_GREEN4);
      gfx_text(196, 144, "to use and share.", K_GREEN4);
    }
  }
  gfx_text(10, 186, "A:SELL  </>:QTY  D:BUILD  B:BACK", K_STEEL5);
}

/* ---- build ---------------------------------------------------------------- */
static void fmt_eval_line(const Eval *e, char *o, int cap) {
  char t[20];
  on_strcpy(o, "NODES ", cap); catu(o, e->nodes, cap);
  on_strcat(o, "  PEAK ", cap); on_fmt_flops(t, e->rpeak_ctf); on_strcat(o, t, cap);
  on_strcat(o, "  HPL ", cap); on_fmt_flops(t, e->rmax_ctf); on_strcat(o, t, cap);
  on_strcat(o, "  ", cap); on_fmt_watts(t, e->power_w); on_strcat(o, t, cap);
}

static void draw_build_tabs(const Game *g) {
  static const char tabs[3][10] = {"HARDWARE", "SOFTWARE", "REPORT"};
  int i;
  gfx_fill(K_NIGHT0);
  for (i = 0; i < 3; ++i) {
    int x = 4 + i * 80;
    uint8_t acc = i == 0 ? ACC_ORANGE : i == 1 ? ACC_GREEN : ACC_CYAN;
    gfx_rect(x, 4, 76, 14, i == g->tab ? gfx_accent(acc, 1) : K_NIGHT1);
    gfx_frame(x, 4, 76, 14, i == g->tab ? gfx_accent(acc, 3) : K_NIGHT3);
    text_c(x + 38, 8, tabs[i], i == g->tab ? K_WHITE0 : K_STEEL4);
  }
  text_r(316, 8, "L/R TAB", K_STEEL4);
  gfx_rect(0, 19, SCR_W, 1, K_NIGHT3);
}

static void draw_build(const Game *g) {
  const Design *d = &g->s.design;
  uint8_t list[ITEM_MAX], n = 0, i, rows = g->tab == 0 ? SL_COUNT : LY_COUNT;
  char t[56], u[24];
  int y, k;
  draw_build_tabs(g);
  for (i = 0; i < on_item_count; ++i) {
    int sw = on_items[i].cat == CAT_SW;
    if (g->s.inv[i] && ((g->tab == 1) == sw)) list[n++] = i;
  }
  gfx_text(UI_SLOT_X, 22, g->tab == 0 ? "NODE STACK, bottom-up" : "SOFTWARE, bottom-up", K_STEEL5);
  /* the stack: slot 0 at the bottom */
  gfx_vline(UI_SLOT_X + 3, UI_SLOT_Y, UI_SLOT_Y + rows * UI_SLOT_H - 2, K_NIGHT3);
  for (i = 0; i < rows; ++i) {
    uint8_t it = g->tab == 0 ? d->hw[i] : d->sw[i];
    int sel = i == g->cur && g->panel == 0;
    uint8_t acc = (uint8_t)(g->tab == 0 ? (i < 2 ? ACC_RED : i < 4 ? ACC_PCB : i < 8 ? ACC_BLUE : ACC_PURPLE) : (i % 9));
    y = UI_SLOT_Y + (rows - 1 - i) * UI_SLOT_H;
    gfx_rect(UI_SLOT_X + 8, y, UI_SLOT_W, UI_SLOT_H - 2, sel ? K_NIGHT3 : K_NIGHT1);
    gfx_rect(UI_SLOT_X + 8, y, 3, UI_SLOT_H - 2, gfx_accent(acc, it != NOITEM ? 3 : 1));
    gfx_rect(UI_SLOT_X + 1, y + 4, 7, 3, gfx_accent(acc, it != NOITEM ? 2 : 0));
    if (sel) gfx_frame(UI_SLOT_X + 8, y, UI_SLOT_W, UI_SLOT_H - 2, g->carry != NOITEM ? K_GOLD4 : K_CYAN3);
    gfx_text(UI_SLOT_X + 14, y + 2, g->tab == 0 ? on_slot_name[i] : on_layer_name[i], gfx_accent(acc, 3));
    if (it != NOITEM) {
      int counted = g->tab == 0 && (i == SL_CPU || i == SL_RAM || i == SL_ACCEL || i == SL_NIC || i == SL_STORAGE);
      on_strcpy(t, on_items[it].name, 56);
      if (on_strlen(t) > (counted ? 10 : 13)) t[counted ? 10 : 13] = 0;
      gfx_text(UI_SLOT_X + 62, y + 2, t, K_WHITE0);
      if (counted) {
        on_strcpy(u, "x", 24); catu(u, d->n[i], 24);
        text_r(UI_SLOT_X + UI_SLOT_W + 6, y + 2, u, K_GOLD4);
      }
    } else {
      gfx_text(UI_SLOT_X + 62, y + 2, "- empty -", K_NIGHT5);
    }
  }
  /* carried part floats beside the selected slot */
  if (g->carry != NOITEM) {
    uint8_t a2;
    int by = UI_SLOT_Y + (rows - 1 - g->cur) * UI_SLOT_H - 3 + (int)((g->frame >> 3) & 1);
    gfx_icon(ui_item_icon(g->carry, &a2), UI_SLOT_X + UI_SLOT_W - 4, by, a2);
  }
  /* parts bin */
  gfx_panel(UI_BIN_X - 4, 22, SCR_W - UI_BIN_X + 2, UI_BIN_ROWS * UI_BIN_H + 12, g->panel ? ACC_GOLD : ACC_NIGHT);
  gfx_text(UI_BIN_X, 24, "PARTS BIN", g->panel ? K_GOLD4 : K_STEEL5);
  if (!n) gfx_text(UI_BIN_X, 50, "(empty)", K_STEEL4);
  for (k = 0; k < UI_BIN_ROWS && g->scroll2 + k < n; ++k) {
    uint8_t it = list[g->scroll2 + k];
    int sel = g->panel == 1 && g->scroll2 + k == g->cur2;
    y = UI_BIN_Y + 2 + k * UI_BIN_H;
    if (sel) gfx_rect(UI_BIN_X - 2, y - 1, SCR_W - UI_BIN_X - 2, UI_BIN_H, K_NIGHT3);
    on_strcpy(t, on_items[it].name, 56);
    if (on_strlen(t) > 17) t[17] = 0;
    gfx_text(UI_BIN_X, y, t, sel ? K_WHITE0 : K_STEEL6);
    if (on_items[it].cat != CAT_SW) { on_strcpy(u, "x", 24); catu(u, g->s.inv[it], 24); text_r(SCR_W - 6, y, u, K_CYAN3); }
  }
  /* help line + detail of the hovered part */
  y = UI_BIN_Y + UI_BIN_ROWS * UI_BIN_H + 8;
  if (g->panel == 1 && n) item_spec(list[g->cur2 < n ? g->cur2 : n - 1], t, 56);
  else if (g->carry != NOITEM) on_strcpy(t, "Move to its slot, A: install", 56);
  else on_strcpy(t, "A:pick part  D:remove  </>:count", 56);
  text_wrap(UI_BIN_X, y, SCR_W - UI_BIN_X - 4, t, K_CYAN4, 3);
  /* metrics */
  gfx_rect(0, 176, SCR_W, 24, K_INK0);
  gfx_rect(0, 176, SCR_W, 1, K_NIGHT4);
  fmt_eval_line(&g->ev, t, 56);
  gfx_text(4, 179, t, K_WHITE0);
  on_strcpy(t, "TOP500 ", 56);
  if (g->ev.top_rank) { on_strcat(t, "#", 56); catu(t, g->ev.top_rank, 56); }
  else if (g->ev.top_would && !g->ev.can_submit) { on_strcat(t, "(#", 56); catu(t, g->ev.top_would, 56); on_strcat(t, " w/ HPL)", 56); }
  else on_strcat(t, "--", 56);
  on_strcat(t, "  GREEN500 ", 56);
  if (g->ev.green_rank) { on_strcat(t, "#", 56); catu(t, g->ev.green_rank, 56); } else on_strcat(t, "--", 56);
  on_strcat(t, "  ", 56);
  on_fmt_fix2(u, g->ev.gfw_x100); on_strcat(t, u, 56); on_strcat(t, " GF/W", 56);
  gfx_text(4, 189, t, K_CYAN4);
  if (g->ev.ndiag && on_diag_severity[g->ev.diag[0]] == 2 && ((g->frame >> 4) & 1))
    text_r(316, 189, "!", K_RED4);
}

static void stat_row(int x, int y, const char *label, const char *val, uint8_t c) {
  gfx_text(x, y, label, K_STEEL5);
  text_r(x + 150, y, val, c);
}

static void draw_report(const Game *g) {
  const Eval *e = &g->ev;
  char t[40], u[24];
  int y = 26, i;
  draw_build_tabs(g);
  gfx_panel(2, 22, 160, 176, ACC_CYAN);
  on_fmt_u(t, e->nodes);
  if (e->limit_slot < SL_COUNT && e->nodes) { on_strcat(t, " (", 40); on_strcat(t, on_slot_name[e->limit_slot], 40); on_strcat(t, ")", 40); }
  stat_row(7, y += 2, "Nodes", t, K_WHITE0);
  on_fmt_flops(t, e->node_gf * 100u / 1000u); stat_row(7, y += 11, "Node peak", t, K_WHITE0);
  on_fmt_flops(t, e->rpeak_ctf); stat_row(7, y += 11, "Rpeak", t, K_WHITE0);
  on_fmt_flops(t, e->rmax_ctf); stat_row(7, y += 11, "Rmax (HPL)", t, K_GOLD4);
  on_fmt_u(t, e->eff_pct10 / 10u); on_strcat(t, ".", 40); catu(t, e->eff_pct10 % 10u, 40); on_strcat(t, "%", 40);
  stat_row(7, y += 11, "HPL efficiency", t, K_WHITE0);
  on_fmt_watts(t, e->power_w); stat_row(7, y += 11, "Power", t, K_WHITE0);
  on_fmt_fix2(t, e->pue_x100); stat_row(7, y += 11, "PUE", t, K_WHITE0);
  on_fmt_fix2(t, e->gfw_x100); on_strcat(t, " GF/W", 40); stat_row(7, y += 11, "Efficiency", t, K_GREEN4);
  on_fmt_u(t, e->ai_tf); on_strcat(t, " TF", 40); stat_row(7, y += 11, "AI (BF16)", t, K_WHITE0);
  on_fmt_u(t, e->util_pct); on_strcat(t, "%", 40); stat_row(7, y += 11, "Utilisation", t, K_WHITE0);
  t[0] = '+'; on_fmt_money(t + 1, (int32_t)(e->income_h / 100u)); on_strcat(t, "/h", 40);
  if (e->rv_pct) { on_strcat(t, " RV+", 40); catu(t, e->rv_pct, 40); on_strcat(t, "%", 40); }
  stat_row(7, y += 11, "Rent", t, K_GREEN4);
  t[0] = '-'; on_fmt_money(t + 1, (int32_t)(e->cost_h / 100u)); on_strcat(t, "/h", 40);
  stat_row(7, y += 11, "Electricity", t, K_RED4);
  on_strcpy(t, e->top_rank ? "#" : "--", 40); if (e->top_rank) catu(t, e->top_rank, 40);
  stat_row(7, y += 13, "TOP500", t, K_CYAN4);
  on_strcpy(t, e->green_rank ? "#" : "--", 40); if (e->green_rank) catu(t, e->green_rank, 40);
  stat_row(7, y += 11, "GREEN500", t, K_GREEN4);
  on_fmt_flops(u, hpc_top500_ctf(g->s.city, 500));
  on_strcpy(t, "#500 needs ", 40); on_strcat(t, u, 40);
  gfx_text(7, y += 12, t, K_STEEL5);
  /* diagnostics */
  gfx_panel(164, 22, 154, 176, ACC_ORANGE);
  gfx_text(170, 26, "DIAGNOSTICS", K_ORANGE4);
  y = 38;
  for (i = g->scroll; i < e->ndiag && y < 180; ++i) {
    uint8_t dg = e->diag[i], sev = on_diag_severity[dg];
    uint8_t c = sev == 2 ? K_RED4 : sev == 1 ? K_GOLD4 : K_GREEN4;
    gfx_rect(169, y + 1, 4, 4, c);
    y += 9 * text_wrap(176, y, 138, on_diag_text(dg, 0), c, 2);
    y += 9 * text_wrap(176, y, 138, on_diag_text(dg, 1), K_STEEL5, 2) + 4;
  }
  if (e->ndiag > 1) text_r(312, 188, "U/D scroll", K_STEEL3);
}

/* ---- menus over the floor ---------------------------------------------- */
static void draw_pause(const Game *g) {
  static const char items[8][16] = {"RESUME", "INVENTORY", "BUILD CLUSTER", "CLUSTER REPORT", "HPC TIP", "SAVE GAME", "LEAVE EXPO", "QUIT TO TITLE"};
  int i;
  gfx_shade(0, 0, SCR_W, SCR_H);
  gfx_panel(90, 30, 140, 140, ACC_MAGENTA);
  text_cs(160, 38, "PAUSED", K_MAGENTA4);
  for (i = 0; i < 8; ++i) {
    int y = 56 + i * 13;
    if (i == g->cur) { gfx_rect(96, y - 3, 128, 12, K_NIGHT3); gfx_text(100, y, "\x03", K_GOLD4); }
    text_c(160, y, items[i], i == g->cur ? K_WHITE0 : K_STEEL6);
  }
  /* the retro shelf */
  gfx_panel(52, 172, 216, 26, ACC_WOOD);
  for (i = 0; i < RETRO_COUNT; ++i) {
    if (g->s.retro >> i & 1u) ui_retro((uint8_t)i, 56 + i * 26, 177, 1);
    else text_c(68 + i * 26, 181, "?", K_STEEL3);
  }
}

static void draw_confirm(const Game *g) {
  gfx_shade(0, 0, SCR_W, SCR_H);
  gfx_panel(50, 64, 220, 72, ACC_GOLD);
  text_cs(160, 74, g->confirm_kind == 0 ? "Leave the expo and travel on?" : "Quit to the title screen?", K_WHITE0);
  text_c(160, 88, g->confirm_kind == 0 ? "Your cluster rents out until the" : "Unsaved progress since the last", K_STEEL5);
  text_c(160, 98, g->confirm_kind == 0 ? "next list. Shops close behind you." : "city will be lost.", K_STEEL5);
  gfx_rect(100, 114, 50, 13, g->cur == 0 ? K_GREEN2 : K_NIGHT2);
  gfx_rect(170, 114, 50, 13, g->cur == 1 ? K_RED2 : K_NIGHT2);
  text_c(125, 117, "YES", K_WHITE0);
  text_c(195, 117, "NO", K_WHITE0);
}

static void draw_tip(const Game *g) {
  int i;
  gfx_shade(0, 0, SCR_W, SCR_H);
  gfx_panel(30, 40, 260, 110, ACC_BLUE);
  gfx_icon(IC_STAR, 38, 46, 0xFF);
  if (g->evil_f) {
    uint8_t f = g->evil_f;
    gfx_panel(30, 40, 260, 110, faction_badge[f]);
    gfx_text_sh(42, 48, on_faction_name[f], faction_col(f), K_INK0);
    gfx_text(42, 66, on_evil_pitch(f, 0), K_GOLD4);
    gfx_text_sh(42, 84, "HPC TRUTH", K_CYAN4, K_INK0);
    for (i = 1; i < 4; ++i) gfx_text(42, 84 + i * 12, on_evil_pitch(f, i), K_WHITE0);
    text_c(160, 136, "A: no thanks!", K_STEEL5);
    return;
  }
  gfx_text_sh(58, 50, "HPC TIP", K_GOLD4, K_INK0);
  for (i = 0; i < 4; ++i) gfx_text(42, 72 + i * 12, on_tip_line(g->tip, i), K_WHITE0);
  text_c(160, 136, "A: thanks!", K_STEEL5);
}

/* ---- title -------------------------------------------------------------- */
static void draw_rack(int x, int y, uint32_t t, int seed) {
  int r;
  gfx_rect(x, y, 30, 120, K_STEEL1);
  gfx_frame(x, y, 30, 120, K_INK0);
  gfx_rect(x + 2, y + 2, 26, 116, K_STEEL0);
  for (r = 0; r < 14; ++r) {
    int yy = y + 5 + r * 8;
    uint32_t h = (uint32_t)(r * 7 + seed) * 2654435761u + t / 6u * 97u;
    gfx_rect(x + 4, yy, 22, 6, K_STEEL2);
    gfx_rect(x + 4, yy, 22, 1, K_STEEL3);
    gfx_pixel(x + 6, yy + 3, (h >> 13) & 1 ? K_GREEN4 : K_GREEN1);
    gfx_pixel(x + 8, yy + 3, (h >> 17) & 1 ? K_CYAN4 : K_CYAN0);
    gfx_pixel(x + 10, yy + 3, ((h >> 21) & 7) == 0 ? K_ORANGE4 : K_STEEL1);
    gfx_rect(x + 14, yy + 2, 10, 2, K_STEEL1);
  }
}

static void draw_title(const Game *g) {
  uint32_t t = g->frame;
  int i, y;
  static const char items[5][14] = {"NEW HE-NERD", "CONTINUE", "MULTIPLAYER", "HOW TO PLAY", "CREDITS"};
  gfx_sky(0, 0, SCR_W, 120, 0, t);
  /* sun with scanlines */
  gfx_circle(160, 96, 40, K_DUSK5);
  for (y = 70; y < 140; y += 5) gfx_rect(110, y + (int)((t / 4u) % 5u), 100, 2, K_DUSK3);
  gfx_skyline(-1, 0, 120, SCR_W, t);
  /* perspective grid floor */
  gfx_rect(0, 120, SCR_W, 80, K_PURPLE0);
  for (i = 0; i < 9; ++i) {
    int yy = 120 + ((i * i * 3 + (int)(t % 12u) * (i + 1) / 4) % 80);
    gfx_rect(0, yy, SCR_W, 1, K_MAGENTA2);
  }
  for (i = -12; i <= 12; ++i) gfx_line(160 + i * 10, 120, 160 + i * 60, 200, K_MAGENTA1);
  gfx_rect(0, 120, SCR_W, 1, K_MAGENTA4);
  draw_rack(8, 70, t, 1);
  draw_rack(282, 70, t, 5);
  gfx_text_big(160 - gfx_text_big_w("OVERCLOCKING", 3) / 2, 18, "OVERCLOCKING", 3, K_CYAN4, K_CYAN2, K_INK0);
  gfx_text_big(160 - gfx_text_big_w("NERDS", 5) / 2, 44, "NERDS", 5, K_GOLD4, K_ORANGE3, K_INK0);
  text_cs(160, 84, "Scale the TOP500 with your own cluster", K_WHITE0);
  /* menu */
  gfx_shade(106, 118, 108, 68);
  for (i = 0; i < 5; ++i) {
    int yy = 121 + i * 13;
    uint8_t c = (i == 1 && !g->has_save) ? K_STEEL3 : i == g->cur ? K_WHITE0 : K_STEEL6;
    if (i == g->cur) { gfx_text(116, yy, "\x03", K_GOLD4); gfx_rect(124, yy + 8, 70, 1, K_GOLD3); }
    if (i == 0 && g->she) text_c(160, yy, "NEW SHE-NERD", c);
    else text_c(160, yy, items[i], c);
    if (i == 0 && g->cur == 0) { gfx_text(202, yy, "<>", K_GOLD3); }
  }
  {
    uint8_t pal[16];
    int flip, f = (int)((t / 8u) % 4u);
    /* the two nerds to choose from: the she-nerd left, the he-nerd right */
    gfx_char_pal(pal, CR_SKIN_A, CR_HAIR_B, CR_CL_GREEN, CR_CL_JEANS, ACC_GOLD);
    gfx_char(walk_frame(3, (uint16_t)(g->she ? 0 : f * 130), !g->she, &flip), 228, 150, 0, pal);
    gfx_char_pal(pal, CR_SKIN_B, CR_HAIR_R, CR_CL_GREEN, CR_CL_JEANS, ACC_GOLD);
    gfx_char((uint8_t)(walk_frame(2, (uint16_t)(g->she ? f * 130 + 130 : 0), g->she, &flip) + CH_FEM), 76, 150, 1, pal);
    gfx_rect(g->she ? 74 : 226, 176, 20, 1, K_GOLD4);
  }
  text_c(160, 190, "PRG32  2026  original game  MIT", K_MAGENTA3);
}

static void draw_help(const Game *g) {
  static const char help_pool[] =
  "HOW TO PLAY  1/6" "\0"
  "" "\0"
  "You are an HPC nerd, he or she (pick" "\0"
  "with LEFT/RIGHT on the title), 100K" "\0"
  "euros and a dream: a TOP500 cluster." "\0"
  "Visit 12 European capital expos, then" "\0"
  "the final list ceremony in Hamburg." "\0"
  "D-pad   walk the hall (it scrolls)" "\0"
  "A       shop / talk / throw knowledge" "\0"
  "B       AT-Field" "\0"
  "C inventory  D builder  START pause" "\0"
  "" "\0"
  "HOW TO PLAY  2/6" "\0"
  "" "\0"
  "Booths sell CPUs, boards, memory," "\0"
  "GPUs, AI chips, FPGAs, NICs, switches," "\0"
  "cooling, PSUs, racks and storage." "\0"
  "Prices move with the market and with" "\0"
  "demand. Flash sales flash on banners:" "\0"
  "follow the \x7f arrow before rivals buy." "\0"
  "Open-source booths give the software" "\0"
  "stack away: Linux, MPI, Slurm," "\0"
  "Lustre, OpenBLAS, HPL and more." "\0"
  "" "\0"
  "HOW TO PLAY  3/6" "\0"
  "" "\0"
  "In the builder pick parts from the" "\0"
  "bin and install them bottom-up:" "\0"
  "rack, power, board, cooling, CPU," "\0"
  "memory, accelerators, NIC, switch." "\0"
  "Then the OS and the software stack." "\0"
  "Check REPORT: it explains problems." "\0"
  "HPL Rmax ranks you on the TOP500," "\0"
  "GF/W on the Green500. A scheduler" "\0"
  "lets you rent nodes for money." "\0"
  "Upgrade at every expo!" "\0"
  "THE RIVALS  4/6" "\0"
  "" "\0"
  "HARDWARE EMPIRE (red) sells closed" "\0"
  "stacks and closes your open source." "\0"
  "THE CLOUD CO. (white) buys servers so" "\0"
  "nobody else can build on premises." "\0"
  "skAInet (black) keeps AI chips costly." "\0"
  "ACIDGREEN CORP. (green) owns the newest" "\0"
  "parts and sets their price." "\0"
  "Agents chase you and throw money" "\0"
  "temptations; each company has a booth." "\0"
  "All rivals are fictional." "\0"
  "FIGHT BACK  5/6" "\0"
  "" "\0"
  "A: throw knowledge and culture -" "\0"
  "books, scrolls, disks of code." "\0"
  "Agents who learn go open source." "\0"
  "Every expo has CEO bosses: teach them" "\0"
  "and win a grant and fair prices." "\0"
  "B: the AT-Field stops temptations." "\0"
  "PROF. and DR. academics help you:" "\0"
  "knowledge, experience, inspiration" "\0"
  "and strength. Walk up to them!" "\0"
  "More open source = stronger you." "\0"
  "SPIES  6/6" "\0"
  "" "\0"
  "Spies serve nobody: they hunt CEOs" "\0"
  "and nerds for industrial secrets." "\0"
  "A SPY in a trench coat snoops, while" "\0"
  "SWALLOWS (she-spies) and RAVENS (he-" "\0"
  "spies) set honey traps \x04 to charm" "\0"
  "out your notes (XP) or blueprints (\x7f)." "\0"
  "A secret leaked from a CEO weakens" "\0"
  "them. A: knowledge shoos a spy away" "\0"
  "(open science has no secrets);" "\0"
  "B: the AT-Field keeps them out.";
  int i, p = g->scroll > HELP_PAGES - 1 ? HELP_PAGES - 1 : g->scroll;
  gfx_fill(K_NIGHT0);
  gfx_panel(8, 8, 304, 184, p >= 3 ? (p == 3 ? ACC_RED : p == 4 ? ACC_ORANGE : ACC_MAGENTA) : ACC_CYAN);
  for (i = 0; i < 12; ++i)
    gfx_text(20, 18 + i * 13, on_str(help_pool, (unsigned)(p * 12 + i)), i == 0 ? (p == 3 ? K_RED4 : p == 4 ? K_ORANGE4 : p == 5 ? K_MAGENTA4 : K_CYAN4) : K_WHITE0);
  text_c(160, 178, "A: next   B: back", K_STEEL5);
}

static void draw_credits(const Game *g) {
  static const char credit_pool[] =
  "OVERCLOCKING NERDS" "\0"
  "" "\0"
  "An original game for the PRG32" "\0"
  "RISC-V educational console." "\0"
  "" "\0"
  "Concept: Raffaele Montella" "\0"
  "UniParthenope - HPSC Lab" "\0"
  "Code, pixel art, music: AI coding agent" "\0"
  "(Claude Code) under the project lead" "\0"
  "Brands and rival companies are" "\0"
  "fictional; any resemblance is random." "\0"
  "Software names: real open source." "\0"
  "TOP500/Green500 figures are modelled.";
  int i;
  gfx_sky(0, 0, SCR_W, SCR_H, 1, g->frame);
  for (i = 0; i < 13; ++i) text_cs(160, 16 + i * 13, on_str(credit_pool, (unsigned)i), i == 0 ? K_GOLD4 : K_WHITE0);
  text_c(160, 188, "A: back to the title", K_STEEL5);
}

/* ---- multiplayer ------------------------------------------------------- */
static void draw_standings(const Game *g, int x, int y, int w) {
  char t[40], u[16];
  int i;
  gfx_panel(x, y, w, 58, g->mp_mode == MP_TEAM ? ACC_TEAL : ACC_ORANGE);
  if (g->mp_mode == MP_TEAM) {
    for (i = 0; i < 2; ++i) {
      uint32_t r = mp_team_rmax(g, (uint8_t)i);
      uint16_t rank = hpc_top500_rank(g->s.city, r * 10u);
      on_strcpy(t, i ? "TEAM B " : "TEAM A ", 40);
      on_fmt_flops(u, r * 10u); on_strcat(t, u, 40);
      if (rank) { on_strcat(t, " #", 40); catu(t, rank, 40); }
      gfx_text(x + 6, y + 6 + i * 11, t, i ? K_CYAN4 : K_RED4);
    }
    text_c(x + w / 2, y + 30, "federated Rmax, TOP500 rank", K_STEEL5);
  } else {
    on_strcpy(t, "VERSUS: you are #", 40); catu(t, mp_place(g), 40);
    on_strcat(t, " of ", 40); catu(t, mp_count(g), 40);
    gfx_text(x + 6, y + 6, t, K_ORANGE4);
    text_c(x + w / 2, y + 20, "ranked by Rmax", K_STEEL5);
  }
  on_strcpy(t, g->mp_status == 2 ? "ONLINE  " : g->mp_status == 1 ? "CONNECTING  " : "NO SERVER  ", 40);
  catu(t, mp_count(g), 40); on_strcat(t, " players", 40);
  text_c(x + w / 2, y + 44, t, g->mp_status == 2 ? K_GREEN4 : K_STEEL5);
}

static void draw_lobby(const Game *g) {
  char t[40], nm[8];
  int i, row = 0;
  uint8_t rows = g->mp_mode == MP_TEAM ? 3 : 2;
  gfx_sky(0, 0, SCR_W, SCR_H, 1, g->frame);
  gfx_text_big(160 - gfx_text_big_w("MULTIPLAYER", 2) / 2, 8, "MULTIPLAYER", 2, K_CYAN4, K_CYAN2, K_INK0);
  gfx_panel(20, 30, 280, 64, ACC_CYAN);
  for (row = 0; row < rows; ++row) {
    int y = 38 + row * 16;
    if (row == g->cur) { gfx_rect(26, y - 3, 268, 13, K_NIGHT3); gfx_text(30, y, "\x03", K_GOLD4); }
    if (row == 0) {
      gfx_text(40, y, "MODE", K_STEEL6);
      text_r(286, y, g->mp_mode == MP_TEAM ? "< TEAMS >" : "< VERSUS >", K_WHITE0);
    } else if (row == 1 && rows == 3) {
      gfx_text(40, y, "TEAM", K_STEEL6);
      text_r(286, y, g->mp_team ? "< B - BLUE >" : "< A - RED >", g->mp_team ? K_CYAN4 : K_RED4);
    } else text_c(160, y, "START THE TOUR", K_GOLD4);
  }
  text_c(160, 98, g->mp_mode == MP_TEAM ? "Teams add up their Rmax; meet teammates" : "Everyone for themself: the best Rmax wins;",
         K_STEEL6);
  text_c(160, 108, g->mp_mode == MP_TEAM ? "in the halls for TEAM SPIRIT." : "throw knowledge to stun opponents.", K_STEEL6);
  /* the room */
  gfx_panel(20, 120, 280, 62, ACC_NIGHT);
  on_strcpy(t, g->mp_status == 2 ? "ONLINE as " : g->mp_status == 1 ? "Connecting to the server..." :
               "No multiplayer service here", 40);
  if (g->mp_status == 2) { mp_name(nm, g->mp_id); on_strcat(t, nm, 40); }
  gfx_text(28, 126, t, g->mp_status == 2 ? K_GREEN4 : K_STEEL5);
  for (i = 0, row = 0; i < MP_PEERS && row < 4; ++i) {
    const MpPeer *p = &g->peer[i];
    if (!p->id) continue;
    mp_name(nm, p->id);
    on_strcpy(t, nm, 40);
    if (g->mp_mode == MP_TEAM) on_strcat(t, p->team ? "  TEAM B" : "  TEAM A", 40);
    on_strcat(t, "  ", 40); on_strcat(t, on_cities[p->city < CITY_COUNT ? p->city : 0].name, 40);
    gfx_text(28 + (row & 1) * 136, 140 + (row >> 1) * 11, t, g->mp_mode == MP_TEAM ? (p->team ? K_CYAN4 : K_RED4) : K_ORANGE4);
    row++;
  }
  if (!row) gfx_text(28, 140, "Nobody else yet: start and they join", K_STEEL5);
  text_c(160, 188, "A: choose / start   B: back", K_STEEL5);
}

/* ---- city intro ------------------------------------------------------- */
static void draw_intro(const Game *g) {
  const City *c = &on_cities[g->s.city];
  char t[48], u[24];
  gfx_sky(0, 0, SCR_W, 150, 0, g->frame);
  gfx_skyline(c->sky, 0, 150, SCR_W, g->frame);
  gfx_rect(0, 150, SCR_W, 50, K_NIGHT0);
  gfx_dither(0, 150, SCR_W, 2, K_NIGHT2);
  gfx_shade(20, 8, 280, 40);
  gfx_text_big(160 - gfx_text_big_w(c->expo, 2) / 2, 12, c->expo, 2, K_WHITE0, K_GOLD4, K_INK0);
  on_strcpy(t, month_name[c->month], 48); on_strcat(t, " ", 48); catu(t, c->year, 48);
  on_strcat(t, "  -  EXPO ", 48); catu(t, (uint32_t)g->s.city + 1u, 48); on_strcat(t, " OF 13", 48);
  text_cs(160, 34, t, K_CYAN4);
  on_strcpy(t, "Budget ", 48); money_text(u, g->s.money); on_strcat(t, u, 48);
  text_cs(160, 158, t, K_GREEN4);
  on_strcpy(t, "TOP500 #500 this list: ", 48); on_fmt_flops(u, hpc_top500_ctf(g->s.city, 500)); on_strcat(t, u, 48);
  text_cs(160, 170, t, K_STEEL6);
  {
    int k, n = 0;
    t[0] = 0;
    for (k = 0; k < g->nnpc; ++k)
      if (g->npc[k].boss) {
        if (n) on_strcat(t, " + ", 48);
        on_strcat(t, faction_tag[g->npc[k].rival], 48);
        n++;
      }
    if (n) {
      on_strcpy(u, n == 1 ? "CEO BOSS: " : "CEO BOSSES: ", 24);
      if (g->s.city == 12) { on_strcpy(t, "ALL FOUR RIVAL CEOs!", 48); u[0] = 0; }
      on_strcat(u, "", 24);
      text_cs(160, 182, u[0] ? u : t, (g->frame >> 3) & 1 ? K_RED4 : K_GOLD4);
      if (u[0]) text_cs(160, 191, t, K_WHITE0);
    }
    if (!n) {
      if (g->s.city == 12) text_cs(160, 182, "Final list! Make it count.", K_GOLD4);
      else if ((g->mode_t >> 4) & 1) text_cs(160, 184, "Press A to enter the hall", K_WHITE0);
    }
  }
}

/* ---- travel ------------------------------------------------------------ */
static void draw_travel(const Game *g) {
  const City *c = &on_cities[g->s.city];
  char t[40], u[24];
  int i, x0, y0, x1, y1, y;
  int last = g->s.city + 1 < CITY_COUNT ? g->s.city + 1 : g->s.city;
  gfx_fill(K_NIGHT0);
  gfx_europe(2, 2, K_CGREEN1, K_CGREEN3, K_NIGHT1, K_NIGHT2);
  for (i = 0; i < CITY_COUNT - 1; ++i) {
    gfx_europe_city(i, &x0, &y0); gfx_europe_city(i + 1, &x1, &y1);
    if (i < g->s.city) gfx_line(2 + x0, 2 + y0, 2 + x1, 2 + y1, K_GOLD2);
  }
  for (i = 0; i < CITY_COUNT; ++i) {
    gfx_europe_city(i, &x0, &y0);
    gfx_circle(2 + x0, 2 + y0, i == CITY_COUNT - 1 ? 3 : 2, i <= g->s.city ? K_GOLD4 : i == CITY_COUNT - 1 ? K_RED3 : K_STEEL4);
  }
  /* plane from here to the next city */
  gfx_europe_city(g->s.city, &x0, &y0);
  gfx_europe_city(last, &x1, &y1);
  {
    int p = g->mode_t > 90 ? 90 : (int)g->mode_t;
    int px = 2 + x0 + (x1 - x0) * p / 90, py = 2 + y0 + (y1 - y0) * p / 90 - (p * (90 - p)) / 200;
    for (i = 0; i <= p; i += 6) gfx_pixel(2 + x0 + (x1 - x0) * i / 90, 2 + y0 + (y1 - y0) * i / 90 - (i * (90 - i)) / 200, K_WHITE0);
    gfx_rect(px - 3, py, 7, 2, K_WHITE0); gfx_rect(px, py - 2, 2, 6, K_WHITE0);
  }
  text_cs(90, 186, on_cities[last].name, K_GOLD4);
  if (g->mp_mode) draw_standings(g, 4, 118, 174);
  /* report */
  gfx_panel(182, 4, 136, 192, ACC_GOLD);
  on_strcpy(t, "TOP500 ", 40); on_strcat(t, month_name[c->month], 40); on_strcat(t, " ", 40); catu(t, c->year, 40);
  text_c(250, 10, t, K_GOLD4);
  y = 24;
  if (g->s.last_top) {
    on_strcpy(t, "#", 40); catu(t, g->s.last_top, 40);
    gfx_text_big(250 - gfx_text_big_w(t, 3) / 2, y, t, 3, K_WHITE0, K_CYAN3, K_INK0);
  } else {
    text_c(250, y + 4, "not on the list", K_RED4);
    text_c(250, y + 14, g->ev.rmax_ctf && !g->ev.can_submit ? "(install HPL!)" : "(Rmax too low)", K_STEEL5);
  }
  y += 30;
  on_strcpy(t, "Rmax ", 40); on_fmt_flops(u, g->s.hist_rmax[g->s.city]); on_strcat(t, u, 40);
  text_c(250, y, t, K_CYAN4);
  on_strcpy(t, "#500 at ", 40); on_fmt_flops(u, hpc_top500_ctf(g->s.city, 500)); on_strcat(t, u, 40);
  text_c(250, y += 11, t, K_STEEL5);
  on_strcpy(t, "GREEN500 ", 40);
  if (g->s.last_green) { on_strcat(t, "#", 40); catu(t, g->s.last_green, 40); } else on_strcat(t, "--", 40);
  text_c(250, y += 13, t, K_GREEN4);
  gfx_rect(188, y += 13, 124, 1, K_GOLD2);
  if (g->s.city + 1 < CITY_COUNT) {
    text_c(250, y += 5, "HALF-YEAR OF RENTING", K_GOLD4);
    on_fmt_money(u, (int32_t)g->travel_income); t[0] = '+'; on_strcpy(t + 1, u, 39);
    gfx_text(190, y += 13, "Rent", K_STEEL6); text_r(312, y, t, K_GREEN4);
    on_fmt_money(u, (int32_t)g->travel_cost); t[0] = '-'; on_strcpy(t + 1, u, 39);
    gfx_text(190, y += 11, "Power", K_STEEL6); text_r(312, y, t, K_RED4);
    money_text(t, g->s.money);
    gfx_text(190, y += 13, "Budget", K_STEEL6); text_r(312, y, t, K_WHITE0);
  } else {
    text_c(250, y += 8, "Next stop:", K_STEEL6);
    text_c(250, y += 11, "the final ceremony", K_GOLD4);
  }
  on_strcpy(t, "Best TOP500 ", 40);
  if (g->s.best_top) { on_strcat(t, "#", 40); catu(t, g->s.best_top, 40); } else on_strcat(t, "--", 40);
  text_c(250, 166, t, K_CYAN3);
  if (g->mode_t > 60 && ((g->mode_t >> 4) & 1)) text_c(250, 182, "A: CONTINUE", K_WHITE0);
}

/* ---- finale -------------------------------------------------------------- */
static void draw_finale(const Game *g) {
  char t[40], u[24];
  int i, shown;
  uint16_t r = g->s.last_top;
  gfx_sky(0, 0, SCR_W, 130, 1, g->frame);
  gfx_skyline(12, 0, 130, SCR_W, g->frame);
  gfx_rect(0, 130, SCR_W, 70, K_NIGHT0);
  /* stage */
  gfx_rect(40, 150, 240, 50, K_NIGHT1);
  gfx_rect(40, 150, 240, 2, K_MAGENTA3);
  gfx_panel(70, 22, 180, 104, ACC_CYAN);
  text_c(160, 28, "TOP500  JUNE 2033", K_CYAN4);
  text_c(160, 38, "HAMBURG", K_STEEL6);
  if (g->mode_t < 40) {
    text_c(160, 70, "And the ranking is...", K_WHITE0);
  } else if (r) {
    uint32_t p = g->reveal > 1000 ? 1000u : g->reveal;
    shown = (int)(500 - on_muldiv(500u - r, p, 1000u));
    on_strcpy(t, "#", 40); catu(t, (uint32_t)shown, 40);
    gfx_text_big(160 - gfx_text_big_w(t, 4) / 2, 52, t, 4, K_GOLD4, K_ORANGE3, K_INK0);
    if (p >= 1000u) {
      const char *title = r == 1 ? "EXASCALE LEGEND" : r <= 10 ? "TOP-10 TITAN" : r <= 100 ? "CENTURY CLUSTER" : "ON THE LIST!";
      text_cs(160, 88, title, K_WHITE0);
      on_strcpy(t, "GREEN500 ", 40);
      if (g->s.last_green) { on_strcat(t, "#", 40); catu(t, g->s.last_green, 40); } else on_strcat(t, "--", 40);
      text_c(160, 100, t, K_GREEN4);
    }
  } else {
    text_cs(160, 62, "Not on the list...", K_RED4);
    text_c(160, 78, "Rmax below the #500 system.", K_STEEL6);
    text_c(160, 90, "Next year, nerd. Next year.", K_STEEL6);
  }
  on_strcpy(t, "Best rank ", 40);
  if (g->s.best_top) { on_strcat(t, "#", 40); catu(t, g->s.best_top, 40); } else on_strcat(t, "--", 40);
  on_strcat(t, "   Score ", 40); catu(t, game_score(g), 40);
  text_cs(160, 112, t, K_STEEL7);
  /* the nerd on stage, and confetti */
  {
    uint8_t pal[16];
    gfx_char_pal(pal, g->s.player_skin, g->s.player_hair, g->s.player_shirt, CR_CL_JEANS, ACC_GOLD);
    gfx_char((uint8_t)(CH_DOWN0 + (g->s.player_she ? CH_FEM : 0)), 152, 128, 0, pal);
  }
  if (r && g->reveal >= 1000) {
    for (i = 0; i < 60; ++i) {
      uint32_t h = (uint32_t)i * 2654435761u;
      int cx = (int)(h % 320u), cy = (int)((h >> 9) % 200u + g->mode_t * (1 + (h >> 20) % 3u)) % 200;
      gfx_rect(cx, cy, 2, 2, (uint8_t)(i % 4 == 0 ? K_GOLD4 : i % 4 == 1 ? K_MAGENTA4 : i % 4 == 2 ? K_CYAN4 : K_GREEN4));
    }
  }
  money_text(u, g->s.money);
  on_strcpy(t, "Final budget ", 40); on_strcat(t, u, 40);
  if (g->mp_mode && g->reveal >= 1000) draw_standings(g, 4, 138, 150);
  else text_cs(160, 182, t, K_GREEN4);
  if (g->mode_t > 320 && ((g->mode_t >> 4) & 1)) text_c(160, 192, "A: credits", K_WHITE0);
}

static void draw_gameover(const Game *g) {
  char t[32];
  gfx_fill(K_INK0);
  gfx_text_big(160 - gfx_text_big_w("BANKRUPT", 4) / 2, 50, "BANKRUPT", 4, K_RED4, K_RED2, K_NIGHT2);
  text_c(160, 100, "The power bills ate the startup.", K_WHITE0);
  text_c(160, 112, "Tip: a scheduler and HPL first,", K_STEEL6);
  text_c(160, 122, "then grow with the rent income.", K_STEEL6);
  on_fmt_money(t, g->s.money);
  text_c(160, 140, t, K_RED3);
  text_c(160, 170, "A: title", K_STEEL5);
}

void ui_draw(Game *g) {
  switch (g->mode) {
    case MODE_TITLE: draw_title(g); break;
    case MODE_LOBBY: draw_lobby(g); break;
    case MODE_HELP: draw_help(g); break;
    case MODE_CREDITS: draw_credits(g); break;
    case MODE_INTRO: draw_intro(g); break;
    case MODE_EXPO: draw_expo(g); break;
    case MODE_SHOP: draw_expo(g); draw_shop(g); break;
    case MODE_PAUSE: draw_expo(g); draw_pause(g); break;
    case MODE_CONFIRM: draw_expo(g); draw_confirm(g); break;
    case MODE_TIP: draw_expo(g); draw_tip(g); break;
    case MODE_INVENTORY: draw_inventory(g); break;
    case MODE_BUILD: if (g->tab == 2) draw_report(g); else draw_build(g); break;
    case MODE_TRAVEL: draw_travel(g); break;
    case MODE_FINALE: draw_finale(g); break;
    case MODE_GAMEOVER: draw_gameover(g); break;
    default: gfx_fill(K_INK0); break;
  }
  draw_toast(g);
}

void game_render_strip(Game *g, int strip) {
  gfx_begin_strip(strip);
  ui_draw(g);
}
