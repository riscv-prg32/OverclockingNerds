/* Integer utilities: random numbers, 64-bit products without 64-bit
 * division (the cartridge links without libgcc), logarithms in Q8, and
 * number formatting for the UI. */
#include "on.h"

uint32_t on_rand(uint32_t *seed) {
  uint32_t x = *seed ? *seed : 0x9E3779B9u;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  *seed = x;
  return x;
}

uint32_t on_range(uint32_t *seed, uint32_t lo, uint32_t hi) {
  uint32_t span;
  if (hi <= lo) return lo;
  span = hi - lo + 1u;
  return lo + on_muldiv(on_rand(seed) >> 8, span, 1u << 24);
}

/* a*b/c with a 64-bit product held in two 32-bit words, divided by
 * shift-and-subtract: no 64-bit shifts or divisions (no libgcc helpers). */
uint32_t on_muldiv(uint32_t a, uint32_t b, uint32_t c) {
  uint32_t al = a & 0xFFFFu, ah = a >> 16, bl = b & 0xFFFFu, bh = b >> 16;
  uint32_t ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
  uint32_t mid = (ll >> 16) + (lh & 0xFFFFu) + (hl & 0xFFFFu);
  uint32_t lo = (ll & 0xFFFFu) | (mid << 16);
  uint32_t hi = hh + (lh >> 16) + (hl >> 16) + (mid >> 16);
  uint32_t q = 0, r = 0;
  int i;
  if (c == 0) return 0xFFFFFFFFu;
  if (hi == 0) return lo / c;
  if (hi >= c) return 0xFFFFFFFFu; /* the quotient needs more than 32 bits */
  r = hi;
  for (i = 31; i >= 0; --i) {
    uint32_t top = r >> 31;
    r = (r << 1) | ((lo >> i) & 1u);
    if (top || r >= c) { r -= c; q |= 1u << i; }
  }
  return q;
}

/* 256*log2(v): integer part from the top bit, fraction from a 17-entry
 * table of log2(1 + i/16) interpolated linearly. */
static const uint8_t log_tab[17] = {0, 22, 44, 63, 82, 100, 118, 134, 150,
                                    165, 179, 193, 207, 220, 232, 244, 255};
uint32_t on_log2q8(uint32_t v) {
  int e = 0;
  uint32_t m, i, f, lo, hi;
  if (v == 0) return 0;
  while ((v >> e) > 1u) e++;
  /* mantissa in Q12: 4096 .. 8191 */
  m = e >= 12 ? v >> (e - 12) : v << (12 - e);
  m -= 4096u;
  i = m >> 8;
  f = m & 255u;
  lo = log_tab[i];
  hi = (i < 16) ? log_tab[i + 1] : 256u;
  if (i == 15) hi = 256u;
  return (uint32_t)e * 256u + lo + (((hi - lo) * f) >> 8);
}

uint32_t on_exp2q8(uint32_t q) {
  uint32_t e = q >> 8, f = q & 255u, lo = 0, i;
  uint32_t mant;
  /* inverse of the table: find i with log_tab[i] <= f */
  for (i = 0; i < 16; ++i)
    if (log_tab[i + 1] > f || (i == 15)) { lo = i; break; }
  {
    uint32_t a = log_tab[lo], b = (lo == 15) ? 256u : log_tab[lo + 1];
    uint32_t frac = b > a ? ((f - a) * 256u) / (b - a) : 0;
    mant = 4096u + lo * 256u + frac; /* Q12 */
  }
  if (e >= 12) {
    if (e - 12 >= 20) return 0xFFFFFFFFu;
    return mant << (e - 12);
  }
  return mant >> (12 - e);
}

int on_strlen(const char *s) {
  int n = 0;
  while (s[n]) n++;
  return n;
}

void on_strcpy(char *d, const char *s, int cap) {
  int i = 0;
  while (s[i] && i < cap - 1) { d[i] = s[i]; i++; }
  d[i] = 0;
}

void on_strcat(char *d, const char *s, int cap) {
  int n = on_strlen(d);
  on_strcpy(d + n, s, cap - n);
}

int on_fmt_u(char *out, uint32_t v) {
  char tmp[11];
  int n = 0, i;
  do { tmp[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
  for (i = 0; i < n; ++i) out[i] = tmp[n - 1 - i];
  out[n] = 0;
  return n;
}

/* v in hundredths -> "12.34" */
void on_fmt_fix2(char *out, uint32_t v100) {
  int n = on_fmt_u(out, v100 / 100u);
  out[n] = '.';
  out[n + 1] = (char)('0' + (v100 / 10u) % 10u);
  out[n + 2] = (char)('0' + v100 % 10u);
  out[n + 3] = 0;
}

static void fmt_fix1(char *out, uint32_t v10) {
  int n = on_fmt_u(out, v10 / 10u);
  out[n] = '.';
  out[n + 1] = (char)('0' + v10 % 10u);
  out[n + 2] = 0;
}

/* scaled value with 3 significant digits and a unit suffix */
static void fmt_sig(char *out, uint32_t v, uint32_t unit, const char *suffix) {
  /* v / unit with two, one or zero decimals */
  uint32_t whole = v / unit;
  if (whole < 10u) on_fmt_fix2(out, on_muldiv(v, 100u, unit));
  else if (whole < 100u) fmt_fix1(out, on_muldiv(v, 10u, unit));
  else on_fmt_u(out, whole);
  on_strcat(out, suffix, 24);
}

void on_fmt_money(char *out, int32_t v) {
  uint32_t a;
  int n = 0;
  if (v < 0) { out[n++] = '-'; a = (uint32_t)(-(v + 1)) + 1u; } else a = (uint32_t)v;
  out[n++] = 0x7f;
  out[n] = 0;
  if (a < 10000u) on_fmt_u(out + n, a);
  else if (a < 1000000u) fmt_sig(out + n, a, 1000u, "K");
  else if (a < 1000000000u) fmt_sig(out + n, a, 1000000u, "M");
  else fmt_sig(out + n, a, 1000000000u, "B");
}

void on_fmt_flops(char *out, uint32_t ctf) {
  /* ctf: hundredths of a TFLOP/s */
  if (ctf < 100000u) fmt_sig(out, ctf, 100u, " TF");
  else if (ctf < 100000000u) fmt_sig(out, ctf, 100000u, " PF");
  else fmt_sig(out, ctf, 100000000u, " EF");
}

void on_fmt_watts(char *out, uint32_t w) {
  if (w < 1000u) { on_fmt_u(out, w); on_strcat(out, " W", 24); }
  else if (w < 1000000u) fmt_sig(out, w, 1000u, " kW");
  else fmt_sig(out, w, 1000000u, " MW");
}

void on_memset(void *p, int v, size_t n) {
  uint8_t *q = (uint8_t *)p;
  while (n--) *q++ = (uint8_t)v;
}

void on_memcpy(void *d, const void *s, size_t n) {
  uint8_t *a = (uint8_t *)d;
  const uint8_t *b = (const uint8_t *)s;
  while (n--) *a++ = *b++;
}

/* Text tables are pools of NUL-separated strings (no padding, no pointers). */
const char *on_str(const char *p, unsigned i) {
  while (i--) { while (*p) p++; p++; }
  return p;
}
