/* Overclocking Nerds - shared declarations.
 *
 * Portable C99 engine: no libc, no floating point, no 64-bit division, no
 * pointers in static data (portable PRG32 cartridges carry no relocations).
 * The same sources build the PRG32 cartridge (src/cartridge_all.c) and the
 * host tests and screenshot tools (tools/). */
#ifndef ON_H
#define ON_H
#include <stdint.h>
#include <stddef.h>

/* ---- screen and strips -------------------------------------------------- */
#define SCR_W 320
#define SCR_H 200
#define STRIP_H 40
#define STRIP_COUNT (SCR_H / STRIP_H)

/* ---- input bits (the bridge maps PRG32 buttons onto these) -------------- */
#define IN_LEFT 0x001u
#define IN_RIGHT 0x002u
#define IN_UP 0x004u
#define IN_DOWN 0x008u
#define IN_A 0x010u
#define IN_B 0x020u
#define IN_START 0x040u
#define IN_C 0x080u
#define IN_D 0x100u
#define IN_L 0x200u
#define IN_R 0x400u

/* ---- item categories ---------------------------------------------------- */
enum {
  CAT_RACK, CAT_PSU, CAT_COOL, CAT_BOARD, CAT_CPU, CAT_RAM, CAT_GPU, CAT_NPU,
  CAT_FPGA, CAT_NIC, CAT_SWITCH, CAT_STORAGE,
  CAT_SW, /* software (layer in Item.kind) */
  CAT_COUNT
};
/* hardware build slots, bottom to top */
enum {
  SL_RACK, SL_PSU, SL_BOARD, SL_COOL, SL_CPU, SL_RAM, SL_ACCEL, SL_NIC,
  SL_SWITCH, SL_STORAGE, SL_COUNT
};
/* software layers, bottom to top */
enum {
  LY_OS, LY_PROV, LY_RUNTIME, LY_FABRIC, LY_MPI, LY_FS, LY_SCHED, LY_BLAS,
  LY_SCILIB, LY_BENCH, LY_ENV, LY_COUNT
};
/* kinds */
enum { SOCK_QX4 = 1, SOCK_QX5, SOCK_QX6, SOCK_NA1, SOCK_NA2, SOCK_RV1, SOCK_RV2 };
enum { RAM_DDR4 = 1, RAM_DDR5 };
enum { FAB_ETH = 1, FAB_IB };
enum { API_HIP = 1, API_SYCL, API_XLA, API_OCL };
enum { COOL_AIR = 1, COOL_DLC, COOL_IMM };
/* software special codes (Item.d) */
enum {
  SWX_NONE, SWX_ROCM, SWX_L0, SWX_XLA, SWX_POCL, SWX_UCX, SWX_OFI, SWX_OMPI,
  SWX_MPICH, SWX_MVAPICH, SWX_LUSTRE, SWX_BEEGFS, SWX_CEPH, SWX_DAOS,
  SWX_SLURM, SWX_PBS, SWX_FLUX, SWX_CONDOR, SWX_OPENBLAS, SWX_BLIS,
  SWX_REFBLAS, SWX_HPL, SWX_HPCG, SWX_APPTAINER
};

typedef struct {
  char name[20];
  uint8_t cat, brand, gen, kind;
  uint32_t price;   /* euros at market index 1.0 */
  uint16_t a, b, c, d;
  uint16_t watts;
} Item;

typedef struct {
  char name[11];
  uint8_t accent;   /* ACC_* ramp */
  uint8_t kind;     /* BRAND_HW, BRAND_SW, ... */
} Brand;
enum { BRAND_HW, BRAND_SW, BRAND_COFFEE, BRAND_INFO, BRAND_EVIL };

typedef struct {
  char name[11];
  char expo[18];
  uint8_t carpet;   /* ACC_* for the carpet */
  uint8_t sky;      /* skyline style */
  uint8_t month;    /* 6 = June, 11 = November */
  uint16_t year;
} City;

#define CITY_COUNT 13
#define ITEM_MAX 112
#define BRAND_COUNT 28
#define BRAND_EVIL0 24   /* the four rival companies' booths: 24 + faction - 1 */
#define NOITEM 0xFFu

