/* The cluster model: what a design and an inventory make, and how it ranks.
 *
 * The rules follow how real clusters behave (see docs/HPC_MODEL.md):
 *  - Rpeak = sockets x cores x clock x FP64 FLOPs/cycle + accelerator FP64;
 *  - HPL (the TOP500 benchmark) reaches a fraction of Rpeak that depends on
 *    BLAS, memory, cooling, the interconnect and the MPI stack;
 *  - power is the DC load over the PSU efficiency, times nodes, plus the
 *    switches and storage; Green500 = Rmax / power; PUE only affects cost;
 *  - accelerators need the runtime of their programming API, NPUs have no
 *    FP64 at all, a multi-node job needs NICs, a switch of the same fabric
 *    with enough ports (leaf-spine fat tree) and MPI;
 *  - renting needs a scheduler; a parallel file system, scientific libraries
 *    and user environment tools raise utilisation.
 * All arithmetic is 32-bit integer (on_muldiv for wide products). */
#include "on.h"

#define IT(id) (&on_items[(id)])

uint8_t hpc_slot_for_item(uint8_t id) {
  switch (on_items[id].cat) {
    case CAT_RACK: return SL_RACK;
    case CAT_PSU: return SL_PSU;
    case CAT_BOARD: return SL_BOARD;
    case CAT_COOL: return SL_COOL;
    case CAT_CPU: return SL_CPU;
    case CAT_RAM: return SL_RAM;
    case CAT_GPU: case CAT_NPU: case CAT_FPGA: return SL_ACCEL;
    case CAT_NIC: return SL_NIC;
    case CAT_SWITCH: return SL_SWITCH;
    case CAT_STORAGE: return SL_STORAGE;
    default: return 0xFF;
  }
}

uint8_t hpc_place_hw(const Design *d, uint8_t slot, uint8_t id) {
  const Item *it;
  if (id >= on_item_count || hpc_slot_for_item(id) != slot) return PL_WRONG_SLOT;
  it = IT(id);
  switch (slot) {
    case SL_RACK: return PL_OK;
    case SL_PSU: case SL_BOARD:
      return d->hw[SL_RACK] == NOITEM ? PL_NEED_RACK : PL_OK;
    case SL_COOL: case SL_NIC:
      return d->hw[SL_BOARD] == NOITEM ? PL_NEED_BOARD : PL_OK;
    case SL_CPU:
      if (d->hw[SL_BOARD] == NOITEM) return PL_NEED_BOARD;
      return IT(d->hw[SL_BOARD])->kind != it->kind ? PL_SOCKET : PL_OK;
    case SL_RAM:
      if (d->hw[SL_BOARD] == NOITEM) return PL_NEED_BOARD;
      return (IT(d->hw[SL_BOARD])->d >> 8) != it->kind ? PL_RAMTYPE : PL_OK;
    case SL_ACCEL:
      if (d->hw[SL_BOARD] == NOITEM) return PL_NEED_BOARD;
      if (IT(d->hw[SL_BOARD])->c == 0) return PL_NO_PCIE;
      return d->hw[SL_CPU] == NOITEM ? PL_NEED_CPU : PL_OK;
    case SL_SWITCH:
      if (d->hw[SL_NIC] == NOITEM) return PL_NEED_NIC;
      return IT(d->hw[SL_NIC])->kind != it->kind ? PL_FABRIC : PL_OK;
    case SL_STORAGE:
      return d->hw[SL_SWITCH] == NOITEM ? PL_NEED_SWITCH : PL_OK;
    default: return PL_WRONG_SLOT;
  }
}

uint8_t hpc_place_sw(const Design *d, uint8_t layer, uint8_t id) {
  const Item *it;
  uint16_t m;
  int need_mpi, need_blas;
  if (id >= on_item_count || on_items[id].cat != CAT_SW || on_items[id].kind != layer)
    return PL_WRONG_SLOT;
  it = IT(id);
  m = it->a;
  if (layer != LY_OS && d->sw[LY_OS] == NOITEM) return PL_NEED_OS;
  need_mpi = (m & (1u << LY_MPI)) && d->sw[LY_MPI] == NOITEM;
  need_blas = (m & (1u << LY_BLAS)) && d->sw[LY_BLAS] == NOITEM;
  if (need_mpi && need_blas) return PL_NEED_MPI_BLAS;
  if (need_mpi) return PL_NEED_MPI;
  if (need_blas) return PL_NEED_BLAS;
  return PL_OK;
}

