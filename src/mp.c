/* Multiplayer: teams or versus over the PRG32 Multiplayer Server.
 *
 * Every console runs its own game; the relay only carries each player's
 * public state, so the halls are identical because multiplayer games share
 * one world seed. The relay passes x, y, a 16-bit sprite, 16-bit flags and a
 * 7-bit input value (the server refuses more), sampled about every 50 ms:
 *
 *   x, y    feet position in the hall (x = -32768 when not in a hall)
 *   sprite  city:4 | dir:2 | moving:1 | AT-Field:1 | team:1 | versus:1 |
 *           shirt:3 | page:3
 *   flags   the page's payload, pages change every 3 frames:
 *             0  TOP500 rank:9 | CEOs taught:4 | retro machines:3
 *             1  Rmax in 0.1 TFLOP/s, low 16 bits
 *             2  Rmax high 8 bits | experience:8
 *             3  retro machines:4 (page 0 keeps 3 bits, capped at 7) | nerd look:1
 *   input   a "hit" tag (1..127) for the player our knowledge just hit, else 0
 *
 * TEAM: two teams; teammates meeting in a hall share TEAM SPIRIT (the
 * AT-Field recharges, inspiration), and a team ranks with its federated
 * Rmax (the sum of its clusters). VERSUS: every player for themself, and
 * knowledge thrown at an opponent stuns them. The bridge (prg32_cartridge.c)
 * joins the room, feeds mp_feed() and publishes mp_local(); the host tests
 * wire two Game structs together the same way. */
#include "on.h"
#include "gen/assets.h"

#define FIX 16

uint8_t mp_tag(uint32_t id) { return (uint8_t)(id % 127u + 1u); }

void mp_name(char *out, uint32_t id) {
  static const char hex[17] = "0123456789ABCDEF";
  int i;
  out[0] = 'P'; out[1] = '-';
  for (i = 0; i < 4; ++i) out[2 + i] = hex[(id >> ((3 - i) * 4)) & 15u];
  out[6] = 0;
}

int mp_opponent(const Game *g, const MpPeer *p) {
  return g->mp_mode == MP_VERSUS || (g->mp_mode == MP_TEAM && p->team != g->mp_team);
}

/* in a hall where others can meet you */
static int in_hall(const Game *g) {
  return g->mode == MODE_EXPO || g->mode == MODE_SHOP || g->mode == MODE_TIP ||
         g->mode == MODE_PAUSE || g->mode == MODE_INVENTORY || g->mode == MODE_BUILD;
}

void mp_local(const Game *g, int16_t *x, int16_t *y, uint16_t *sprite, uint16_t *flags, uint8_t *input) {
  uint32_t page = (g->frame / 3u) & 3u, rm = g->ev.rmax_ctf / 10u;
  uint32_t top = g->ev.top_rank, retro = 0, k;
  if (rm > 0xFFFFFFu) rm = 0xFFFFFFu;
  for (k = 0; k < RETRO_COUNT; ++k) retro += g->s.retro >> k & 1u;
  *x = in_hall(g) ? (int16_t)(g->px / FIX) : (int16_t)-32768;
  *y = (int16_t)(g->py / FIX);
  *sprite = (uint16_t)((g->s.city & 15u) | (g->pdir & 3u) << 4 | (g->moving ? 1u : 0u) << 6 |
                       (g->shield_t ? 1u : 0u) << 7 | (g->mp_team & 1u) << 8 |
                       (g->mp_mode == MP_VERSUS ? 1u : 0u) << 9 |
                       ((uint32_t)(g->s.player_shirt - CR_CL_BLUE) & 7u) << 10 | page << 13);
  if (page == 1) *flags = (uint16_t)(rm & 0xFFFFu);
  else if (page == 2) *flags = (uint16_t)((rm >> 16) | (uint32_t)g->s.xp << 8);
  else if (page == 3) *flags = (uint16_t)(retro | (g->s.player_she ? 16u : 0u));
  else *flags = (uint16_t)((top & 511u) | (uint32_t)(g->s.ceos > 15 ? 15 : g->s.ceos) << 9 | (retro > 7u ? 7u : retro) << 13);
  *input = g->mp_hit_t ? g->mp_hit_tag : 0;
}

/* once per frame, before the peers are fed */
void mp_frame(Game *g) {
  int i;
  for (i = 0; i < MP_PEERS; ++i) {
    MpPeer *p = &g->peer[i];
    if (!p->id) continue;
    if (++p->age > 120u) on_memset(p, 0, sizeof(*p));   /* gone for 4 s */
  }
  if (g->mp_hit_t) g->mp_hit_t--;
  if (g->mp_spirit_cd) g->mp_spirit_cd--;
}