extern const Item on_items[];
extern const uint8_t on_item_count;
extern const Brand on_brands[BRAND_COUNT];
extern const City on_cities[CITY_COUNT];
extern const char on_cat_name[CAT_COUNT][9];
extern const char on_cat_kind_pool[];   /* NUL-separated, by category */
#define on_cat_kind(c) on_str(on_cat_kind_pool, (unsigned)(c))
extern const char on_slot_name[SL_COUNT][9];
extern const char on_layer_name[LY_COUNT][9];
extern const char on_tip_pool[];   /* NUL-separated, 4 lines a tip */
#define on_tip_line(t, k) on_str(on_tip_pool, (unsigned)(t) * 4u + (k))
extern const uint8_t on_tip_count;

/* ---- cluster design and evaluation -------------------------------------- */
typedef struct {
  uint8_t hw[SL_COUNT];   /* item id or NOITEM */
  uint8_t n[SL_COUNT];    /* per-node count (CPU, RAM, ACCEL, NIC) or cluster count (STORAGE) */
  uint8_t sw[LY_COUNT];   /* software item per layer or NOITEM */
} Design;

#define DIAG_MAX 12
typedef struct {
  uint32_t nodes, node_limit_by_parts;
  uint8_t limit_slot;          /* slot that limits the node count */
  uint32_t node_gf;            /* peak GFLOP/s of one node */
  uint32_t node_w;             /* wall power of one node */
  uint32_t rpeak_ctf;          /* cluster peak, 0.01 TFLOP/s */
  uint32_t rmax_ctf;           /* HPL result, 0.01 TFLOP/s */
  uint32_t ai_tf;              /* low-precision AI TFLOP/s */
  uint32_t power_w;            /* system power (Green500 definition) */
  uint32_t facility_w;         /* power x PUE */
  uint16_t eff_pct10;          /* HPL efficiency, 0.1 % */
  uint16_t gfw_x100;           /* GFLOPS/W x 100 */
  uint16_t pue_x100;
  uint16_t util_pct;           /* rental utilisation */
  uint16_t top_rank;           /* 0: not in the list */
  uint16_t top_would;          /* rank it would reach with an HPL run */
  uint16_t green_rank;
  uint32_t income_h;           /* euros per hour */
  uint32_t cost_h;             /* euros per hour */
  uint32_t racks, switches, rack_need;
  uint8_t ok;                  /* nodes boot */
  uint8_t can_rent, can_submit;
  uint8_t rv_pct;              /* RISC-V open-ISA rent bonus, % */
  uint8_t ndiag;
  uint8_t diag[DIAG_MAX];
} Eval;

/* diagnostic codes (messages in data.c) */
enum {
  DG_NONE, DG_NO_RACK, DG_NO_PSU, DG_NO_BOARD, DG_NO_COOL, DG_NO_CPU, DG_NO_RAM,
  DG_NO_OS, DG_PSU_SMALL, DG_THERMAL, DG_CHANNELS, DG_LOW_MEM, DG_GPU_NO_RT,
  DG_RT_MISMATCH, DG_NO_NIC, DG_NO_SWITCH, DG_FABRIC_MISMATCH, DG_SWITCH_SLOW,
  DG_PORTS, DG_NO_MPI, DG_IB_NO_UCX, DG_MVAPICH_ETH, DG_NO_BLAS, DG_REF_BLAS,
  DG_NO_HPL, DG_NO_SCHED, DG_NO_FS, DG_FS_NO_STORAGE, DG_RACK_POWER,
  DG_NPU_NO_FP64, DG_NO_PROV, DG_NIC_SLOW, DG_HOST_MEM, DG_GOOD, DG_LIMIT_RACK,
  DG_RISCV, DG_COUNT
};
extern const char on_diag_pool[];
#define on_diag_text(d, k) on_str(on_diag_pool, (unsigned)(d) * 2u + (k))
extern const uint8_t on_diag_severity[DG_COUNT]; /* 0 info, 1 warn, 2 error */