uint8_t hpc_count_max(const Design *d, uint8_t slot) {
  const Item *b = d->hw[SL_BOARD] != NOITEM ? IT(d->hw[SL_BOARD]) : 0;
  switch (slot) {
    case SL_CPU: return b ? (uint8_t)b->a : 1;
    case SL_RAM: return b ? (uint8_t)b->b : 1;
    case SL_ACCEL: return b ? (uint8_t)b->c : 1;
    case SL_NIC: return 2;
    case SL_STORAGE: return 16;
    case SL_SWITCH: return 1;
    default: return 1;
  }
}

void hpc_fix_design(Design *d) {
  int changed = 1, guard = 0;
  uint8_t s, l;
  while (changed && guard++ < 8) {
    Design probe;
    changed = 0;
    for (s = 0; s < SL_COUNT; ++s) {
      if (d->hw[s] == NOITEM) continue;
      probe = *d;
      if (hpc_place_hw(&probe, s, d->hw[s]) != PL_OK) { d->hw[s] = NOITEM; changed = 1; }
    }
    for (l = 0; l < LY_COUNT; ++l) {
      if (d->sw[l] == NOITEM) continue;
      if (hpc_place_sw(d, l, d->sw[l]) != PL_OK) { d->sw[l] = NOITEM; changed = 1; }
    }
  }
  for (s = 0; s < SL_COUNT; ++s) {
    uint8_t mx = hpc_count_max(d, s);
    if (d->n[s] < 1) d->n[s] = 1;
    if (d->n[s] > mx) d->n[s] = mx;
  }
}

/* ---- TOP500 / Green500 reference curves --------------------------------- */
/* Rmax in TFLOP/s by rank for the June 2027 list, growing 11% a list. */
static const uint16_t top_rank_a[10] = {1, 2, 5, 10, 20, 50, 100, 200, 300, 500};
static const uint32_t top_tf_a[10] = {2400000u, 1900000u, 700000u, 350000u, 150000u,
                                      45000u, 20000u, 9500u, 6000u, 3600u};
/* GFLOPS/W x 100 by Green500 rank, growing 6% a list. */
static const uint16_t green_rank_a[9] = {1, 5, 10, 25, 50, 100, 200, 300, 500};
static const uint32_t green_a[9] = {7500u, 6800u, 6200u, 5500u, 4200u, 2500u, 1200u, 700u, 250u};

static uint32_t grow(uint32_t v, uint8_t lists, uint32_t pct) {
  uint8_t i;
  for (i = 0; i < lists; ++i) v = on_muldiv(v, 100u + pct, 100u);
  return v;
}

static uint16_t rank_lookup(const uint16_t *ranks, const uint32_t *vals, int n,
                            uint8_t lists, uint32_t pct, uint32_t v) {
  int i;
  if (v == 0) return 0;
  if (v >= grow(vals[0], lists, pct)) return 1;
  for (i = 0; i + 1 < n; ++i) {
    uint32_t v0 = grow(vals[i], lists, pct), v1 = grow(vals[i + 1], lists, pct);
    if (v < v0 && v >= v1) {
      uint32_t l0 = on_log2q8(v0), l1 = on_log2q8(v1), lv = on_log2q8(v);
      uint32_t span = l0 > l1 ? l0 - l1 : 1u;
      uint32_t off = on_muldiv(ranks[i + 1] - ranks[i], l0 > lv ? l0 - lv : 0u, span);
      uint32_t r = ranks[i] + off;
      if (r < 1u) r = 1u;
      if (r > ranks[n - 1]) r = ranks[n - 1];
      return (uint16_t)r;
    }
  }
  return 0; /* below the last entry */
}

uint16_t hpc_top500_rank(uint8_t list, uint32_t rmax_ctf) {
  return rank_lookup(top_rank_a, top_tf_a, 10, list, 11u, rmax_ctf / 100u);
}

