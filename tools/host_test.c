/* Host tests for Overclocking Nerds (no PRG32 needed).
 *
 *   host_test smoke        random play through every mode; every pixel must
 *                          be a game palette cell (16..16+ON_PAL_USED-1)
 *   host_test model        functional checks of the HPC model
 *   host_test balance      a greedy player across the 13 lists: TOP500 must
 *                          be reachable before Hamburg, not on day one
 *   host_test shots DIR    scripted screens as PPM files
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/on.h"
#include "../src/gen/assets.h"

static Game g;
static uint8_t fb[SCR_W * SCR_H];
static int fails;

static void write_ppm(const char *dir, const char *name);
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); fails++; } } while (0)

static void render(Game *gm) {
  int s;
  for (s = 0; s < STRIP_COUNT; ++s) {
    game_render_strip(gm, s);
    memcpy(fb + s * STRIP_H * SCR_W, on_strip, SCR_W * STRIP_H);
  }
}

static int check_pixels(void) {
  int i;
  for (i = 0; i < SCR_W * SCR_H; ++i)
    if (fb[i] < 16 || fb[i] >= 16 + ON_PAL_USED) return i;
  return -1;
}

static uint8_t item(const char *name) {
  uint8_t i;
  for (i = 0; i < on_item_count; ++i)
    if (!strcmp(on_items[i].name, name)) return i;
  printf("no item %s\n", name);
  exit(2);
}

static void step(Game *gm, uint32_t in, int frames) {
  while (frames--) { game_step(gm, in, 33); }
}
static void tap(Game *gm, uint32_t in) { step(gm, in, 1); step(gm, 0, 1); }

/* ---- smoke ------------------------------------------------------------------ */
static int smoke(void) {
  uint32_t seed = 12345, f;
  int modes_seen = 0;
  game_init(&g, 7);
  gfx_init();
  for (f = 0; f < 120000u; ++f) {
    uint32_t in = 0, r = on_rand(&seed);
    if ((r & 7u) < 5u) in |= 1u << ((r >> 3) % 4u);          /* walk a lot */
    if (((r >> 8) & 31u) == 0) in |= IN_A;
    if (((r >> 13) & 63u) == 0) in |= IN_B;
    if (((r >> 19) & 255u) == 0) in |= IN_START;
    if (((r >> 21) & 127u) == 0) in |= IN_C;
    if (((r >> 23) & 127u) == 0) in |= IN_D;
    if (((r >> 25) & 63u) == 0) in |= IN_L | IN_R;
    if (g.mode == MODE_TITLE && f % 600u == 300u) in = IN_A;     /* start games */
    if (g.mode == MODE_GAMEOVER || g.mode == MODE_FINALE) in |= IN_A;
    if (g.want_save) g.want_save = 0;
    if (g.want_load) g.want_load = 0;
    if (g.want_score) g.want_score = 0;
    game_step(&g, in, 33);
    modes_seen |= 1 << g.mode;
    if (f % 97u == 0u) {
      int bad;
      render(&g);
      bad = check_pixels();
      if (bad >= 0) { write_ppm(".build", "smoke_fail"); printf("FAIL frame %u mode %d pixel %d,%d = %d\n", f, g.mode, bad % SCR_W, bad / SCR_W, fb[bad]); return 1; }
    }
    if (g.mode == MODE_EXPO || g.mode == MODE_SHOP) {
      int32_t px = g.px / 16, py = g.py / 16;
      if (px < 16 || py < 16 || px > MAP_W * 16 - 16 || py > MAP_H * 16 - 8) { printf("FAIL player out of hall %d,%d\n", px, py); return 1; }
    }
  }
  printf("smoke: 120000 frames, modes seen mask 0x%x\n", modes_seen);
  CHECK(modes_seen & (1 << MODE_EXPO), "never reached the expo");
  CHECK(modes_seen & (1 << MODE_SHOP), "never opened a shop");
  CHECK(modes_seen & (1 << MODE_BUILD), "never opened the builder");
  return fails;
}

/* ---- model -------------------------------------------------------------- */
static Design design_cpu(void) {
  Design d;
  int i;
  for (i = 0; i < SL_COUNT; ++i) { d.hw[i] = NOITEM; d.n[i] = 1; }
  for (i = 0; i < LY_COUNT; ++i) d.sw[i] = NOITEM;
  d.hw[SL_RACK] = item("R42 Classic");
  d.hw[SL_PSU] = item("PS-1200 Platinum");
  d.hw[SL_BOARD] = item("BW-2S Duo");
  d.hw[SL_COOL] = item("AirTower");
  d.hw[SL_CPU] = item("Q-Core 7432"); d.n[SL_CPU] = 2;
  d.hw[SL_RAM] = item("32GB DDR5-4800"); d.n[SL_RAM] = 16;
  d.hw[SL_NIC] = item("HDR-200 IB HCA");
  d.hw[SL_SWITCH] = item("QS-40 HDR IB");
  d.sw[LY_OS] = item("Rocky Linux");
  d.sw[LY_FABRIC] = item("UCX");
  d.sw[LY_MPI] = item("Open MPI");
  d.sw[LY_BLAS] = item("OpenBLAS");
  d.sw[LY_BENCH] = item("HPL");
  d.sw[LY_SCHED] = item("Slurm");
  return d;
}

static void inv_for(uint16_t *inv, const Design *d, uint32_t nodes) {
  int i;
  memset(inv, 0, ITEM_MAX * sizeof(uint16_t));
  for (i = 0; i < SL_COUNT; ++i) {
    if (d->hw[i] == NOITEM) continue;
    if (i == SL_RACK) inv[d->hw[i]] = 1;
    else if (i == SL_SWITCH) inv[d->hw[i]] = 1;
    else if (i == SL_STORAGE) inv[d->hw[i]] = d->n[i];
    else if (i == SL_BOARD || i == SL_PSU || i == SL_COOL) inv[d->hw[i]] = (uint16_t)nodes;
    else inv[d->hw[i]] = (uint16_t)(nodes * d->n[i]);
  }
  for (i = 0; i < LY_COUNT; ++i) if (d->sw[i] != NOITEM) inv[d->sw[i]] = 1;
}

static int has_diag(const Eval *e, uint8_t code) {
  int i;
  for (i = 0; i < e->ndiag; ++i) if (e->diag[i] == code) return 1;
  return 0;
}