void hpc_evaluate(const Design *d, const uint16_t *inv, uint8_t list_index, Eval *e);
uint32_t hpc_top500_ctf(uint8_t list_index, uint16_t rank);   /* Rmax of a rank */
uint16_t hpc_top500_rank(uint8_t list_index, uint32_t rmax_ctf); /* 0 = above 500 */
uint16_t hpc_green500_rank(uint8_t list_index, uint32_t gfw_x100);
/* placement check for the build screen: 0 ok, else a message id */
enum {
  PL_OK, PL_WRONG_SLOT, PL_NEED_RACK, PL_NEED_BOARD, PL_NEED_CPU, PL_NEED_NIC,
  PL_NEED_SWITCH, PL_SOCKET, PL_RAMTYPE, PL_NO_PCIE, PL_FABRIC, PL_NEED_OS,
  PL_NEED_MPI, PL_NEED_BLAS, PL_NEED_MPI_BLAS, PL_COUNT
};
extern const char on_place_pool[];
#define on_place_text(r, k) on_str(on_place_pool, (unsigned)(r) * 2u + (k))
uint8_t hpc_place_hw(const Design *d, uint8_t slot, uint8_t item);
uint8_t hpc_place_sw(const Design *d, uint8_t layer, uint8_t item);
void hpc_fix_design(Design *d);   /* drop parts that no longer fit, clamp counts */
uint8_t hpc_slot_for_item(uint8_t item); /* SL_* or 0xFF */
uint8_t hpc_count_max(const Design *d, uint8_t slot);

/* ---- small utilities (util.c) ------------------------------------------- */
uint32_t on_rand(uint32_t *seed);
uint32_t on_range(uint32_t *seed, uint32_t lo, uint32_t hi);
uint32_t on_muldiv(uint32_t a, uint32_t b, uint32_t c);   /* a*b/c, 64-bit product */
uint32_t on_log2q8(uint32_t v);                           /* 256*log2(v) */
uint32_t on_exp2q8(uint32_t q);                           /* 2^(q/256) */
int on_strlen(const char *s);
void on_strcpy(char *d, const char *s, int cap);
void on_strcat(char *d, const char *s, int cap);
const char *on_str(const char *pool, unsigned index);    /* the index-th string of a NUL-separated pool */
int on_fmt_u(char *out, uint32_t v);                    /* decimal, returns length */
void on_fmt_money(char *out, int32_t v);                /* "€1.25M" */
void on_fmt_flops(char *out, uint32_t ctf);             /* "3.20 TF" */
void on_fmt_watts(char *out, uint32_t w);               /* "4.1 kW" */
void on_fmt_fix2(char *out, uint32_t v100);             /* "12.34" */
void on_memset(void *p, int v, size_t n);
void on_memcpy(void *d, const void *s, size_t n);

/* ---- graphics (gfx.c) --------------------------------------------------- */
extern uint8_t on_strip[SCR_W * STRIP_H];
extern int on_clip_y0, on_clip_y1;
void gfx_begin_strip(int strip);
void gfx_init(void);
void gfx_fill(uint8_t c);
void gfx_rect(int x, int y, int w, int h, uint8_t c);
void gfx_frame(int x, int y, int w, int h, uint8_t c);
void gfx_dither(int x, int y, int w, int h, uint8_t c);
void gfx_shade(int x, int y, int w, int h);     /* darken what is there */
void gfx_pixel(int x, int y, uint8_t c);
void gfx_hline(int x0, int x1, int y, uint8_t c);
void gfx_vline(int x, int y0, int y1, uint8_t c);
void gfx_line(int x0, int y0, int x1, int y1, uint8_t c);
void gfx_circle(int cx, int cy, int r, uint8_t c);
void gfx_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t c);
void gfx_tile(uint8_t id, int x, int y, uint8_t acc, int transparent);
void gfx_icon(uint8_t id, int x, int y, uint8_t acc);
void gfx_char(uint8_t frame, int x, int y, int flip, const uint8_t *pal16);
void gfx_char_pal(uint8_t *pal16, uint8_t skin, uint8_t hair, uint8_t shirt, uint8_t pants, uint8_t badge);
int gfx_text(int x, int y, const char *s, uint8_t c);
int gfx_text_sh(int x, int y, const char *s, uint8_t c, uint8_t sh);
int gfx_text_w(const char *s);
void gfx_text_big(int x, int y, const char *s, int scale, uint8_t c, uint8_t c2, uint8_t outline);
int gfx_text_big_w(const char *s, int scale);
void gfx_panel(int x, int y, int w, int h, uint8_t acc);
void gfx_europe(int ox, int oy, uint8_t land, uint8_t land_hi, uint8_t sea, uint8_t sea2);
void gfx_europe_city(int i, int *x, int *y);
void gfx_sky(int x, int y, int w, int h, int style, uint32_t t);
void gfx_skyline(int city, int x, int base_y, int w, uint32_t t);
uint8_t gfx_accent(uint8_t acc, int k);
uint16_t gfx_key565(uint8_t index);