uint16_t hpc_green500_rank(uint8_t list, uint32_t gfw_x100) {
  return rank_lookup(green_rank_a, green_a, 9, list, 6u, gfw_x100);
}

uint32_t hpc_top500_ctf(uint8_t list, uint16_t rank) {
  int i;
  for (i = 0; i + 1 < 10; ++i) {
    if (rank >= top_rank_a[i] && rank <= top_rank_a[i + 1]) {
      uint32_t v0 = grow(top_tf_a[i], list, 11u), v1 = grow(top_tf_a[i + 1], list, 11u);
      uint32_t l0 = on_log2q8(v0), l1 = on_log2q8(v1);
      uint32_t lv = l0 - on_muldiv(l0 - l1, rank - top_rank_a[i], top_rank_a[i + 1] - top_rank_a[i]);
      uint32_t tf = on_exp2q8(lv);
      return tf > 42000000u ? 0xFFFFFFFFu : tf * 100u;
    }
  }
  return grow(top_tf_a[0], list, 11u) * 100u;
}

/* ---- evaluation ---------------------------------------------------------- */
static void diag(Eval *e, uint8_t code) {
  uint8_t i;
  for (i = 0; i < e->ndiag; ++i) if (e->diag[i] == code) return;
  if (e->ndiag < DIAG_MAX) e->diag[e->ndiag++] = code;
}

static uint32_t pm(uint32_t v, uint32_t permille) { return on_muldiv(v, permille, 1000u); }