static int model(void) {
  Design d = design_cpu(), d2;
  uint16_t inv[ITEM_MAX];
  Eval e, e2;
  inv_for(inv, &d, 8);
  hpc_evaluate(&d, inv, 0, &e);
  printf("model: 8 CPU nodes Rpeak %u cTF Rmax %u cTF eff %u.%u%% %u W rent %u c/h cost %u c/h\n",
         e.rpeak_ctf, e.rmax_ctf, e.eff_pct10 / 10, e.eff_pct10 % 10, e.power_w, e.income_h, e.cost_h);
  CHECK(e.ok && e.nodes == 8, "8 nodes boot");
  /* Rpeak = nodes x sockets x cores x GHz x FLOP/cycle */
  CHECK(e.rpeak_ctf == 8u * 2u * 32u * 28u * 32u / 100u, "Rpeak formula");
  CHECK(e.eff_pct10 > 600 && e.eff_pct10 < 900, "CPU HPL efficiency 60-90%");
  /* reference BLAS cripples HPL */
  d2 = d; d2.sw[LY_BLAS] = item("Netlib ref. BLAS"); inv_for(inv, &d2, 8);
  hpc_evaluate(&d2, inv, 0, &e2);
  CHECK(e2.rmax_ctf * 4u < e.rmax_ctf, "reference BLAS is slow");
  CHECK(has_diag(&e2, DG_REF_BLAS), "reference BLAS diagnosed");
  /* half the memory channels */
  d2 = d; d2.n[SL_RAM] = 8; inv_for(inv, &d2, 8);
  hpc_evaluate(&d2, inv, 0, &e2);
  CHECK(e2.rmax_ctf < e.rmax_ctf && has_diag(&e2, DG_CHANNELS), "unfilled channels cost HPL");
  /* InfiniBand without UCX */
  d2 = d; d2.sw[LY_FABRIC] = NOITEM; inv_for(inv, &d2, 8);
  hpc_evaluate(&d2, inv, 0, &e2);
  CHECK(e2.rmax_ctf < e.rmax_ctf && has_diag(&e2, DG_IB_NO_UCX), "IB needs UCX");
  /* Ethernet NIC on an IB switch */
  d2 = d; d2.hw[SL_NIC] = item("ME-100 Ethernet"); inv_for(inv, &d2, 8);
  hpc_evaluate(&d2, inv, 0, &e2);
  CHECK(has_diag(&e2, DG_FABRIC_MISMATCH), "fabric mismatch");
  /* no MPI: HPL runs on one node only */
  d2 = d; d2.sw[LY_MPI] = NOITEM; inv_for(inv, &d2, 8);
  hpc_evaluate(&d2, inv, 0, &e2);
  CHECK(e2.rmax_ctf * 6u < e.rmax_ctf && has_diag(&e2, DG_NO_MPI), "no MPI");
  /* PSU too small: GPU node does not boot */
  d2 = d; d2.hw[SL_ACCEL] = item("TF-100"); d2.n[SL_ACCEL] = 4; d2.sw[LY_RUNTIME] = item("ROCm");
  inv_for(inv, &d2, 8);
  hpc_evaluate(&d2, inv, 0, &e2);
  CHECK(!e2.ok && has_diag(&e2, DG_PSU_SMALL), "PSU too small");
  /* GPU with the wrong runtime adds nothing */
  d2.hw[SL_PSU] = item("PS-5400 Titanium"); d2.hw[SL_COOL] = item("ColdPlate DLC");
  d2.sw[LY_RUNTIME] = item("oneAPI Level Zero");
  inv_for(inv, &d2, 8);
  hpc_evaluate(&d2, inv, 0, &e2);
  CHECK(has_diag(&e2, DG_RT_MISMATCH) && e2.rpeak_ctf == e.rpeak_ctf, "runtime mismatch");
  d2.sw[LY_RUNTIME] = item("ROCm");
  hpc_evaluate(&d2, inv, 0, &e2);
  printf("model: 8 GPU nodes Rpeak %u cTF Rmax %u cTF eff %u.%u%% %u W %u.%02u GF/W\n",
         e2.rpeak_ctf, e2.rmax_ctf, e2.eff_pct10 / 10, e2.eff_pct10 % 10, e2.power_w, e2.gfw_x100 / 100, e2.gfw_x100 % 100);
  CHECK(e2.rmax_ctf > e.rmax_ctf * 4u, "GPUs dominate HPL");
  CHECK(e2.gfw_x100 > e.gfw_x100, "GPUs are greener");
  /* without HPL there is no TOP500 entry */
  d2.sw[LY_BENCH] = NOITEM;
  hpc_evaluate(&d2, inv, 0, &e2);
  CHECK(e2.top_rank == 0 && has_diag(&e2, DG_NO_HPL), "no HPL, no list");
  /* placement rules */
  CHECK(hpc_place_hw(&d, SL_CPU, item("Grenadier 72")) == PL_SOCKET, "socket check");
  CHECK(hpc_place_hw(&d, SL_RAM, item("16GB DDR4-3200")) == PL_RAMTYPE, "RAM type check");
  CHECK(hpc_place_hw(&d, SL_CPU, item("TF-100")) == PL_WRONG_SLOT, "wrong slot");
  {
    Design e0 = d; e0.sw[LY_OS] = NOITEM;
    CHECK(hpc_place_sw(&e0, LY_SCHED, item("Slurm")) == PL_NEED_OS, "OS first");
    e0 = d; e0.sw[LY_MPI] = NOITEM;
    CHECK(hpc_place_sw(&e0, LY_BENCH, item("HPL")) != PL_OK, "HPL needs MPI");
  }
  /* rank curve is monotonic */
  {
    uint16_t r1 = hpc_top500_rank(0, hpc_top500_ctf(0, 100)), r2 = hpc_top500_rank(0, hpc_top500_ctf(0, 400));
    printf("model: #100 needs %u cTF (rank back %u), #400 %u cTF (rank back %u)\n",
           hpc_top500_ctf(0, 100), r1, hpc_top500_ctf(0, 400), r2);
    CHECK(r1 >= 95 && r1 <= 105 && r2 >= 390 && r2 <= 410, "rank round trip");
  }
  printf("model: %s\n", fails ? "FAILED" : "ok");
  return fails;
}

