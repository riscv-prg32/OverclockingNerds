/* PRG32 portable cartridge bridge (ABI 1.16): entry points onerd_init,
 * onerd_update and onerd_draw.
 *
 * Rendering: the game draws the 320x200 screen in five strips of 320x40
 * 8-bit pixels (src/gfx.c). Each strip is hashed row by row; only the rows
 * that changed since the last frame go to the firmware, as one 8-bit indexed
 * sprite covering the changed band.
 *
 * Colours: the game uses palette cells 16..154 (src/gen/assets.h). Three
 * kinds of display exist (the probe below tells them apart):
 *   RGB      true-colour displays (host apps): sprites carry true colours;
 *   CUBE     the ILI9341 indexed framebuffer (ESP32-C6, QEMU): a colour lands
 *            in a cell of the 6x6x6 cube by formula, so each game colour is
 *            drawn with a key colour of its own cell (gfx_key565) and the
 *            cell is redefined with the true colour;
 *   NEAREST  an indexed framebuffer with a nearest-colour lookup: the same
 *            cells are redefined and the true colour finds them.
 * Cells 0..7 (the firmware's named colours) are never touched.
 *
 * Optional services are checked in the ABI table: saves, MOD music, audio
 * buses, typed keys and the mouse. Without them the game still runs. */
#include "prg32.h"
#include "prg32_audio.h"
#include "on.h"
#include "gen/assets.h"
#include "gen/music.h"

#ifdef ON_BRIDGE_HOST
uint32_t on_host_features(void);
#define host_features() on_host_features()
#else
extern const prg32_abi_table_t *__prg32_abi;
static uint32_t host_features(void) { return __prg32_abi ? __prg32_abi->provided_features : 0u; }
#endif

/* GCC lowers struct copies and clears to memcpy/memset calls; a portable
 * cartridge has no C library to link them from. */
void *memcpy(void *d, const void *s, size_t n);
void *memcpy(void *d, const void *s, size_t n) {
  unsigned char *a = (unsigned char *)d;
  const unsigned char *b = (const unsigned char *)s;
  while (n--) *a++ = *b++;
  return d;
}

#define DISPLAY_RGB 0
#define DISPLAY_CUBE 1
#define DISPLAY_NEAREST 2
#define SAVE_SLOT 0u
#define SCORE_GAME "overclocking-nerds"

static Game game;
static OnSfx sfx;
static uint16_t pal_draw[256];
static uint16_t row_hash[SCR_H];   /* 16 bits of each row's FNV hash */
static uint8_t display, need_full, mus_now, duck_now;
static uint32_t last_ms, feats;
/* the display probe borrows the strip buffer (it runs once, before drawing) */
#define snap ((uint16_t *)(void *)on_strip)
static prg32_indexed_sprite_t spr;
static char band_top[64], band_bottom[64];
static uint8_t save_retry;

static void bridge_memset(void *p, int v, size_t n) {
  unsigned char *q = (unsigned char *)p;
  while (n--) *q++ = (unsigned char)v;
}

/* ---- display ----------------------------------------------------------- */
static int detect_display(void) {
  const uint16_t probe = 0x2967; /* a colour in no default palette */
  uint8_t cell = 16 + 20;        /* a game cell; its key is not `probe` */
  uint16_t key = gfx_key565(cell);
  uint16_t before = prg32_palette_get(cell);
  int kind = DISPLAY_RGB, row;
  prg32_palette_set(cell, probe);
  for (row = 0; row <= 20; row += 20) { /* LCD row 20 is game row 0 on the firmware */
    prg32_gfx_pixel(0, row, probe);
    prg32_gfx_pixel(1, row, key);
  }
  prg32_palette_set(cell, 0xffff);
  if (prg32_gfx_snapshot_row_rgb565(20, snap, SCR_W) >= 2) {
    if (snap[0] == 0xffff) kind = DISPLAY_NEAREST;
    else if (snap[1] == 0xffff) kind = DISPLAY_CUBE;
  }
  prg32_palette_set(cell, before);
  return kind;
}