void mp_feed(Game *g, uint32_t id, int16_t x, int16_t y, uint16_t sprite, uint16_t flags, uint8_t input) {
  int i, slot = -1;
  MpPeer *p;
  uint32_t page = sprite >> 13;
  if (!id || id == g->mp_id) return;
  for (i = 0; i < MP_PEERS; ++i) if (g->peer[i].id == id) { slot = i; break; }
  if (slot < 0) for (i = 0; i < MP_PEERS; ++i) if (!g->peer[i].id) { slot = i; on_memset(&g->peer[i], 0, sizeof(MpPeer)); break; }
  if (slot < 0) return;   /* a ninth console: the room is full for us */
  p = &g->peer[slot];
  p->id = id;
  p->age = 0;
  if (p->x != x || p->y != y) p->anim = (uint16_t)(p->anim + 33u);
  else p->anim = 0;
  p->x = x; p->y = y;
  p->city = (uint8_t)(sprite & 15u);
  p->dir = (uint8_t)(sprite >> 4 & 3u);
  p->moving = (uint8_t)(sprite >> 6 & 1u);
  p->shield = (uint8_t)(sprite >> 7 & 1u);
  p->team = (uint8_t)(sprite >> 8 & 1u);
  p->shirt = (uint8_t)(CR_CL_BLUE + (sprite >> 10 & 7u));
  if (page == 1) p->rmax = (p->rmax & 0xFF0000u) | flags;
  else if (page == 2) { p->rmax = (p->rmax & 0xFFFFu) | (uint32_t)(flags & 0xFFu) << 16; p->xp = (uint8_t)(flags >> 8); }
  else if (page == 3) { p->retro = (uint8_t)(flags & 15u); p->she = (uint8_t)(flags >> 4 & 1u); }
  else { p->top = (uint16_t)(flags & 511u); p->ceos = (uint8_t)(flags >> 9 & 15u); }
  /* a knowledge hit addressed to us */
  if (input && input != p->tag_in && input == mp_tag(g->mp_id) && mp_opponent(g, p) && g->mode == MODE_EXPO) {
    char m[48], n[8];
    if (g->shield_t || g->boon_str) {
      game_message(g, "Your AT-Field held!", K_ORANGE4);
    } else {
      g->stun = 40;
      mp_name(n, id);
      on_strcpy(m, "Out-argued by ", 48); on_strcat(m, n, 48); on_strcat(m, "!", 48);
      game_message(g, m, K_RED4);
      game_sfx(g, SFX_HIT);
    }
  }
  p->tag_in = input;
}

/* peers in my hall, close to (x, y) in pixels; -1 if none */
int mp_peer_at(const Game *g, int x, int y, int rx, int ry) {
  int i;
  for (i = 0; i < MP_PEERS; ++i) {
    const MpPeer *p = &g->peer[i];
    int dx, dy;
    if (!p->id || p->x == -32768 || p->city != g->s.city) continue;
    dx = p->x - x; dy = p->y - y;
    if (dx < rx && dx > -rx && dy < ry && dy > -ry) return i;
  }
  return -1;
}

/* my knowledge hit a peer */
int mp_hit(Game *g, int x, int y) {
  int i = mp_peer_at(g, x, y + 10, 8, 12);
  char m[48], n[8];
  if (i < 0 || !mp_opponent(g, &g->peer[i])) return 0;
  g->mp_hit_tag = mp_tag(g->peer[i].id);
  g->mp_hit_t = 12;      /* held for 400 ms, the relay samples every 50 ms */
  mp_name(n, g->peer[i].id);
  on_strcpy(m, "Knowledge duel: ", 48); on_strcat(m, n, 48); on_strcat(m, " stunned", 48);
  game_message(g, m, K_GOLD4);
  game_sfx(g, SFX_BOSSHIT);
  return 1;
}

/* teammates who meet share team spirit */
void mp_hall_step(Game *g) {
  int i;
  char m[48], n[8];
  if (g->mp_mode != MP_TEAM || g->mp_spirit_cd) return;
  i = mp_peer_at(g, g->px / FIX, g->py / FIX, 14, 10);
  if (i < 0 || mp_opponent(g, &g->peer[i])) return;
  g->shield_cd = 0;
  g->boon_insp = 300;
  g->mp_spirit_cd = 600;
  mp_name(n, g->peer[i].id);
  on_strcpy(m, "TEAM SPIRIT with ", 48); on_strcat(m, n, 48); on_strcat(m, "!", 48);
  game_message(g, m, K_GREEN4);
  game_sfx(g, SFX_RANK);
}

/* federated team Rmax in 0.1 TFLOP/s, me included */
uint32_t mp_team_rmax(const Game *g, uint8_t team) {
  uint32_t s = g->mp_team == team ? g->ev.rmax_ctf / 10u : 0u;
  int i;
  for (i = 0; i < MP_PEERS; ++i) if (g->peer[i].id && g->peer[i].team == team) s += g->peer[i].rmax;
  return s;
}

/* my place among all players by Rmax (1 = first) */
uint8_t mp_place(const Game *g) {
  uint32_t me = g->ev.rmax_ctf / 10u;
  uint8_t place = 1;
  int i;
  for (i = 0; i < MP_PEERS; ++i) if (g->peer[i].id && g->peer[i].rmax > me) place++;
  return place;
}

uint8_t mp_count(const Game *g) {
  uint8_t n = 1;
  int i;
  for (i = 0; i < MP_PEERS; ++i) n = (uint8_t)(n + (g->peer[i].id != 0));
  return n;
}