/* ---- balance: a greedy GPU builder across the 13 lists -------------------------- */
static int balance(void) {
  static const char *gpus[4] = {"TF-100", "TF-300", "TF-500", "TF-900"};
  int64_t money = 100000;
  int city, first_list = -1;
  uint16_t best = 0;
  uint16_t inv[ITEM_MAX];
  int32_t nodes_owned = 0, gen_owned = -1;
  int64_t last_node_cost = 0;
  for (city = 0; city < CITY_COUNT; ++city) {
    int gen = city >= 12 ? 3 : city / 3;
    Design d = design_cpu();
    Eval e;
    int64_t node_cost, fixed;
    int32_t nodes;
    int i;
    d.hw[SL_PSU] = item(gen >= 2 ? "PS-10K Busbar" : "PS-5400 Titanium");
    d.hw[SL_BOARD] = item(gen >= 2 ? "BW-X8 Colossus" : gen == 1 ? "BW-G8 Titan" : "BW-2S Duo");
    d.hw[SL_CPU] = item(gen >= 2 ? "Q-Core X128" : "Q-Core 7432");
    d.hw[SL_RAM] = item(gen >= 1 ? "64GB DDR5-5600" : "32GB DDR5-4800");
    d.n[SL_RAM] = gen >= 2 ? 24 : 16;
    if (gen >= 2) d.n[SL_RAM] = 24;
    d.hw[SL_COOL] = item(gen >= 3 ? "Immersion Bay" : gen >= 2 ? "ColdPlate Pro" : "ColdPlate DLC");
    d.hw[SL_ACCEL] = item(gpus[gen]); d.n[SL_ACCEL] = gen >= 2 ? 6 : 4;
    d.hw[SL_NIC] = item(gen >= 1 ? "NDR-400 IB HCA" : "HDR-200 IB HCA");
    d.hw[SL_SWITCH] = item(gen >= 1 ? "QS-64 NDR IB" : "QS-40 HDR IB");
    d.hw[SL_RACK] = item(gen >= 1 ? "R48 Liquid" : "R42 Classic");
    d.hw[SL_STORAGE] = item("PV-200 Disk");
    d.sw[LY_RUNTIME] = item("ROCm");
    d.sw[LY_FS] = item("Lustre");
    d.sw[LY_PROV] = item("Warewulf");
    d.sw[LY_ENV] = item("Spack");
    /* a new generation: sell the old nodes at 55 % */
    if (gen != gen_owned) {
      if (gen_owned >= 0) money += (int64_t)nodes_owned * last_node_cost * 55 / 100;
      nodes_owned = 0;
      gen_owned = gen;
    }
    node_cost = 0;
    for (i = SL_PSU; i < SL_SWITCH; ++i)
      if (d.hw[i] != NOITEM) node_cost += (int64_t)on_items[d.hw[i]].price * (i == SL_BOARD || i == SL_PSU || i == SL_COOL ? 1 : d.n[i]);
    fixed = on_items[d.hw[SL_STORAGE]].price;
    last_node_cost = node_cost;
    nodes = nodes_owned;
    while (1) {
      int32_t n2 = nodes + 1, racks, sws;
      int64_t cost;
      inv_for(inv, &d, (uint32_t)n2);
      hpc_evaluate(&d, inv, (uint8_t)city, &e);
      racks = (int32_t)e.rack_need;
      sws = n2 + 1 <= (int32_t)on_items[d.hw[SL_SWITCH]].a ? 1 : 1 + (n2 * 3) / (int32_t)on_items[d.hw[SL_SWITCH]].a;
      cost = (int64_t)(n2 - nodes_owned) * node_cost + racks * on_items[d.hw[SL_RACK]].price +
             sws * on_items[d.hw[SL_SWITCH]].price + (nodes_owned ? 0 : fixed);
      if (cost > money) break;
      nodes = n2;
      if (nodes > 4000) break;
    }
    if (nodes > nodes_owned) {
      int32_t racks, sws;
      inv_for(inv, &d, (uint32_t)nodes);
      hpc_evaluate(&d, inv, (uint8_t)city, &e);
      racks = (int32_t)e.rack_need;
      sws = nodes + 1 <= (int32_t)on_items[d.hw[SL_SWITCH]].a ? 1 : 1 + (nodes * 3) / (int32_t)on_items[d.hw[SL_SWITCH]].a;
      money -= (int64_t)(nodes - nodes_owned) * node_cost + (nodes_owned ? 0 : fixed);
      money -= (int64_t)racks * on_items[d.hw[SL_RACK]].price + (int64_t)sws * on_items[d.hw[SL_SWITCH]].price;
      nodes_owned = nodes;
    }
    inv_for(inv, &d, (uint32_t)nodes_owned);
    {
      int32_t sws = nodes_owned + 1 <= (int32_t)on_items[d.hw[SL_SWITCH]].a ? 1 : 1 + (nodes_owned * 3) / (int32_t)on_items[d.hw[SL_SWITCH]].a;
      inv[d.hw[SL_SWITCH]] = (uint16_t)sws;
    }
    hpc_evaluate(&d, inv, (uint8_t)city, &e);
    inv[d.hw[SL_RACK]] = (uint16_t)e.rack_need;
    hpc_evaluate(&d, inv, (uint8_t)city, &e);
    money += (int64_t)((int64_t)e.income_h - (int64_t)e.cost_h) * 4380 / 100;
    if (e.top_rank && first_list < 0) first_list = city;
    if (e.top_rank && (!best || e.top_rank < best)) best = e.top_rank;
    printf("balance: %-10s gen %d nodes %4d Rmax %8u cTF #500 %9u cTF rank %3u green %3u income %6u c/h power %6u c/h -> money %lld\n",
           on_cities[city].name, gen, nodes_owned, e.rmax_ctf, hpc_top500_ctf((uint8_t)city, 500), e.top_rank,
           e.green_rank, e.income_h, e.cost_h, (long long)money);
  }
  printf("balance: first on the list at expo %d, best rank %u\n", first_list + 1, best);
  CHECK(first_list >= 1, "TOP500 must not be reachable at the first expo");
  CHECK(first_list >= 0 && first_list <= 10, "TOP500 must be reachable before the finale");
  return fails;
}


/* ---- balance through the game: booth stock, prices, demand ----------------------- */
static int buy_item(Game *gm, uint8_t it, uint32_t qty) {
  int i, k;
  uint32_t got = 0;
  for (i = 0; i < gm->world.nbooth && got < qty; ++i) {
    Booth *b = &gm->world.booth[i];
    if (b->brand == 0xFF) continue;
    for (k = 0; k < b->nitems && got < qty; ++k) {
      uint32_t q;
      if (b->item[k] != it || !b->stock[k]) continue;
      q = qty - got < b->stock[k] ? qty - got : b->stock[k];
      if (game_buy(gm, (uint8_t)i, (uint8_t)k, q)) got += q;
    }
  }
  return got == qty;
}

static uint32_t stock_of(const Game *gm, uint8_t it) {
  int i, k;
  uint32_t n = 0;
  for (i = 0; i < gm->world.nbooth; ++i)
    for (k = 0; k < gm->world.booth[i].nitems; ++k)
      if (gm->world.booth[i].item[k] == it) n += gm->world.booth[i].stock[k];
  return n;
}