static void palette_init(void) {
  int i;
  display = (uint8_t)detect_display();
  for (i = 0; i < 256; ++i) pal_draw[i] = 0;
  for (i = 16; i < 16 + ON_PAL_USED; ++i) {
    pal_draw[i] = display == DISPLAY_CUBE ? gfx_key565((uint8_t)i) : on_palette565[i];
    if (display != DISPLAY_RGB) prg32_palette_set((uint8_t)i, on_palette565[i]);
  }
}

static uint32_t hash_row(const uint8_t *p) {
  uint32_t h = 2166136261u;
  const uint32_t *w = (const uint32_t *)(const void *)p;
  int i;
  for (i = 0; i < SCR_W / 4; ++i) h = (h ^ w[i]) * 16777619u;
  return h;
}

static void present_strip(int s) {
  int y0 = s * STRIP_H, r, first = -1, last = -1;
  for (r = 0; r < STRIP_H; ++r) {
    uint32_t h = hash_row(on_strip + r * SCR_W);
    if (need_full || (uint16_t)(h ^ h >> 16) != row_hash[y0 + r]) {
      row_hash[y0 + r] = (uint16_t)(h ^ h >> 16);
      if (first < 0) first = r;
      last = r;
    }
  }
  if (first < 0) return;
  spr.pixels = on_strip + first * SCR_W;
  spr.palette = pal_draw;
  spr.width = SCR_W;
  spr.height = (uint16_t)(last - first + 1);
  spr.frame_count = 1;
  spr.palette_count = 256;
  spr.bits_per_pixel = PRG32_SPRITE_BPP_8;
  spr.transparent_index = -1;
  prg32_sprite_draw_indexed(0, y0 + first, &spr, 0);
}

/* ---- bands ---------------------------------------------------------------- */
/* The band font has no euro sign: write "EUR". */
static void band_copy(char *d, const char *s, int cap) {
  int n = 0;
  while (*s && n < cap - 4) {
    if ((unsigned char)*s == 0x7f) { d[n++] = 'E'; d[n++] = 'U'; d[n++] = 'R'; s++; }
    else d[n++] = *s++;
  }
  d[n] = 0;
}

static int str_eq(const char *a, const char *b) {
  while (*a && *a == *b) { a++; b++; }
  return *a == *b;
}

static void update_bands(void) {
  char top[64], bottom[64], t2[64], b2[64];
  game_status(&game, t2, b2, 60);
  band_copy(top, t2, 64);
  band_copy(bottom, b2, 64);
  if (!str_eq(top, band_top)) { on_strcpy(band_top, top, 64); prg32_band_set_text(PRG32_BAND_TOP, band_top); }
  if (!str_eq(bottom, band_bottom)) { on_strcpy(band_bottom, bottom, 64); prg32_band_set_text(PRG32_BAND_BOTTOM, band_bottom); }
}

/* ---- audio ---------------------------------------------------------------- */
/* SFX instruments are the AUD0 block's instruments 0..3 (audio/audio.json).
 * The mixer applies a note's volume twice: double the sequencer volumes. */
static void sfx_note(void *ctx, const OnNote *n) {
  uint32_t v;
  (void)ctx;
  if (!(feats & PRG32_FEATURE_AUDIO)) return;
  if (!n->on) { prg32_audio_note_off(n->channel); return; }
  v = (uint32_t)n->volume * 2u;
  if (v > 255u) v = 255u;
  prg32_audio_note_on_pan(n->channel, n->instrument, n->note, (uint8_t)v, n->pan);
}