/* ---- world (world.c) ---------------------------------------------------- */
#define MAP_W 60
#define MAP_H 40
#define BOOTH_MAX 28
#define BOOTH_ITEMS 8
typedef struct {
  uint8_t x, y;           /* top-left cell; booths are 6x4 */
  uint8_t brand;          /* brand id or 0xFF for a lounge */
  uint8_t nitems;
  uint8_t item[BOOTH_ITEMS];
  uint16_t stock[BOOTH_ITEMS];
  uint8_t offer_slot;     /* 0xFF none */
  uint8_t offer_pct;
  uint16_t offer_left;    /* frames */
  uint8_t vendor_look;
} Booth;
typedef struct {
  uint8_t base[MAP_H][MAP_W];
  uint8_t over[MAP_H][MAP_W];
  Booth booth[BOOTH_MAX];
  uint8_t nbooth;
  uint8_t coffee_x, coffee_y, info_x, info_y, exit_x, exit_y;
  uint8_t carpet;
  uint8_t evil[5];        /* booth index of each rival company, by faction */
} World;
void world_build(World *w, uint8_t city, uint32_t seed);
int world_solid(const World *w, int px, int py);     /* pixel collision */
int world_booth_at_counter(const World *w, int cx, int cy);
uint8_t world_cell_accent(const World *w, int cx, int cy);

/* ---- game (game.c) ------------------------------------------------------ */
enum {
  MODE_TITLE, MODE_INTRO, MODE_EXPO, MODE_SHOP, MODE_PAUSE, MODE_INVENTORY,
  MODE_BUILD, MODE_TRAVEL, MODE_FINALE, MODE_HELP, MODE_CREDITS, MODE_TIP,
  MODE_CONFIRM, MODE_GAMEOVER, MODE_LOBBY
};
enum { MUS_NONE, MUS_TITLE, MUS_EXPO, MUS_FINALE };
enum {
  SFX_BLIP = 1, SFX_OK, SFX_BUY, SFX_ERR, SFX_OFFER, SFX_COFFEE, SFX_TRAVEL,
  SFX_RANK, SFX_PICK, SFX_SELL, SFX_CLOSE, SFX_SHIELD, SFX_HIT, SFX_FIRE, SFX_TEMPT,
  SFX_BOSSHIT, SFX_BOSSDOWN, SFX_COUNT
};

#define NPC_MAX 22
typedef struct {
  int32_t x, y;           /* feet, 1/16 px */
  int16_t tx, ty;         /* target cell */
  uint8_t dir, spy, she, rival, wait, bubble;     /* spy: SPY_*, she: a she-nerd, rival: FACTION_* */
  uint8_t skin, hair, shirt, pants;
  uint8_t boss, stun;                             /* stun: frames */
  uint8_t hp, hp_max, fire, flash;                /* knowledge hits left (spies: target), temptation (spies: hunt) cooldown */
  uint8_t ally;                                   /* 1 professor, 2 researcher */
  uint16_t anim;
} Npc;
/* The rival factions (fictional): agents and bosses chase the player,
   compete for hardware and close open-source packages. */
enum { FACTION_NONE, FACTION_EMPIRE, FACTION_CLOUD, FACTION_SKAINET, FACTION_ACIDGREEN, FACTION_COUNT };
/* Spies serve nobody in the hall: they hunt the CEOs and the nerds for
   industrial secrets. A spy agent in a trench coat snoops; swallows
   (she-spies) and ravens (he-spies) set honey-pot traps, charming the
   secrets out of their mark. They have no faction. */