static int balance_game(void) {
  static const char *gpus[4] = {"TF-100", "TF-300", "TF-500", "TF-900"};
  static const char *sws[6] = {"Rocky Linux", "UCX", "Open MPI", "OpenBLAS", "HPL", "Slurm"};
  int city, first = -1, i;
  uint16_t best = 0;
  game_init(&g, 99);
  game_new(&g);
  for (city = 0; city < CITY_COUNT; ++city) {
    int gen = city >= 12 ? 3 : city / 3;
    Design d = design_cpu();
    uint8_t node_slots[7] = {SL_PSU, SL_BOARD, SL_COOL, SL_CPU, SL_RAM, SL_ACCEL, SL_NIC};
    if (city) game_start_city(&g, (uint8_t)city);
    if (getenv("BOT_DEBUG")) printf("  stock %s %u, money %ld\n", gpus[gen], stock_of(&g, item(gpus[gen])), (long)g.s.money);
    d.hw[SL_PSU] = item(gen >= 2 ? "PS-10K Busbar" : "PS-5400 Titanium");
    d.hw[SL_BOARD] = item(gen >= 2 ? "BW-X8 Colossus" : gen == 1 ? "BW-G8 Titan" : "BW-2S Duo");
    d.hw[SL_CPU] = item(gen >= 2 ? "Q-Core X128" : "Q-Core 7432");
    d.hw[SL_RAM] = item(gen >= 1 ? "64GB DDR5-5600" : "32GB DDR5-4800");
    d.n[SL_RAM] = gen >= 2 ? 24 : 16;
    d.hw[SL_COOL] = item(gen >= 3 ? "Immersion Bay" : gen >= 2 ? "ColdPlate Pro" : "ColdPlate DLC");
    d.hw[SL_ACCEL] = item(gpus[gen]); d.n[SL_ACCEL] = gen >= 2 ? 6 : 4;
    d.hw[SL_NIC] = item(gen >= 1 ? "NDR-400 IB HCA" : "HDR-200 IB HCA");
    d.hw[SL_SWITCH] = item(gen >= 1 ? "QS-64 NDR IB" : "QS-40 HDR IB");
    d.hw[SL_RACK] = item(gen >= 1 ? "R48 Liquid" : "R42 Classic");
    d.hw[SL_STORAGE] = item("PV-200 Disk");
    d.sw[LY_RUNTIME] = item("ROCm");
    d.sw[LY_FS] = item("Lustre");
    {
      /* a part sold out: keep upgrading the previous design instead */
      static Design prev;
      int k, short_ = 0;
      for (k = 0; k < 7; ++k) {
        uint8_t sl = node_slots[k];
        uint32_t q = (sl == SL_PSU || sl == SL_BOARD || sl == SL_COOL) ? 1u : d.n[sl];
        if (stock_of(&g, d.hw[sl]) + g.s.inv[d.hw[sl]] < q) short_ = 1;
      }
      if (short_ && city) d = prev;
      prev = d;
    }
    /* new generation: sell every part the new design does not use */
    for (i = 0; i < on_item_count; ++i) {
      int used = 0, k;
      for (k = 0; k < SL_COUNT; ++k) if (d.hw[k] == i) used = 1;
      if (!used && on_items[i].cat != CAT_SW && g.s.inv[i]) game_sell(&g, (uint8_t)i, g.s.inv[i]);
    }
    for (i = 0; i < 6; ++i) if (!g.s.inv[item(sws[i])]) buy_item(&g, item(sws[i]), 1);
    if (!g.s.inv[item("ROCm")]) buy_item(&g, item("ROCm"), 1);
    if (!g.s.inv[item("Lustre")]) buy_item(&g, item("Lustre"), 1);
    if (!g.s.inv[d.hw[SL_STORAGE]]) buy_item(&g, d.hw[SL_STORAGE], 1);
    if (!g.s.inv[d.hw[SL_SWITCH]]) buy_item(&g, d.hw[SL_SWITCH], 1);
    if (!g.s.inv[d.hw[SL_RACK]]) buy_item(&g, d.hw[SL_RACK], 1);
    /* nodes while money and stock last (keep 5 % reserve) */
    for (;;) {
      int ok = 1, k;
      int32_t cost = 0;
      for (k = 0; k < 7; ++k) {
        uint8_t sl = node_slots[k];
        uint32_t q = (sl == SL_PSU || sl == SL_BOARD || sl == SL_COOL) ? 1u : d.n[sl];
        if (stock_of(&g, d.hw[sl]) < q) { if (getenv("BOT_DEBUG")) printf("  short of %s\n", on_items[d.hw[sl]].name); ok = 0; }
        cost += game_price(&g, d.hw[sl], 0, -1) * (int32_t)q;
      }
      if (!ok || (int64_t)cost > (int64_t)g.s.money * 95 / 100) break;
      for (k = 0; k < 7 && ok; ++k) {
        uint8_t sl = node_slots[k];
        uint32_t q = (sl == SL_PSU || sl == SL_BOARD || sl == SL_COOL) ? 1u : d.n[sl];
        ok = buy_item(&g, d.hw[sl], q);
        if (!ok && getenv("BOT_DEBUG")) printf("  buy failed: %s x%u (%s)\n", on_items[d.hw[sl]].name, q, g.msg);
      }
      if (!ok) break;
      g.s.design = d;
      game_eval(&g);
      if (g.ev.rack_need > g.s.inv[d.hw[SL_RACK]]) buy_item(&g, d.hw[SL_RACK], 1);
      if (g.ev.ndiag && has_diag(&g.ev, DG_PORTS)) buy_item(&g, d.hw[SL_SWITCH], 2);
    }
    g.s.design = d;
    hpc_fix_design(&g.s.design);
    game_eval(&g);
    game_travel_apply(&g);
    if (g.s.last_top && first < 0) first = city;
    if (g.s.last_top && (!best || g.s.last_top < best)) best = g.s.last_top;
    if (getenv("BOT_DEBUG")) { int k; printf("  diag:"); for (k = 0; k < g.ev.ndiag; ++k) printf(" %d", g.ev.diag[k]); printf(" limit slot %d parts %u racks %u need %u\n", g.ev.limit_slot, g.ev.node_limit_by_parts, g.ev.racks, g.ev.rack_need); }
    printf("game-bot: %-10s nodes %4u Rmax %9u cTF (#500 %9u) rank %3u green %3u money %ld\n",
           on_cities[city].name, g.ev.nodes, g.ev.rmax_ctf, hpc_top500_ctf((uint8_t)city, 500),
           g.s.last_top, g.s.last_green, (long)g.s.money);
  }
  printf("game-bot: first on the list at expo %d, best rank %u, score %u\n", first + 1, best, game_score(&g));
  CHECK(first >= 2 && first <= 11, "stock-limited player reaches the TOP500 between expo 3 and 12");
  return fails;
}


/* ---- rivals: CEOs, agents, temptations, knowledge, AT-Field, academics,
   retro bonus, RISC-V bonus ------------------------------------------------- */