static void music_update(void) {
  uint8_t want = game.music;
  if (!(feats & PRG32_FEATURE_AUDIO_MOD)) return;
  if (want != mus_now) {
    mus_now = want;
    prg32_audio_mod_stop();
    if (want >= MUS_TITLE && want <= MUS_FINALE) {
      /* one module holds the three songs: write this song's order list */
      const uint8_t *o = on_mod_orders[want - MUS_TITLE];
      int i;
      on_mod[950] = o[0];
      on_mod[951] = 0;
      for (i = 0; i < 128; ++i) on_mod[952 + i] = i < o[0] ? o[1 + i] : 0;
      on_mod[952 + 127] = ON_MOD_TOP_PATTERN;
      prg32_audio_mod_play(on_mod, ON_MOD_SIZE, PRG32_AUDIO_MOD_LOOP);
    }
  }
  if ((feats & PRG32_FEATURE_AUDIO_BUSES) && game.music_duck != duck_now) {
    duck_now = game.music_duck;
    prg32_audio_set_bus_volume(PRG32_AUDIO_BUS_MUSIC, duck_now ? 120 : 255);
  }
}

/* ---- saves and scores ---------------------------------------------------- */
static void save_service(void) {
  if (!(feats & PRG32_FEATURE_SAVES)) { game.want_save = 0; game.want_load = 0; return; }
  if (game.want_load) {
    static SaveData sd;
    game.want_load = 0;
    if (prg32_save_read(SAVE_SLOT, &sd, sizeof(sd)) == (int)sizeof(sd) && game_load(&game, &sd)) {
      game_message(&game, "Welcome back, nerd!", K_GREEN4);
    } else {
      game.has_save = 0;
      game_message(&game, "No saved game found.", K_RED4);
    }
  }
  if (game.want_save) {
    int r;
    if (save_retry) { save_retry--; return; }
    r = prg32_save_write(SAVE_SLOT, SAVE_VERSION, &game.s, sizeof(game.s));
    if (r == PRG32_SAVE_ERR_BUSY) { save_retry = 30; return; }
    game.want_save = 0;
    if (r < 0) game_message(&game, "Save failed.", K_RED4);
    else game.has_save = 1;
  }
}

/* ---- input ---------------------------------------------------------------- */
static uint32_t buttons(void) {
  uint32_t p = prg32_input_read(), a = 0;
  if (p & PRG32_BTN_LEFT) a |= IN_LEFT;
  if (p & PRG32_BTN_RIGHT) a |= IN_RIGHT;
  if (p & PRG32_BTN_UP) a |= IN_UP;
  if (p & PRG32_BTN_DOWN) a |= IN_DOWN;
  if (p & PRG32_BTN_A) a |= IN_A;
  if (p & PRG32_BTN_B) a |= IN_B;
  if (p & (PRG32_BTN_START | PRG32_BTN_SELECT)) a |= IN_START; /* QEMU: Enter is SELECT */
  if (p & PRG32_BTN_C) a |= IN_C;
  if (p & PRG32_BTN_D) a |= IN_D;
  if (p & PRG32_BTN_L) a |= IN_L;
  if (p & PRG32_BTN_R) a |= IN_R;
  return a;
}

static void pointer_input(void) {
  if (feats & PRG32_FEATURE_READ_KEY) {
    uint16_t k = prg32_read_key();
    if (k) game.key = k;
  }
  if (feats & PRG32_FEATURE_READ_MOUSE) {
    prg32_mouse_t m;
    if (prg32_read_mouse(&m)) {
      int x = game.mouse_x + m.dx, y = game.mouse_y + m.dy;
      if (!game.mouse_on) { x = SCR_W / 2; y = SCR_H / 2; }
      game.mouse_x = (int16_t)(x < 0 ? 0 : x >= SCR_W ? SCR_W - 1 : x);
      game.mouse_y = (int16_t)(y < 0 ? 0 : y >= SCR_H ? SCR_H - 1 : y);
      game.mouse_btn = m.buttons;
      game.mouse_on = 1;
    } else {
      game.mouse_on = 0;
      game.mouse_btn = 0;
    }
  }
}