enum { SPY_NONE, SPY_AGENT, SPY_SWALLOW, SPY_RAVEN };
#define SPY_PLAYER 0xFEu   /* Npc.hp of a hunting spy: the player, else a CEO's npc index */
/* projectiles: the player throws knowledge and culture, rivals throw money */
#define SHOT_MAX 24
enum { SHOT_BOOK, SHOT_SCROLL, SHOT_DISK, SHOT_COIN, SHOT_BILL };
typedef struct {
  int32_t x, y;           /* 1/16 px */
  int16_t vx, vy;         /* 1/16 px per frame */
  uint8_t kind, faction;  /* faction 0: the player's */
  uint8_t life, boss;
} Shot;
extern const char on_faction_name[FACTION_COUNT][16];
extern const char on_boss_name[FACTION_COUNT][16];
extern const uint8_t on_boss_she[FACTION_COUNT];
extern const char on_evil_pool[];
#define on_evil_pitch(f, k) on_str(on_evil_pool, (unsigned)(f) * 4u + (k))
/* hidden retro machines (generic homages, no logos), the last one is the PRG32 */
#define RETRO_COUNT 8
#define ON_RESERVE 4u   /* units a vendor keeps back from rival agents */
extern const char on_retro_name[RETRO_COUNT][14];
extern const char on_retro_info[RETRO_COUNT][36];

typedef struct {
  uint32_t magic;
  uint8_t version, city, started, finished;
  int32_t money;
  uint16_t inv[ITEM_MAX];
  Design design;
  uint16_t best_top, best_green;
  uint16_t last_top, last_green;
  uint32_t total_income, total_spent;
  uint32_t seed;
  uint16_t hist_top[CITY_COUNT];
  uint16_t hist_green[CITY_COUNT];
  uint32_t hist_rmax[CITY_COUNT];
  uint8_t player_skin, player_hair, player_shirt, xp;   /* xp: experience from academics, 0..9 */
  uint8_t retro;            /* hidden retro machines found (bit per item) */
  uint8_t ceos;             /* rival CEOs taught */
  uint8_t player_she, pad2; /* the player's nerd chosen on the title: 0 short hair, 1 long hair */
} SaveData;

/* multiplayer peers (mp.c) */
#define MP_PEERS 7
enum { MP_SOLO, MP_TEAM, MP_VERSUS };
typedef struct {
  uint32_t id;
  int16_t x, y;                 /* x = -32768: not in a hall */
  uint8_t city, dir, moving, shield, team, shirt, tag_in, age;
  uint8_t ceos, retro, xp, she;
  uint16_t top, anim;
  uint32_t rmax;                /* 0.1 TFLOP/s */
} MpPeer;

typedef struct {
  SaveData s;
  uint8_t mode, prev_mode;
  uint32_t frame;
  uint32_t mode_t;          /* frames in the current mode */
  uint32_t rng;
  uint32_t in, in_prev, in_press, in_rep;
  uint16_t rep_timer;
  /* expo */
  World world;
  int32_t px, py;           /* player feet, 1/16 px */
  uint8_t pdir, pframe, moving;
  uint16_t panim;
  int32_t cam_x, cam_y;
  uint32_t clock_ms;        /* expo day clock, ms since 09:00 game time */
  uint32_t day_ms;          /* length of the day in game ms */
  uint16_t coffee;          /* boost frames */
  uint16_t shield_cd;       /* AT-Field cooldown, frames */
  uint8_t shield_t;         /* AT-Field active, frames */
  int32_t shield_r;         /* AT-Field radius, 1/16 px */
  uint8_t stun;             /* player held by an agent, frames */
  Npc npc[NPC_MAX];
  uint8_t nnpc;
  Shot shot[SHOT_MAX];
  uint8_t fire_cd;          /* knowledge throw cooldown, frames */
  uint8_t ceo_total, ceo_left, evil_f;  /* CEOs in this hall; evil booth shown */
  uint8_t boss_bar;         /* npc index of the CEO on the HUD bar, 0xFF none */
  uint16_t boon_know, boon_insp, boon_str;  /* academics' gifts, frames left */
  uint8_t retro_id, retro_x, retro_y;       /* hidden bonus in this hall (0xFF none), cell */
  uint16_t retro_t;                         /* "found!" banner, frames */
  /* multiplayer */
  uint8_t mp_mode, mp_team;                 /* MP_*, team 0 (A) or 1 (B) */
  uint8_t mp_want;                          /* bridge: be in the room */
  uint8_t mp_status;                        /* 0 off, 1 connecting, 2 online, 3 no service */
  uint8_t mp_hit_tag, mp_hit_t;
  uint16_t mp_spirit_cd;
  uint32_t mp_id;
  MpPeer peer[MP_PEERS];
  uint16_t price_idx[ITEM_MAX];  /* market index, 1.0 = 1024 */
  int8_t trend[ITEM_MAX];
  uint16_t market_tick;
  uint16_t offer_timer;
  uint8_t offer_booth;      /* 0xFF none */
  int32_t income_acc;       /* euro cents accumulated */
  /* menus */
  uint8_t shop_booth, cur, cur2, tab, qty_step, carry, carry_from;
  uint8_t she;              /* title: the nerd picked for the next new game */
  int16_t scroll, scroll2;
  uint8_t panel;            /* build: 0 slots, 1 bin */
  uint8_t confirm_kind;
  uint8_t tip;
  uint8_t has_save;
  char msg[48];
  uint16_t msg_t;
  uint8_t msg_col;
  /* evaluation cache */
  Eval ev;
  uint8_t ev_dirty;
  /* travel / finale */
  uint32_t travel_income, travel_cost;
  uint16_t reveal;
  /* outputs to the platform */
  uint8_t music, sfx[4], nsfx;
  uint8_t want_save, want_load, want_score;
  uint8_t music_duck;
  /* mouse */
  int16_t mouse_x, mouse_y;
  uint8_t mouse_on, mouse_btn, mouse_prev;
  /* typed key shortcut (0 none) */
  uint16_t key;
} Game;