static Npc *agent_of(int f) {
  int k;
  for (k = 0; k < g.nnpc; ++k) if (g.npc[k].rival == f && !g.npc[k].boss) return &g.npc[k];
  return 0;
}
static void park_npcs(void) {  /* everybody far away and calm */
  int k;
  for (k = 0; k < g.nnpc; ++k) { g.npc[k].x = 4 * 16 * 16; g.npc[k].y = 4 * 16 * 16; g.npc[k].wait = 250; g.npc[k].fire = 250; }
  memset(g.shot, 0, sizeof(g.shot));
}
static int rivals(void) {
  int k, f, ceos = 0, factions = 0, allies = 0;
  game_init(&g, 5);
  game_new(&g);
  game_start_city(&g, 12);
  g.mode = MODE_EXPO;
  for (k = 0; k < g.nnpc; ++k) { ceos += g.npc[k].boss; factions |= 1 << g.npc[k].rival; allies += g.npc[k].ally != 0; }
  CHECK(ceos == 4 && g.ceo_left == 4, "Hamburg has the four CEOs");
  CHECK((factions & 30) == 30, "four factions in Hamburg");
  CHECK(allies >= 1, "academics in the hall");
  for (f = 1; f < FACTION_COUNT; ++f) {
    const Booth *b = &g.world.booth[g.world.evil[f]];
    CHECK(on_brands[b->brand].kind == BRAND_EVIL && b->brand == BRAND_EVIL0 + f - 1, "each rival company has a booth");
  }
  for (k = 0; k < 13; ++k) {
    int j, n = 0;
    game_start_city(&g, (uint8_t)k);
    for (j = 0; j < g.nnpc; ++j) n += g.npc[j].boss;
    CHECK(n >= 1, "every expo has at least one CEO boss");
  }
  game_start_city(&g, 12);
  g.mode = MODE_EXPO;
  /* contact effects, one per company */
  for (f = FACTION_EMPIRE; f <= FACTION_ACIDGREEN; ++f) {
    Npc *n = agent_of(f);
    uint16_t gpu_before = g.price_idx[item("TF-900")], new_before = g.price_idx[item("XDR-800 IB HCA")];
    uint32_t clock_before;
    CHECK(n != 0, "agent of the faction");
    if (!n) continue;
    park_npcs();
    g.s.design.sw[LY_OS] = item("Rocky Linux"); g.s.inv[item("Rocky Linux")] = 1;
    g.stun = 0; g.boon_str = 0; g.shield_t = 0;
    clock_before = g.clock_ms;
    n->wait = 0; n->stun = 0; n->fire = 250;
    n->x = g.px + 30 * 16; n->y = g.py;   /* 30 px to the right: it must chase */
    step(&g, 0, 40);
    if (f == FACTION_EMPIRE) CHECK(g.s.inv[item("Rocky Linux")] == 0, "Empire closes an installed package");
    if (f == FACTION_CLOUD) CHECK(g.clock_ms > clock_before + 1800000u, "Cloud pitch costs time");
    if (f == FACTION_SKAINET) CHECK(g.price_idx[item("TF-900")] > gpu_before + 100, "skAInet inflates AI chips");
    if (f == FACTION_ACIDGREEN) CHECK(g.price_idx[item("XDR-800 IB HCA")] > new_before + 100, "AcidGreen marks up the newest parts");
    step(&g, 0, 60);
  }
  /* a money temptation hits; the AT-Field stops the next one */
  {
    Npc *n = agent_of(FACTION_SKAINET);
    uint16_t before;
    park_npcs();
    g.stun = 0; g.boon_str = 0; g.shield_t = 0; g.shield_cd = 0;
    n->x = g.px + 60 * 16; n->y = g.py; n->wait = 0; n->stun = 0; n->fire = 0;
    before = g.price_idx[item("TF-900")];
    step(&g, 0, 1);
    for (k = 0, f = 0; k < SHOT_MAX; ++k) f += g.shot[k].life && g.shot[k].kind >= SHOT_COIN;
    CHECK(f >= 1, "agents throw money temptations");
    n->wait = 250; n->x = g.px + 200 * 16;
    step(&g, 0, 30);
    CHECK(g.price_idx[item("TF-900")] > before, "a temptation that hits has its effect");
    park_npcs();
    step(&g, 0, 30);
    g.stun = 0;
    n->x = g.px + 60 * 16; n->y = g.py; n->wait = 0; n->stun = 0; n->fire = 0;
    step(&g, 0, 1);
    n->wait = 250; n->x = g.px + 200 * 16;
    tap(&g, IN_B);
    CHECK(g.shield_t > 0 && g.shield_cd > 0, "B raises the AT-Field");
    before = g.price_idx[item("TF-900")];
    step(&g, 0, 30);
    CHECK(g.price_idx[item("TF-900")] == before, "the AT-Field stops temptations");
    step(&g, 0, 260);
  }
  /* A throws knowledge: an agent goes open after two hits */
  {
    Npc *n = agent_of(FACTION_CLOUD);
    park_npcs();
    g.stun = 0; g.pdir = 3; g.fire_cd = 0; g.boon_str = 300;
    n->x = g.px + 40 * 16; n->y = g.py; n->wait = 250; n->stun = 0; n->hp = 2;
    tap(&g, IN_A); step(&g, 0, 20);
    CHECK(n->hp == 1, "knowledge hits an agent");
    n->x = g.px + 40 * 16; n->y = g.py; n->stun = 0;
    tap(&g, IN_A); step(&g, 0, 20);
    CHECK(n->rival == FACTION_NONE, "a taught agent goes open source");
  }
  /* a CEO taught enough: grant and conversion */
  {
    int32_t money = g.s.money;
    Npc *n = 0;
    for (k = 0; k < g.nnpc; ++k) if (g.npc[k].boss) { n = &g.npc[k]; break; }
    park_npcs();
    g.fire_cd = 0; g.pdir = 3;
    n->x = g.px + 40 * 16; n->y = g.py; n->hp = 1; n->stun = 0;
    tap(&g, IN_A); step(&g, 0, 20);
    CHECK(g.ceo_left == 3, "a CEO can be defeated");
    CHECK(g.s.money > money, "defeating a CEO pays a grant");
  }
  /* an academic helps */
  {
    Npc *n = 0;
    uint8_t xp = g.s.xp;
    for (k = 0; k < g.nnpc; ++k) if (g.npc[k].ally) { n = &g.npc[k]; break; }
    park_npcs();
    g.boon_know = g.boon_insp = g.boon_str = 0;
    n->x = g.px + 30 * 16; n->y = g.py; n->wait = 0; n->stun = 0; n->fire = 0;
    step(&g, 0, 40);
    CHECK(g.boon_know || g.boon_insp || g.boon_str || g.s.xp > xp, "academics give a boon");
  }
  /* the hidden PRG32 pad in Hamburg */
  {
    int32_t money = g.s.money;
    CHECK(g.retro_id == RETRO_COUNT - 1, "the PRG32 pad is hidden in Hamburg");
    park_npcs();
    g.px = (g.retro_x * 16 + 8) * 16; g.py = (g.retro_y * 16 + 10) * 16;
    step(&g, 0, 2);
    CHECK(g.s.retro >> (RETRO_COUNT - 1) & 1, "the retro bonus can be found");
    CHECK(g.s.money >= money + 100000, "the PRG32 pad pays its bonus");
  }
  /* he-nerds and she-nerds, and the spies: a spy agent, swallows and ravens */
  {
    int c, she = 0, people = 0, spies[4] = {0, 0, 0, 0}, swallow_she = 1, raven_he = 1, boss_she = 0;
    Npc *sp = 0, *ceo = 0;
    for (c = 0; c < CITY_COUNT; ++c) {
      game_start_city(&g, (uint8_t)c);
      for (k = 0; k < g.nnpc; ++k) {
        const Npc *n = &g.npc[k];
        people++; she += n->she; spies[n->spy]++;
        if (n->spy == SPY_SWALLOW) swallow_she &= n->she;
        if (n->spy == SPY_RAVEN) raven_he &= !n->she;
        if (n->boss && c == CITY_COUNT - 1) boss_she += n->she;
      }
    }
    printf("rivals: %d she-nerds of %d people; spies %d agents, %d swallows, %d ravens\n", she, people, spies[1], spies[2], spies[3]);
    CHECK(she * 10 >= people * 4 && she * 10 <= people * 6, "people are about half she-nerds");
    CHECK(boss_she == 2, "two of the four CEOs are she-bosses");
    CHECK(spies[1] && spies[2] && spies[3], "spy agents, swallows and ravens walk the halls");
    CHECK(swallow_she && raven_he, "swallows are she-spies, ravens he-spies");
    /* a honey trap: the spy reaches the player and takes the notes */
    game_start_city(&g, 6);
    g.mode = MODE_EXPO;
    for (k = 0; k < g.nnpc; ++k) {
      if (g.npc[k].spy == SPY_SWALLOW && !sp) sp = &g.npc[k];
      if (g.npc[k].boss && !ceo) ceo = &g.npc[k];
    }
    CHECK(sp && ceo, "a swallow and a CEO in Stockholm");
    park_npcs();
    for (k = 0; k < g.nnpc; ++k) if (g.npc[k].boss) g.npc[k].hp = 1;   /* no CEO to hunt: the spy goes for the player */
    g.s.xp = 3; g.stun = 0; g.boon_str = 0; g.shield_t = 0;
    sp->x = g.px + 30 * 16; sp->y = g.py; sp->wait = 0; sp->stun = 0; sp->fire = 0; sp->hp = SPY_PLAYER;
    step(&g, 0, 40);
    CHECK(g.s.xp == 2, "a honey trap steals the tuning notes");
    /* knowledge shoos a spy */
    park_npcs();
    sp->x = g.px + 30 * 16; sp->y = g.py; sp->wait = 0; sp->stun = 0; sp->fire = 0; sp->hp = SPY_PLAYER;
    g.fire_cd = 0; g.pdir = 3; g.stun = 0;
    tap(&g, IN_A); step(&g, 0, 6);
    CHECK(sp->stun > 0 && sp->fire > 200, "knowledge shoos a spy away");
    /* a spy weakens a CEO, but never defeats one */
    park_npcs();
    ceo->hp = 5; ceo->stun = 0;
    sp->x = ceo->x + 30 * 16; sp->y = ceo->y; sp->wait = 0; sp->stun = 0; sp->fire = 0; sp->hp = (uint8_t)(ceo - g.npc);
    step(&g, 0, 40);
    CHECK(ceo->hp < 5 && ceo->hp >= 1 && g.ceo_left == g.ceo_total, "a spy weakens a CEO without defeating them");
    /* the player's choice on the title */
    game_init(&g, 9);
    tap(&g, IN_RIGHT);
    CHECK(g.she == 1 && g.cur == 0, "LEFT/RIGHT on the title picks the other nerd");
    tap(&g, IN_A);
    CHECK(g.s.player_she == 1 && g.mode == MODE_INTRO, "a new game starts with the nerd picked");
  }
  /* RISC-V bonus in the cluster model */
  {
    Design d = design_cpu(), r = design_cpu();
    uint16_t inv[ITEM_MAX];
    Eval e, e2;
    inv_for(inv, &d, 8);
    hpc_evaluate(&d, inv, 0, &e);
    r.hw[SL_BOARD] = item("SK-RV1"); r.hw[SL_CPU] = item("RV-48 Spark"); r.n[SL_CPU] = 1; r.n[SL_RAM] = 8;
    r.hw[SL_RAM] = item("32GB DDR5-4800");
    inv_for(inv, &r, 8);
    hpc_evaluate(&r, inv, 0, &e2);
    printf("rivals: RISC-V node rent %u c/h, bonus %u%%, Rmax %u cTF\n", e2.income_h, e2.rv_pct, e2.rmax_ctf);
    CHECK(e.rv_pct == 0 && e2.rv_pct >= 20, "RISC-V parts earn the open-ISA bonus");
    CHECK(has_diag(&e2, DG_RISCV), "the report explains the RISC-V bonus");
    CHECK(e2.ok && e2.rmax_ctf > 0, "a RISC-V cluster runs HPL");
  }
  printf("rivals: %s\n", fails ? "FAILED" : "ok");
  return fails;
}