/* ---- entry points --------------------------------------------------------- */
void onerd_init(void) {
  feats = host_features();
  bridge_memset(row_hash, 0, sizeof(row_hash));
  gfx_init();
  game_init(&game, prg32_ticks_ms() ^ 0x5EED1234u);
  sfx_init(&sfx);
  palette_init();
  if ((feats & PRG32_FEATURE_SAVES) && prg32_save_exists(SAVE_SLOT)) game.has_save = 1;
  prg32_band_set_mode(PRG32_BAND_TOP, PRG32_BAND_MODE_CUSTOM);
  prg32_band_set_mode(PRG32_BAND_BOTTOM, PRG32_BAND_MODE_CUSTOM);
  prg32_band_set_colors(PRG32_BAND_TOP, 0xFFE0, 0x0000);
  prg32_band_set_colors(PRG32_BAND_BOTTOM, 0x07FF, 0x0000);
  band_top[0] = band_bottom[0] = 0;
  mus_now = MUS_NONE;
  duck_now = 0;
  need_full = 1;
  last_ms = prg32_ticks_ms();
  update_bands();
}

/* Multiplayer: join the room of the chosen mode, publish our state and feed
   the peers to the game (see mp.c for the encoding). */
static uint8_t mp_joined, mp_inited;
static void mp_service(void) {
  uint8_t want = game.mp_want ? game.mp_mode : MP_SOLO;
  int i, count;
  int16_t x, y;
  uint16_t sprite, flags;
  uint8_t input;
  if (!(feats & PRG32_FEATURE_MULTIPLAYER)) { game.mp_status = want ? 3 : 0; return; }
  if (want != mp_joined) {
    if (mp_joined) prg32_multiplayer_leave();
    mp_joined = MP_SOLO;
    on_memset(game.peer, 0, sizeof(game.peer));
    game.mp_id = 0;
    if (want) {
      if (!mp_inited) { prg32_multiplayer_init(); mp_inited = 1; }
      if (prg32_multiplayer_available() &&
          prg32_multiplayer_join(want == MP_TEAM ? "overclocking-nerds-teams" : "overclocking-nerds-versus",
                                 PRG32_MP_FLAG_ENABLE) == 0)
        mp_joined = want;
    }
  }
  if (!mp_joined) { game.mp_status = want ? 3 : 0; return; }
  prg32_multiplayer_tick();
  game.mp_id = prg32_multiplayer_local_player_id();
  game.mp_status = game.mp_id ? 2 : 1;
  mp_frame(&game);
  count = prg32_multiplayer_get_peer_count();
  for (i = 0; i < count; ++i) {
    prg32_player_state_t st;
    if (prg32_multiplayer_get_peer(i, &st) != 0 || st.player_id == 0) continue;
    mp_feed(&game, st.player_id, st.x, st.y, st.sprite, st.flags, (uint8_t)(st.input & 0x7Fu));
  }
  mp_local(&game, &x, &y, &sprite, &flags, &input);
  prg32_multiplayer_set_input(input);
  prg32_multiplayer_set_local_state(x, y, sprite, flags);
}

void onerd_update(void) {
  uint32_t now = prg32_ticks_ms(), dt = now - last_ms;
  uint8_t i;
  last_ms = now;
  pointer_input();
  mp_service();
  game_step(&game, buttons(), dt);
  for (i = 0; i < game.nsfx; ++i) sfx_start(&sfx, game.sfx[i]);
  sfx_frame(&sfx, sfx_note, 0);
  music_update();
  save_service();
  if (game.want_score) {
    game.want_score = 0;
    prg32_score_submit_current_player(SCORE_GAME, game_score(&game));
  }
  update_bands();
}

void onerd_draw(void) {
  int s;
  for (s = 0; s < STRIP_COUNT; ++s) {
    game_render_strip(&game, s);
    present_strip(s);
  }
  need_full = 0;
}