void hpc_evaluate(const Design *d, const uint16_t *inv, uint8_t list, Eval *e) {
  const Item *rack, *psu, *board, *cool, *cpu, *ram, *acc, *nic, *sw, *sto;
  uint32_t nodes_parts = 0xFFFFFFFFu, n, i;
  uint32_t cpu_gf = 0, acc_gf = 0, dc_w, wall_w, cores, mem_gb, hbm_gb;
  uint32_t cpu_eff, acc_eff, node_hpl, thermal = 1000u, netf = 1000u, bwf = 1000u;
  uint32_t n_hpl, n_net, util, per_rack, rack_kw, racks, storage_n = 0;
  int acc_active = 0, gpu_like;
  uint8_t s, sev_max = 0;

  on_memset(e, 0, sizeof(*e));
  e->pue_x100 = 100;
#define GET(slot) (d->hw[slot] != NOITEM ? IT(d->hw[slot]) : (const Item *)0)
  rack = GET(SL_RACK); psu = GET(SL_PSU); board = GET(SL_BOARD); cool = GET(SL_COOL);
  cpu = GET(SL_CPU); ram = GET(SL_RAM); acc = GET(SL_ACCEL); nic = GET(SL_NIC);
  sw = GET(SL_SWITCH); sto = GET(SL_STORAGE);
#undef GET
  if (!rack) diag(e, DG_NO_RACK);
  if (!board) diag(e, DG_NO_BOARD);
  if (!psu) diag(e, DG_NO_PSU);
  if (!cool) diag(e, DG_NO_COOL);
  if (!cpu) diag(e, DG_NO_CPU);
  if (!ram) diag(e, DG_NO_RAM);
  if (d->sw[LY_OS] == NOITEM) diag(e, DG_NO_OS);
  if (!rack || !board || !psu || !cool || !cpu || !ram || d->sw[LY_OS] == NOITEM) {
    e->ok = 0;
    return;
  }
  /* how many complete nodes the inventory allows */
  {
    static const uint8_t node_slots[7] = {SL_BOARD, SL_PSU, SL_COOL, SL_CPU, SL_RAM, SL_ACCEL, SL_NIC};
    for (i = 0; i < 7; ++i) {
      uint8_t sl = node_slots[i];
      uint32_t need, have;
      if (d->hw[sl] == NOITEM) continue;
      need = (sl == SL_BOARD || sl == SL_PSU || sl == SL_COOL) ? 1u : d->n[sl];
      have = inv[d->hw[sl]] / (need ? need : 1u);
      if (have < nodes_parts) { nodes_parts = have; e->limit_slot = sl; }
    }
  }
  e->node_limit_by_parts = nodes_parts;

  /* one node */
  cores = (uint32_t)d->n[SL_CPU] * cpu->a;
  cpu_gf = on_muldiv(cores * cpu->c, cpu->b, 1000u);
  mem_gb = (uint32_t)d->n[SL_RAM] * ram->a;
  hbm_gb = 0;
  gpu_like = acc && acc->cat != CAT_NPU;
  if (acc) {
    uint8_t rt = d->sw[LY_RUNTIME];
    if (rt == NOITEM) diag(e, DG_GPU_NO_RT);
    else if (IT(rt)->c != acc->kind) diag(e, DG_RT_MISMATCH);
    else acc_active = 1;
    if (acc->cat == CAT_NPU) diag(e, DG_NPU_NO_FP64);
    if (acc_active) {
      acc_gf = (uint32_t)d->n[SL_ACCEL] * acc->a * 100u;
      e->ai_tf = (uint32_t)d->n[SL_ACCEL] * acc->c;
      hbm_gb = (uint32_t)d->n[SL_ACCEL] * acc->b;
    }
  }
  if (d->sw[LY_SCHED] != NOITEM && cpu) { /* CPU nodes can rent AI too, a little */ }
  e->node_gf = cpu_gf + acc_gf;

  dc_w = board->watts + (uint32_t)d->n[SL_CPU] * cpu->watts + (uint32_t)d->n[SL_RAM] * ram->watts +
         cool->watts;
  if (acc) dc_w += (uint32_t)d->n[SL_ACCEL] * acc->watts;
  if (nic) dc_w += (uint32_t)d->n[SL_NIC] * nic->watts;
  wall_w = on_muldiv(dc_w, 100u, psu->b);
  e->node_w = wall_w;
  e->pue_x100 = cool->b;
  if (dc_w > psu->a) {
    diag(e, DG_PSU_SMALL);
    e->ok = 0;
    return; /* the node does not even POST */
  }
  e->ok = 1;
  if (dc_w > cool->a) { thermal = on_muldiv(cool->a, 1000u, dc_w); diag(e, DG_THERMAL); }

  /* CPU HPL efficiency: BLAS x memory channels x memory per core */
  {
    uint32_t blas = d->sw[LY_BLAS] != NOITEM ? IT(d->sw[LY_BLAS])->b : 0u;
    uint32_t per_sock = d->n[SL_RAM] / (d->n[SL_CPU] ? d->n[SL_CPU] : 1u);
    uint32_t chf = 1000u, memf = 1000u;
    if (per_sock < cpu->d) { chf = 820u + on_muldiv(180u, per_sock, cpu->d); diag(e, DG_CHANNELS); }
    if (mem_gb < cores * 2u) { memf = 650u + on_muldiv(350u, mem_gb, cores * 2u); diag(e, DG_LOW_MEM); }
    if (d->sw[LY_BLAS] == NOITEM) diag(e, DG_NO_BLAS);
    else if (IT(d->sw[LY_BLAS])->d == SWX_REFBLAS) diag(e, DG_REF_BLAS);
    cpu_eff = pm(pm(on_muldiv(860u, blas, 100u), chf), memf);
  }
  acc_eff = 740u;
  if (acc_active && gpu_like && mem_gb < hbm_gb) { acc_eff = 660u; diag(e, DG_HOST_MEM); }
  if (acc_active && acc_gf) cpu_eff /= 2u; /* the host CPUs mostly feed the GPUs */
  if (d->sw[LY_BLAS] == NOITEM) { cpu_eff = 0; acc_eff = 0; }
  node_hpl = pm(cpu_gf, cpu_eff) + pm(acc_gf, acc_eff);
  node_hpl = pm(node_hpl, thermal);

  /* racks: rack units and power per rack */
  racks = inv[d->hw[SL_RACK]];
  rack_kw = rack->b;
  if (cool->kind == COOL_AIR && rack_kw > 30u) rack_kw = 30u;
  {
    uint32_t u = board->d & 0xFFu, by_u, by_kw;
    if (u == 0) u = 1;
    by_u = (rack->a - 2u) / u;
    by_kw = on_muldiv(rack_kw, 1000u, wall_w ? wall_w : 1u);
    per_rack = by_u < by_kw ? by_u : by_kw;
    if (by_kw < by_u) diag(e, DG_RACK_POWER);
  }
  if (per_rack == 0) per_rack = 1;
  n = nodes_parts;
  e->rack_need = (n + per_rack - 1u) / per_rack;
  if (n > racks * per_rack) { n = racks * per_rack; diag(e, DG_LIMIT_RACK); e->limit_slot = SL_RACK; }
  e->racks = racks;

  /* network */
  n_net = n;
  if (sto && sw) storage_n = d->n[SL_STORAGE] < inv[d->hw[SL_STORAGE]] ? d->n[SL_STORAGE] : inv[d->hw[SL_STORAGE]];
  if (n > 1u) {
    if (!nic) { diag(e, DG_NO_NIC); n_net = 1; }
    else if (!sw || inv[d->hw[SL_SWITCH]] == 0) { diag(e, DG_NO_SWITCH); n_net = 1; }
    else if (sw->kind != nic->kind) { diag(e, DG_FABRIC_MISMATCH); n_net = 1; }
    else {
      uint32_t S = inv[d->hw[SL_SWITCH]], P = sw->a, cap, leaves = 1, link, need_gbps, loss;
      if (S <= 1u) cap = P;
      else {
        while (leaves + 1u + (leaves + 2u) / 2u <= S) leaves++;
        cap = leaves * (P / 2u);
        if (cap < P) cap = P;
      }
      e->switches = S <= 1u ? 1u : leaves + (leaves + 1u) / 2u;
      if (n + storage_n > cap) {
        diag(e, DG_PORTS);
        n_net = cap > storage_n ? cap - storage_n : 1u;
        if (n_net > n) n_net = n;
      }
      if (sw->b < nic->a) diag(e, DG_SWITCH_SLOW);
      link = (uint32_t)(sw->b < nic->a ? sw->b : nic->a) * d->n[SL_NIC];
      need_gbps = e->node_gf / 500u; /* ~2 Gb/s per TFLOP/s */
      if (need_gbps && link < need_gbps) {
        bwf = 600u + on_muldiv(400u, link, need_gbps);
        diag(e, DG_NIC_SLOW);
      }
      if (nic->kind == FAB_IB) {
        uint8_t f = d->sw[LY_FABRIC];
        loss = f != NOITEM ? 8u : 45u;
        if (f == NOITEM) diag(e, DG_IB_NO_UCX);
      } else {
        loss = nic->a >= 400u ? (d->sw[LY_FABRIC] != NOITEM ? 16u : 24u) : 32u;
      }
      if (d->sw[LY_MPI] != NOITEM && IT(d->sw[LY_MPI])->d == SWX_MVAPICH) {
        if (nic->kind == FAB_ETH) { netf = 930u; diag(e, DG_MVAPICH_ETH); }
        else netf = 1015u;
      }
      {
        uint32_t lg = on_log2q8(n_net); /* 256 * log2(n) */
        uint32_t drop = on_muldiv(loss, lg, 256u);
        if (drop > 700u) drop = 700u;
        netf = pm(netf, 1000u - drop);
      }
    }
  }
  if (e->switches == 0 && sw && inv[d->hw[SL_SWITCH]] > 0) e->switches = 1;
  n_hpl = n_net;
  if (n_hpl > 1u && d->sw[LY_MPI] == NOITEM) { diag(e, DG_NO_MPI); n_hpl = 1; }
  if (n == 0) n_hpl = n_net = 0;

  e->nodes = n;
  e->rpeak_ctf = on_muldiv(n, e->node_gf, 10u);
  e->rmax_ctf = on_muldiv(on_muldiv(n_hpl, node_hpl, 10u), pm(netf, bwf), 1000u);
  e->ai_tf = n_net * e->ai_tf;
  if (e->rpeak_ctf) e->eff_pct10 = (uint16_t)on_muldiv(e->rmax_ctf, 1000u, e->rpeak_ctf);
  e->power_w = n * wall_w;
  if (e->switches && sw) e->power_w += e->switches * sw->watts;
  if (storage_n && sto) e->power_w += storage_n * sto->watts;
  e->facility_w = on_muldiv(e->power_w, e->pue_x100, 100u);
  if (e->power_w) e->gfw_x100 = (uint16_t)on_muldiv(e->rmax_ctf, 1000u, e->power_w);

  e->can_submit = d->sw[LY_BENCH] != NOITEM && IT(d->sw[LY_BENCH])->d == SWX_HPL && e->rmax_ctf > 0;
  if (!e->can_submit) diag(e, DG_NO_HPL);
  e->top_would = hpc_top500_rank(list, e->rmax_ctf);
  e->top_rank = e->can_submit ? e->top_would : 0;
  e->green_rank = e->top_rank ? hpc_green500_rank(list, e->gfw_x100) : 0;

  /* renting */
  util = 0;
  if (d->sw[LY_SCHED] == NOITEM) diag(e, DG_NO_SCHED);
  else {
    util = IT(d->sw[LY_SCHED])->b * 10u; /* per mille */
    if (d->sw[LY_FS] == NOITEM) { util /= 2u; diag(e, DG_NO_FS); }
    else if (!storage_n) { util /= 2u; diag(e, DG_FS_NO_STORAGE); }
    else util = on_muldiv(util, IT(d->sw[LY_FS])->b, 100u);
    if (d->sw[LY_SCILIB] != NOITEM) util = on_muldiv(util, IT(d->sw[LY_SCILIB])->b, 100u);
    if (d->sw[LY_ENV] != NOITEM) util = on_muldiv(util, IT(d->sw[LY_ENV])->b, 100u);
    if (d->sw[LY_PROV] != NOITEM) util = on_muldiv(util, IT(d->sw[LY_PROV])->b, 100u);
    else if (n > 16u) { util = pm(util, 920u); diag(e, DG_NO_PROV); }
    if (util > 980u) util = 980u;
    e->can_rent = n > 0;
  }
  e->util_pct = (uint16_t)(util / 10u);
  {
    /* cents per hour: 10 cents per FP64 TFLOP/s-hour, 0.3 cents per AI TFLOP/s-hour;
       Apptainer brings the container (AI) crowd */
    uint32_t ai_rate = 3u;
    uint32_t rent_nodes_ctf = on_muldiv(n_net, e->node_gf, 10u);
    if (d->sw[LY_ENV] != NOITEM && IT(d->sw[LY_ENV])->d == SWX_APPTAINER) ai_rate = 4u;
    rent_nodes_ctf = pm(rent_nodes_ctf, pm(thermal, bwf));
    e->income_h = on_muldiv(rent_nodes_ctf / 10u + e->ai_tf * ai_rate / 10u, util, 1000u);
    if (!e->can_rent) e->income_h = 0;
    e->cost_h = e->facility_w / 50u; /* 20 cents per kWh */
  }
  {
    /* RISC-V bonus: open-hardware research programmes fund time on open-ISA
       machines and their users port codes to them. CPU +15 %, board +5 %,
       RISC-V accelerators +10 %, a RISC-V DPU +5 %, an open stack on top +5 %. */
    uint32_t b = 0;
    const Item *c = d->hw[SL_CPU] != NOITEM ? IT(d->hw[SL_CPU]) : 0;
    if (c && (c->kind == SOCK_RV1 || c->kind == SOCK_RV2)) {
      b += 15u;
      if (d->hw[SL_BOARD] != NOITEM) b += 5u;
      if (d->hw[SL_ACCEL] != NOITEM && IT(d->hw[SL_ACCEL])->brand == c->brand) b += 10u;
      if (d->hw[SL_NIC] != NOITEM && IT(d->hw[SL_NIC])->brand == c->brand) b += 5u;
      if (d->sw[LY_OS] != NOITEM && d->sw[LY_MPI] != NOITEM && d->sw[LY_BLAS] != NOITEM) b += 5u;
    }
    e->rv_pct = (uint8_t)b;
    if (b && e->income_h) {
      e->income_h = on_muldiv(e->income_h, 100u + b, 100u);
      diag(e, DG_RISCV);
    }
  }
  for (i = 0; i < e->ndiag; ++i)
    if (on_diag_severity[e->diag[i]] > sev_max) sev_max = on_diag_severity[e->diag[i]];
  if (sev_max == 0) diag(e, DG_GOOD);
  (void)s;
}