/* ---- screenshots ------------------------------------------------------------- */
static void write_ppm(const char *dir, const char *name) {
  char path[512];
  FILE *f;
  int i;
  render(&g);
  snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
  f = fopen(path, "wb");
  if (!f) { perror(path); exit(1); }
  fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
  for (i = 0; i < SCR_W * SCR_H; ++i) fwrite(&on_palette_rgb[fb[i] * 3], 1, 3, f);
  fclose(f);
}

static void give_cluster(Game *gm, int nodes) {
  Design d = design_cpu();
  d.hw[SL_PSU] = item("PS-5400 Titanium");
  d.hw[SL_COOL] = item("ColdPlate DLC");
  d.hw[SL_ACCEL] = item("TF-100"); d.n[SL_ACCEL] = 4;
  d.sw[LY_RUNTIME] = item("ROCm");
  d.sw[LY_FS] = item("Lustre");
  d.hw[SL_STORAGE] = item("PV-200 Disk");
  inv_for(gm->s.inv, &d, (uint32_t)nodes);
  gm->s.design = d;
  gm->s.inv[item("Debian")] = 1;
  gm->s.inv[item("Spack")] = 1;
  gm->s.inv[item("Q-Core 9664")] = 2;
  gm->s.inv[item("64GB DDR5-5600")] = 32;
  game_eval(gm);
}