void game_init(Game *g, uint32_t seed);
void game_step(Game *g, uint32_t input, uint32_t dt_ms);
void game_render_strip(Game *g, int strip);
void game_status(const Game *g, char *top, char *bottom, int cap);
int game_load(Game *g, const SaveData *sd);
void game_new(Game *g);
void game_sfx(Game *g, uint8_t id);
void game_message(Game *g, const char *text, uint8_t col);
void game_eval(Game *g);
int32_t game_price(const Game *g, uint8_t item, const Booth *b, int slot);
int32_t game_sell_price(const Game *g, uint8_t item);
int game_buy(Game *g, uint8_t booth, uint8_t slot, uint32_t qty);
int game_sell(Game *g, uint8_t item, uint32_t qty);
void game_start_city(Game *g, uint8_t city);
void game_travel_apply(Game *g);
uint32_t game_score(const Game *g);

/* mp.c */
uint8_t mp_tag(uint32_t id);
void mp_name(char *out, uint32_t id);
int mp_opponent(const Game *g, const MpPeer *p);
void mp_local(const Game *g, int16_t *x, int16_t *y, uint16_t *sprite, uint16_t *flags, uint8_t *input);
void mp_frame(Game *g);
void mp_feed(Game *g, uint32_t id, int16_t x, int16_t y, uint16_t sprite, uint16_t flags, uint8_t input);
int mp_peer_at(const Game *g, int x, int y, int rx, int ry);
int mp_hit(Game *g, int x, int y);
void mp_hall_step(Game *g);
uint32_t mp_team_rmax(const Game *g, uint8_t team);
uint8_t mp_place(const Game *g);
uint8_t mp_count(const Game *g);
#define MP_SEED 0x20330611u   /* multiplayer halls are the same for everyone */

/* ui.c */
#define HELP_PAGES 6
void ui_draw(Game *g);

/* sfx sequencer (audio.c): turns SFX ids into synth notes on channels 4..7 */
typedef struct { uint8_t on, channel, instrument, note, volume; int8_t pan; } OnNote;
typedef void (*OnNoteFn)(void *ctx, const OnNote *n);
typedef struct {
  uint8_t id[4];
  uint16_t pos[4];
  uint8_t active[4];
} OnSfx;
void sfx_init(OnSfx *s);
void sfx_start(OnSfx *s, uint8_t id);
void sfx_frame(OnSfx *s, OnNoteFn fn, void *ctx);

#define SAVE_MAGIC 0x4F4E5244u /* 'ONRD' */
#define SAVE_VERSION 2

#endif