static int shots(const char *dir) {
  int i;
  game_init(&g, 42);
  gfx_init();
  step(&g, 0, 30);
  write_ppm(dir, "01_title");
  tap(&g, IN_A); /* new game */
  step(&g, 0, 40);
  write_ppm(dir, "02_intro");
  tap(&g, IN_A);
  step(&g, IN_UP, 40);
  step(&g, IN_RIGHT, 30);
  step(&g, 0, 10);
  write_ppm(dir, "03_expo");
  /* walk to the first booth with stock and open it */
  for (i = 0; i < g.world.nbooth; ++i) {
    const Booth *b = &g.world.booth[i];
    if (b->brand == 9 && b->nitems >= 2) {
      g.px = (b->x * 16 + 40) * 16; g.py = (b->y * 16 + 4 * 16 + 14) * 16; g.pdir = 1;
      break;
    }
  }
  step(&g, 0, 2);
  {
    int32_t cx = g.px / 16 - SCR_W / 2, cy = g.py / 16 - SCR_H / 2;
    g.cam_x = cx < 0 ? 0 : cx > MAP_W * 16 - SCR_W ? MAP_W * 16 - SCR_W : cx;
    g.cam_y = cy < 0 ? 0 : cy > MAP_H * 16 - SCR_H ? MAP_H * 16 - SCR_H : cy;
  }
  step(&g, 0, 2);
  write_ppm(dir, "04_booth");
  printf("shots: before shop px %d py %d mode %d dir %d\n", g.px / 16, g.py / 16, g.mode, g.pdir);
  tap(&g, IN_A);
  printf("shots: after A mode %d\n", g.mode);
  tap(&g, IN_DOWN);
  write_ppm(dir, "05_shop");
  tap(&g, IN_B);
  give_cluster(&g, 6);
  g.key = 'b'; step(&g, 0, 2);
  tap(&g, IN_UP); tap(&g, IN_UP); tap(&g, IN_UP); tap(&g, IN_UP);
  write_ppm(dir, "06_build");
  tap(&g, IN_R);
  write_ppm(dir, "07_software");
  tap(&g, IN_R);
  write_ppm(dir, "08_report");
  tap(&g, IN_B);
  g.key = 'i'; step(&g, 0, 2);
  tap(&g, IN_DOWN); tap(&g, IN_DOWN);
  write_ppm(dir, "09_inventory");
  tap(&g, IN_B);
  /* the travel screen with a list entry */
  give_cluster(&g, 120);
  game_travel_apply(&g);
  g.mode = MODE_TRAVEL; g.mode_t = 70;
  write_ppm(dir, "10_travel");
  g.mode = MODE_TRAVEL; g.mode_t = 0;
  game_start_city(&g, 6);
  g.mode = MODE_INTRO; g.mode_t = 40;
  write_ppm(dir, "11_intro_vienna");
  game_start_city(&g, 12);
  g.mode = MODE_INTRO; g.mode_t = 40;
  write_ppm(dir, "12_intro_hamburg");
  g.mode = MODE_EXPO;
  {
    /* a staged boss fight at a rival booth: CEOs and agents throw money,
       the player throws knowledge behind the AT-Field, an academic helps */
    const Booth *eb = &g.world.booth[g.world.evil[FACTION_EMPIRE]];
    int k = 0, a = 0, ceo = 0;
    int32_t bx = (eb->x * 16 + 48) * 16, by = ((eb->y + 4) * 16 + 12) * 16;
    g.px = bx; g.py = by + 48 * 16; g.pdir = 1;
    step(&g, 0, 1);
    g.cam_x = g.px / 16 - 160; g.cam_y = g.py / 16 - 130;
    if (g.cam_x < 0) g.cam_x = 0;
    if (g.cam_x > MAP_W * 16 - SCR_W) g.cam_x = MAP_W * 16 - SCR_W;
    if (g.cam_y > MAP_H * 16 - SCR_H) g.cam_y = MAP_H * 16 - SCR_H;
    for (i = 0; i < g.nnpc; ++i) {
      Npc *n = &g.npc[i];
      n->wait = 250; n->fire = 250; n->stun = 0; n->dir = 0; n->bubble = 0;
      if (n->boss) { n->x = bx + (ceo * 44 - 66) * 16; n->y = by + (ceo & 1) * 22 * 16; ceo++; n->dir = 0; if (ceo == 1) { n->hp = (uint8_t)(n->hp_max * 2 / 3); g.boss_bar = (uint8_t)i; } }
      else if (n->rival && a < 4) { n->x = g.px + (a * 40 - 90) * 16 + (a >= 2 ? 50 * 16 : 0); n->y = g.py - 18 * 16 + (a & 1) * 12 * 16; n->dir = a < 2 ? 3 : 2; a++; }
      else if (n->ally && k < 1) { n->x = g.px - 70 * 16; n->y = g.py + 22 * 16; n->fire = 0; n->dir = 3; k++; }
      else { n->x = 2 * 16 * 16; n->y = 3 * 16 * 16; }
    }
    memset(g.shot, 0, sizeof(g.shot));
    for (i = 0; i < 6; ++i) {   /* temptations in flight, knowledge flying back */
      Shot *sh = &g.shot[i];
      sh->life = 30; sh->kind = (uint8_t)(i < 3 ? SHOT_BOOK + i : i == 3 ? SHOT_BILL : SHOT_COIN);
      sh->x = g.px + (i < 3 ? (i - 1) * 8 : (i - 4) * 50) * 16; sh->y = g.py - (i < 3 ? 34 + i * 14 : 26 + i * 3) * 16;
    }
    g.retro_id = 0; g.retro_x = (uint8_t)((g.px / 16 + 40) / 16); g.retro_y = (uint8_t)((g.py / 16) / 16);
    g.shield_t = 30; g.shield_r = (28 + 3 * 6) * 16;
    g.boon_know = 100; g.boon_insp = 100; g.s.xp = 3;
    write_ppm(dir, "13_expo_hamburg");
    g.shield_t = 0; g.retro_id = 0xFF;
    memset(g.shot, 0, sizeof(g.shot));
    g.evil_f = FACTION_ACIDGREEN; g.mode = MODE_TIP;
    write_ppm(dir, "16_rival_booth");
    g.evil_f = 0; g.mode = MODE_EXPO;
    g.retro_x = RETRO_COUNT - 1; g.retro_t = 100;
    write_ppm(dir, "17_retro_bonus");
    g.retro_t = 0;
    g.s.retro = 0xFF; g.mode = MODE_PAUSE; g.cur = 0;
    write_ppm(dir, "18_pause_shelf");
    g.mode = MODE_HELP; g.scroll = 4;
    write_ppm(dir, "19_help_fight");
    for (i = 0; i < RETRO_COUNT; ++i) {   /* every retro machine at 2x for review */
      g.mode = MODE_EXPO; g.retro_x = (uint8_t)i; g.retro_t = 100;
      if (i == 3) write_ppm(dir, "20_retro_st");
      if (i == 6) write_ppm(dir, "21_retro_compact");
    }
    g.retro_t = 0;
  }
  g.mode = MODE_HELP; g.scroll = 3;
  write_ppm(dir, "15_help_rivals");
  g.mode = MODE_EXPO;
  g.s.last_top = 37; g.s.best_top = 37; g.s.last_green = 12;
  g.mode = MODE_FINALE; g.mode_t = 330; g.reveal = 1000;
  write_ppm(dir, "14_finale");
  g.mode = MODE_HELP; g.scroll = 5;
  write_ppm(dir, "22_help_spies");
  /* a she-nerd among the spies: a swallow, a raven, a spy agent and a CEO */
  {
    int k, n = 0, ceo = 0;
    game_init(&g, 11);
    g.she = 1;
    tap(&g, IN_A);
    game_start_city(&g, 7);
    g.mode = MODE_EXPO;
    for (k = 0; k < g.nnpc; ++k) {
      Npc *q = &g.npc[k];
      q->x = 4 * 256; q->y = 4 * 256; q->wait = 250; q->fire = 250; q->bubble = 0;
      if (q->spy) { q->x = g.px + (-60 + 40 * n++) * 16; q->y = g.py - 30 * 16; q->dir = 0; q->fire = 0; if (n == 1) q->bubble = 40; }
      else if (q->boss && !ceo++) { q->x = g.px + 75 * 16; q->y = g.py - 60 * 16; q->dir = 2; }
    }
    g.mode_t = 0;
    write_ppm(dir, "23_spies");
    game_init(&g, 11);
    g.she = 1;
    write_ppm(dir, "24_title_she");
  }
  printf("shots: written to %s\n", dir);
  return 0;
}


/* ---- multiplayer: two consoles wired through the relay encoding ---------- */
static Game g2;
static void relay(Game *a, uint32_t ida, Game *b, uint32_t idb, int frames) {
  while (frames--) {
    int16_t x, y; uint16_t sp, fl; uint8_t in;
    mp_frame(a); mp_frame(b);
    mp_local(a, &x, &y, &sp, &fl, &in); mp_feed(b, ida, x, y, sp, fl, in);
    mp_local(b, &x, &y, &sp, &fl, &in); mp_feed(a, idb, x, y, sp, fl, in);
    game_step(a, 0, 33); game_step(b, 0, 33);
  }
}
static void mp_setup(Game *x, uint32_t id, uint8_t mode, uint8_t team) {
  int k;
  game_init(x, id);
  x->mp_mode = mode; x->mp_team = team; x->mp_want = 1; x->mp_id = id; x->mp_status = 2;
  game_new(x);
  x->s.seed = MP_SEED;
  game_start_city(x, 2);
  x->mode = MODE_EXPO;
  for (k = 0; k < x->nnpc; ++k) { x->npc[k].x = 3 * 256; x->npc[k].y = 3 * 256; x->npc[k].wait = 250; x->npc[k].fire = 250; x->npc[k].ally = 0; }
}
static int multiplayer(void) {
  uint32_t sum;
  /* TEAM: same halls, federated Rmax, team spirit */
  mp_setup(&g, 0x1111, MP_TEAM, 0);
  mp_setup(&g2, 0x2222, MP_TEAM, 0);
  CHECK(g.world.booth[3].brand == g2.world.booth[3].brand && g.world.evil[1] == g2.world.evil[1], "multiplayer halls are identical");
  g.ev.rmax_ctf = 123450; g2.ev.rmax_ctf = 2000000;
  g.ev_dirty = 0; g2.ev_dirty = 0;
  g2.px = g.px + 40 * 16; g2.py = g.py;
  relay(&g, 0x1111, &g2, 0x2222, 16);
  CHECK(mp_count(&g) == 2, "the peer appears");
  sum = mp_team_rmax(&g, 0);
  printf("multiplayer: team A federated Rmax %u (0.1 TF)\n", sum);
  CHECK(sum == mp_team_rmax(&g2, 0) && sum >= 212000 && sum <= 212400, "team Rmax adds up on both consoles");
  CHECK(mp_peer_at(&g, g2.px / 16, g2.py / 16, 4, 4) >= 0, "the peer is seen in the hall");
  g2.px = g.px + 6 * 16;
  g.shield_cd = 200;
  relay(&g, 0x1111, &g2, 0x2222, 8);
  CHECK(g.mp_spirit_cd > 0 && g.shield_cd < 200, "teammates share team spirit");
  /* VERSUS: knowledge stuns the opponent; the AT-Field blocks it */
  mp_setup(&g, 0x1111, MP_VERSUS, 0);
  mp_setup(&g2, 0x2222, MP_VERSUS, 0);
  g2.px = g.px + 40 * 16; g2.py = g.py;
  relay(&g, 0x1111, &g2, 0x2222, 16);
  g.pdir = 3; g.fire_cd = 0; g2.stun = 0; g2.shield_t = 0; g2.boon_str = 0;
  {
    int f, stunned = 0;
    game_step(&g, IN_A, 33);
    for (f = 0; f < 30 && !stunned; ++f) { relay(&g, 0x1111, &g2, 0x2222, 1); stunned = g2.stun > 0; }
    CHECK(stunned, "versus: knowledge stuns the opponent");
    relay(&g, 0x1111, &g2, 0x2222, 60);
    g2.stun = 0; g.fire_cd = 0; g.mp_hit_t = 0;
    relay(&g, 0x1111, &g2, 0x2222, 4);
    g2.shield_t = 45;
    game_step(&g, IN_A, 33);
    stunned = 0;
    for (f = 0; f < 30 && !stunned; ++f) { relay(&g, 0x1111, &g2, 0x2222, 1); stunned = g2.stun > 0; }
    CHECK(!stunned, "versus: the AT-Field blocks knowledge duels");
  }
  /* TEAM: no friendly fire */
  mp_setup(&g, 0x1111, MP_TEAM, 1);
  mp_setup(&g2, 0x2222, MP_TEAM, 1);
  g2.px = g.px + 40 * 16; g2.py = g.py;
  relay(&g, 0x1111, &g2, 0x2222, 16);
  g.pdir = 3; g.fire_cd = 0; g2.stun = 0;
  game_step(&g, IN_A, 33);
  relay(&g, 0x1111, &g2, 0x2222, 30);
  CHECK(g2.stun == 0, "teams: no friendly fire");
  /* peers that vanish are dropped */
  { int f; for (f = 0; f < 130; ++f) { mp_frame(&g); } }
  CHECK(mp_count(&g) == 1, "a silent peer leaves after 4 s");
  printf("multiplayer: %s\n", fails ? "FAILED" : "ok");
  return fails;
}

/* ---- layout: Game field offsets and the catalogue, for scripts/qemu_run.py ---- */
#include <stddef.h>
static int layout(void) {
  uint8_t i;
  printf("{\n \"sizeof_game\": %u, \"sizeof_booth\": %u,\n", (unsigned)sizeof(Game), (unsigned)sizeof(Booth));
#define F(name, expr) printf(" \"%s\": %u,\n", name, (unsigned)offsetof(Game, expr))
  F("mode", mode); F("frame", frame); F("mode_t", mode_t); F("px", px); F("py", py); F("pdir", pdir);
  F("cam_x", cam_x); F("cam_y", cam_y); F("cur", cur); F("cur2", cur2); F("tab", tab); F("panel", panel);
  F("carry", carry); F("scroll2", scroll2); F("qty_step", qty_step); F("shop_booth", shop_booth);
  F("city", s.city); F("money", s.money); F("inv", s.inv); F("design", s.design);
  F("nbooth", world.nbooth); F("booth", world.booth); F("offer_booth", offer_booth);
  F("ev_nodes", ev.nodes); F("ev_top", ev.top_rank); F("clock_ms", clock_ms);
  F("npc", npc); F("nnpc", nnpc); F("ceo_left", ceo_left); F("stun", stun); F("shield_cd", shield_cd);
  F("retro_id", retro_id); F("retro_x", retro_x); F("retro_y", retro_y); F("s_retro", s.retro);
  F("mp_status", mp_status); F("mp_mode", mp_mode); F("mp_team", mp_team); F("mp_id", mp_id); F("peer", peer);
  F("she", she); F("s_player_she", s.player_she);
#undef F
  printf(" \"sizeof_npc\": %u, \"npc_x\": %u, \"npc_y\": %u, \"npc_boss\": %u, \"npc_hp\": %u, \"npc_rival\": %u, \"npc_spy\": %u,\n",
         (unsigned)sizeof(Npc), (unsigned)offsetof(Npc, x), (unsigned)offsetof(Npc, y), (unsigned)offsetof(Npc, boss),
         (unsigned)offsetof(Npc, hp), (unsigned)offsetof(Npc, rival), (unsigned)offsetof(Npc, spy));
  printf(" \"sizeof_peer\": %u, \"peer_id\": %u, \"peer_x\": %u, \"peer_y\": %u, \"peer_city\": %u, \"peer_team\": %u, \"peer_she\": %u, \"mp_peers\": %u,\n",
         (unsigned)sizeof(MpPeer), (unsigned)offsetof(MpPeer, id), (unsigned)offsetof(MpPeer, x), (unsigned)offsetof(MpPeer, y),
         (unsigned)offsetof(MpPeer, city), (unsigned)offsetof(MpPeer, team), (unsigned)offsetof(MpPeer, she), (unsigned)MP_PEERS);
  printf(" \"booth_item\": %u, \"booth_stock\": %u, \"booth_nitems\": %u, \"booth_offer_left\": %u,\n",
         (unsigned)offsetof(Booth, item), (unsigned)offsetof(Booth, stock), (unsigned)offsetof(Booth, nitems),
         (unsigned)offsetof(Booth, offer_left));
  printf(" \"items\": [\n");
  for (i = 0; i < on_item_count; ++i)
    printf("  {\"name\": \"%s\", \"cat\": %u, \"brand\": %u, \"kind\": %u}%s\n", on_items[i].name, on_items[i].cat,
           on_items[i].brand, on_items[i].kind, i + 1 < on_item_count ? "," : "");
  printf(" ]\n}\n");
  return 0;
}

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: host_test smoke|model|balance|shots DIR\n"); return 2; }
  if (!strcmp(argv[1], "smoke")) return smoke();
  if (!strcmp(argv[1], "layout")) return layout();
  if (!strcmp(argv[1], "rivals")) return rivals();
  if (!strcmp(argv[1], "multiplayer")) return multiplayer();
  if (!strcmp(argv[1], "model")) return model();
  if (!strcmp(argv[1], "balance")) { int r = balance(); return r + balance_game(); }
  if (!strcmp(argv[1], "shots") && argc > 2) return shots(argv[2]);
  return 2;
}
