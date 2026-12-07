/* Strip renderer. The screen is drawn as five 320x40 strips, each into
 * on_strip (12,800 bytes instead of a 64,000-byte frame), and every draw call
 * clips to the current strip. The platform layer sends each strip to the
 * PRG32 indexed framebuffer (src/prg32_cartridge.c). Pixels are hardware
 * palette indices (0..7 and 16..230, see tools/gen_assets.py). */
#include "on.h"
#include "gen/assets.h"

uint8_t on_strip[SCR_W * STRIP_H] __attribute__((aligned(4)));
int on_clip_y0 = 0, on_clip_y1 = STRIP_H;
static uint8_t shade_lut[256];
static uint16_t eu_row[EU_H];

#define PUT(x, y, c) (on_strip[((y) - on_clip_y0) * SCR_W + (x)] = (uint8_t)(c))
#define INY(y) ((y) >= on_clip_y0 && (y) < on_clip_y1)

uint16_t gfx_key565(uint8_t i) {
  static const uint16_t named[8] = {0x0000, 0xFFFF, 0xF800, 0x07E0, 0x001F, 0xFFE0, 0x07FF, 0xF81F};
  static const uint8_t r5[6] = {1, 7, 13, 19, 25, 31}, g6[6] = {0, 13, 26, 38, 51, 63},
                       b5[6] = {0, 7, 13, 19, 25, 31};
  uint32_t v, r, g, b;
  uint16_t col;
  int k;
  if (i < 8) return named[i];
  if (i < 16 || i > 230) return 0;
  v = i - 16u;
  r = v / 36u; g = (v / 6u) % 6u; b = v % 6u;
  col = (uint16_t)((r5[r] << 11) | (g6[g] << 5) | b5[b]);
  for (k = 0; k < 8; ++k)
    if (col == named[k]) col ^= (g == 0) ? 0x0020 : 0x0001;
  return col;
}

static uint32_t lum(uint16_t c) {
  return ((c >> 11) & 31u) * 2u * 3u + ((c >> 5) & 63u) * 6u + (c & 31u) * 2u;
}

void gfx_init(void) {
  int i, j, y;
  /* shade: the nearest palette colour to 45% of each colour */
  for (i = 0; i < 256; ++i) {
    uint16_t c = on_palette565[i];
    int r = (int)((c >> 11) & 31u) * 45 / 100, g = (int)((c >> 5) & 63u) * 45 / 100,
        b = (int)(c & 31u) * 45 / 100;
    uint32_t best = 0xFFFFFFFFu;
    uint8_t bi = K_INK0;
    for (j = 16; j < 16 + ON_PAL_USED; ++j) {
      uint16_t d;
      int dr, dg, db;
      uint32_t dist;
      d = on_palette565[j];
      if (j != K_INK0 && d == 0) continue;
      dr = (int)((d >> 11) & 31u) - r; dg = ((int)((d >> 5) & 63u) - g) / 2; db = (int)(d & 31u) - b;
      dist = (uint32_t)(dr * dr * 3 + dg * dg * 4 + db * db * 2);
      if (dist < best) { best = dist; bi = (uint8_t)j; }
    }
    shade_lut[i] = bi;
  }
  /* Europe map row offsets */
  j = 0;
  for (y = 0; y < EU_H; ++y) {
    eu_row[y] = (uint16_t)j;
    while (on_europe_rle[j] != 255) j++;
    j++;
  }
  (void)lum;
}

void gfx_begin_strip(int strip) {
  on_clip_y0 = strip * STRIP_H;
  on_clip_y1 = on_clip_y0 + STRIP_H;
}

void gfx_fill(uint8_t c) { on_memset(on_strip, c, sizeof(on_strip)); }

void gfx_rect(int x, int y, int w, int h, uint8_t c) {
  int x1 = x + w, y1 = y + h, yy;
  if (x < 0) x = 0;
  if (x1 > SCR_W) x1 = SCR_W;
  if (y < on_clip_y0) y = on_clip_y0;
  if (y1 > on_clip_y1) y1 = on_clip_y1;
  if (x >= x1) return;
  for (yy = y; yy < y1; ++yy) on_memset(&on_strip[(yy - on_clip_y0) * SCR_W + x], c, (size_t)(x1 - x));
}

void gfx_frame(int x, int y, int w, int h, uint8_t c) {
  gfx_rect(x, y, w, 1, c);
  gfx_rect(x, y + h - 1, w, 1, c);
  gfx_rect(x, y, 1, h, c);
  gfx_rect(x + w - 1, y, 1, h, c);
}

void gfx_dither(int x, int y, int w, int h, uint8_t c) {
  int xx, yy;
  for (yy = y; yy < y + h; ++yy) {
    if (!INY(yy)) continue;
    for (xx = x + ((yy + x) & 1); xx < x + w; xx += 2)
      if (xx >= 0 && xx < SCR_W) PUT(xx, yy, c);
  }
}

void gfx_shade(int x, int y, int w, int h) {
  int xx, yy;
  for (yy = y; yy < y + h; ++yy) {
    uint8_t *row;
    if (!INY(yy)) continue;
    row = &on_strip[(yy - on_clip_y0) * SCR_W];
    for (xx = x < 0 ? 0 : x; xx < x + w && xx < SCR_W; ++xx) row[xx] = shade_lut[row[xx]];
  }
}

void gfx_pixel(int x, int y, uint8_t c) {
  if (x >= 0 && x < SCR_W && INY(y)) PUT(x, y, c);
}

void gfx_hline(int x0, int x1, int y, uint8_t c) {
  if (x1 < x0) { int t = x0; x0 = x1; x1 = t; }
  gfx_rect(x0, y, x1 - x0 + 1, 1, c);
}

void gfx_vline(int x, int y0, int y1, uint8_t c) {
  if (y1 < y0) { int t = y0; y0 = y1; y1 = t; }
  gfx_rect(x, y0, 1, y1 - y0 + 1, c);
}

void gfx_line(int x0, int y0, int x1, int y1, uint8_t c) {
  int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
  int dy = -(y1 > y0 ? y1 - y0 : y0 - y1), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy, guard = 0;
  for (;;) {
    gfx_pixel(x0, y0, c);
    if ((x0 == x1 && y0 == y1) || ++guard > 2000) break;
    {
      int e2 = 2 * err;
      if (e2 >= dy) { err += dy; x0 += sx; }
      if (e2 <= dx) { err += dx; y0 += sy; }
    }
  }
}

void gfx_circle(int cx, int cy, int r, uint8_t c) {
  int y;
  for (y = -r; y <= r; ++y) {
    int w = 0;
    if (!INY(cy + y)) continue;
    while ((w + 1) * (w + 1) + y * y <= r * r + r) w++;
    gfx_rect(cx - w, cy + y, 2 * w + 1, 1, c);
  }
}

void gfx_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t c) {
  int y, ymin = y0, ymax = y0;
  if (y1 < ymin) ymin = y1;
  if (y2 < ymin) ymin = y2;
  if (y1 > ymax) ymax = y1;
  if (y2 > ymax) ymax = y2;
  if (ymin < on_clip_y0) ymin = on_clip_y0;
  if (ymax >= on_clip_y1) ymax = on_clip_y1 - 1;
  for (y = ymin; y <= ymax; ++y) {
    int xs[3], n = 0, k;
    int px[3] = {x0, x1, x2}, py[3] = {y0, y1, y2};
    for (k = 0; k < 3; ++k) {
      int a = k, b = (k + 1) % 3;
      if ((py[a] <= y && py[b] > y) || (py[b] <= y && py[a] > y)) {
        xs[n++] = px[a] + (y - py[a]) * (px[b] - px[a]) / (py[b] - py[a]);
      }
    }
    if (n >= 2) {
      int l = xs[0] < xs[1] ? xs[0] : xs[1], r = xs[0] < xs[1] ? xs[1] : xs[0];
      gfx_rect(l, y, r - l + 1, 1, c);
    }
  }
}

uint8_t gfx_accent(uint8_t acc, int k) { return on_accent[(acc % ACC_COUNT) * 4 + (k & 3)]; }

/* 4-bit image 16 pixels wide with a 16-entry palette; entries 12..15 are the
   accent ramp. Rows live once in a pool (8 bytes each); ri holds one pool
   index per image row. */
static void blit4(const uint8_t *rows, const uint8_t *ri, const uint8_t *lpal, int h, int x, int y,
                  uint8_t acc, int transparent, int flip) {
  const int w = 16;
  uint8_t pal[16];
  int i, yy;
  for (i = 0; i < 16; ++i) pal[i] = lpal[i];
  if (acc != 0xFF)
    for (i = 0; i < 4; ++i) pal[12 + i] = gfx_accent(acc, i);
  if (x <= -w || x >= SCR_W || y + h <= on_clip_y0 || y >= on_clip_y1) return;
  for (yy = 0; yy < h; ++yy) {
    int sy = y + yy, xx;
    uint8_t *row;
    const uint8_t *src = rows + ri[yy] * 8;
    if (!INY(sy)) continue;
    row = &on_strip[(sy - on_clip_y0) * SCR_W];
    for (xx = 0; xx < w; ++xx) {
      int sx = x + xx, srcx = flip ? (w - 1 - xx) : xx;
      uint8_t v = (srcx & 1) ? (src[srcx >> 1] & 15u) : (uint8_t)(src[srcx >> 1] >> 4);
      if (sx < 0 || sx >= SCR_W) continue;
      if (transparent && v == 0) continue;
      row[sx] = pal[v];
    }
  }
}

void gfx_tile(uint8_t id, int x, int y, uint8_t acc, int transparent) {
  if (id >= TL_COUNT) return;
  blit4(on_tile_rows, &on_tile_ri[id * 16], &on_tile_pal[id * 16], 16, x, y, acc, transparent, 0);
}

void gfx_icon(uint8_t id, int x, int y, uint8_t acc) {
  if (id >= IC_COUNT) return;
  blit4(on_icon_rows, &on_icon_ri[id * 16], &on_icon_pal[id * 16], 16, x, y, acc, 1, 0);
}

void gfx_char(uint8_t frame, int x, int y, int flip, const uint8_t *pal16) {
  if (frame >= CH_COUNT) return;
  blit4(on_char_rows, &on_char_ri[frame * 24], pal16, 24, x, y, 0xFF, 1, flip);
}

void gfx_char_pal(uint8_t *p, uint8_t skin, uint8_t hair, uint8_t shirt, uint8_t pants, uint8_t badge) {
  int k;
  p[0] = 0;
  p[1] = K_INK0;
  for (k = 0; k < 3; ++k) {
    p[2 + k] = on_char_ramp[skin * 3 + k];
    p[5 + k] = on_char_ramp[hair * 3 + k];
    p[8 + k] = on_char_ramp[shirt * 3 + k];
  }
  p[11] = on_char_ramp[pants * 3 + 0];
  p[12] = on_char_ramp[pants * 3 + 1];
  p[13] = K_STEEL1;
  p[14] = K_STEEL7;
  p[15] = gfx_accent(badge, 3);
}

/* ---- text ---------------------------------------------------------------- */
static void glyph(int x, int y, unsigned char ch, uint8_t c) {
  int r, b;
  const uint8_t *g;
  if (ch >= 128) ch = '?';
  g = &on_font5x7[ch * 7];
  if (y + 7 <= on_clip_y0 || y >= on_clip_y1) return;
  for (r = 0; r < 7; ++r) {
    uint8_t bits = g[r];
    if (!bits || !INY(y + r)) continue;
    for (b = 0; b < 5; ++b)
      if (bits & (0x10u >> b)) gfx_pixel(x + b, y + r, c);
  }
}

int gfx_text_w(const char *s) { return on_strlen(s) * 6; }

int gfx_text(int x, int y, const char *s, uint8_t c) {
  int x0 = x;
  while (*s) { glyph(x, y, (unsigned char)*s++, c); x += 6; }
  return x - x0;
}

int gfx_text_sh(int x, int y, const char *s, uint8_t c, uint8_t sh) {
  gfx_text(x + 1, y + 1, s, sh);
  return gfx_text(x, y, s, c);
}

int gfx_text_big_w(const char *s, int scale) { return on_strlen(s) * 6 * scale; }

void gfx_text_big(int x, int y, const char *s, int scale, uint8_t c, uint8_t c2, uint8_t outline) {
  int pass, cx;
  const char *p;
  for (pass = 0; pass < 3; ++pass) {
    cx = x;
    for (p = s; *p; ++p, cx += 6 * scale) {
      const uint8_t *g = &on_font5x7[((unsigned char)*p & 127u) * 7];
      int r, b;
      for (r = 0; r < 7; ++r) {
        for (b = 0; b < 5; ++b) {
          if (!(g[r] & (0x10u >> b))) continue;
          if (pass == 0) {
            gfx_rect(cx + b * scale - 1, y + r * scale - 1, scale + 2, scale + 2, outline);
          } else if (pass == 1) {
            gfx_rect(cx + b * scale + 1, y + r * scale + 1, scale, scale, outline);
          } else {
            gfx_rect(cx + b * scale, y + r * scale, scale, scale, r < 3 ? c : c2);
            if (scale >= 3) gfx_rect(cx + b * scale, y + r * scale, scale, 1, r < 3 ? K_WHITE0 : c);
          }
        }
      }
    }
  }
}

void gfx_panel(int x, int y, int w, int h, uint8_t acc) {
  gfx_rect(x, y, w, h, K_NIGHT0);
  gfx_frame(x, y, w, h, K_INK0);
  gfx_frame(x + 1, y + 1, w - 2, h - 2, gfx_accent(acc, 2));
  gfx_rect(x + 2, y + 2, w - 4, 1, gfx_accent(acc, 3));
  gfx_pixel(x + 1, y + 1, gfx_accent(acc, 3));
  gfx_pixel(x + w - 2, y + h - 2, gfx_accent(acc, 0));
}

/* ---- Europe -------------------------------------------------------------- */
void gfx_europe(int ox, int oy, uint8_t land, uint8_t land_hi, uint8_t sea, uint8_t sea2) {
  int y;
  for (y = 0; y < EU_H; ++y) {
    int sy = oy + y, x = 0, j, val = 0;
    uint8_t *row;
    if (!INY(sy)) continue;
    row = &on_strip[(sy - on_clip_y0) * SCR_W];
    j = eu_row[y];
    while (on_europe_rle[j] != 255) {
      int run = on_europe_rle[j++], k;
      for (k = 0; k < run; ++k, ++x) {
        int sx = ox + x;
        if (sx < 0 || sx >= SCR_W) continue;
        if (val) row[sx] = land;
        else row[sx] = ((x + y) & 3) == 0 && (y & 1) ? sea2 : sea;
      }
      val ^= 1;
    }
    /* coast highlight: land pixel whose northern neighbour is sea */
    if (y > 0) {
      int j2 = eu_row[y - 1], x2 = 0, v2 = 0;
      while (on_europe_rle[j2] != 255) {
        int run = on_europe_rle[j2++], k;
        for (k = 0; k < run; ++k, ++x2) {
          int sx = ox + x2;
          if (!v2 && sx >= 0 && sx < SCR_W && row[sx] == land) row[sx] = land_hi;
        }
        v2 ^= 1;
      }
    }
  }
}

void gfx_europe_city(int i, int *x, int *y) {
  *x = on_city_xy[i * 2];
  *y = on_city_xy[i * 2 + 1];
}

/* ---- skies and skylines -------------------------------------------------- */
void gfx_sky(int x, int y, int w, int h, int style, uint32_t t) {
  /* dusk gradient: night -> purple -> orange, ordered dither between bands */
  static const uint8_t dusk_bands[7] = {K_DUSK0, K_DUSK1, K_DUSK2, K_DUSK3, K_DUSK4, K_DUSK5, K_DUSK6};
  static const uint8_t night_bands[7] = {K_NIGHT0, K_NIGHT0, K_NIGHT1, K_NIGHT1, K_NIGHT2, K_NIGHT3, K_DUSK2};
  int yy, xx;
  const uint8_t *bands = (style & 1) ? night_bands : dusk_bands;
  for (yy = y; yy < y + h; ++yy) {
    int pos, band, frac;
    uint8_t *row;
    if (!INY(yy)) continue;
    pos = (yy - y) * 6 * 16 / (h > 0 ? h : 1);
    band = pos >> 4;
    frac = pos & 15;
    if (band > 5) band = 5;
    row = &on_strip[(yy - on_clip_y0) * SCR_W];
    for (xx = x < 0 ? 0 : x; xx < x + w && xx < SCR_W; ++xx) {
      static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
      row[xx] = (frac > bayer[yy & 3][xx & 3]) ? bands[band + 1] : bands[band];
    }
  }
  /* stars in the upper sky */
  for (xx = 0; xx < 40; ++xx) {
    uint32_t s = (uint32_t)xx * 2654435761u;
    int sx = x + (int)(s % (uint32_t)(w > 0 ? w : 1)), sy = y + (int)((s >> 12) % (uint32_t)(h / 3 + 1));
    if (((t / 8u + s) & 7u) != 0) gfx_pixel(sx, sy, (s & 1) ? K_STEEL6 : K_NIGHT6);
  }
}

static void windows(int x, int y, int w, int h, uint32_t seed, uint8_t lit, uint8_t dim) {
  int xx, yy;
  for (yy = y + 2; yy < y + h - 2; yy += 4)
    for (xx = x + 2; xx < x + w - 2; xx += 4) {
      seed = seed * 1103515245u + 12345u;
      if ((seed >> 16) % 3u == 0) gfx_rect(xx, yy, 2, 2, (seed >> 20) & 1 ? lit : dim);
    }
}

static void arch(int x, int y, int w, int h, uint8_t c) {
  /* an arch opening: rectangle with a round top */
  gfx_rect(x, y + w / 2, w, h - w / 2, c);
  gfx_circle(x + w / 2, y + w / 2, w / 2, c);
}

void gfx_skyline(int city, int x0, int by, int w, uint32_t t) {
  uint8_t far = K_NIGHT2, near = K_NIGHT0, mid = K_NIGHT1, lit = K_GOLD3, dim = K_ORANGE2;
  int cx = x0 + w / 2, i;
  uint32_t seed = 77u + (uint32_t)city * 131u;
  /* generic far city */
  for (i = 0; i < 18; ++i) {
    int bw, bh, bx;
    seed = seed * 1664525u + 1013904223u;
    bw = 10 + (int)((seed >> 8) % 18u);
    bh = 12 + (int)((seed >> 16) % 34u);
    bx = x0 + (int)((seed >> 4) % (uint32_t)w) - 10;
    gfx_rect(bx, by - bh, bw, bh, far);
    windows(bx, by - bh, bw, bh, seed, K_NIGHT5, K_NIGHT4);
  }
  switch (city) {
    case 0: /* Lisbon: suspension bridge over the Tagus */
      gfx_rect(x0, by - 8, w, 8, mid);
      gfx_rect(cx - 70, by - 70, 6, 62, near); gfx_rect(cx + 64, by - 70, 6, 62, near);
      gfx_rect(x0, by - 22, w, 4, near);
      for (i = -110; i <= 110; i += 2) {
        int ai = i < 0 ? -i : i;
        int yy = ai <= 67 ? by - 68 + (67 * 67 - ai * ai) / 110 : by - 68 + (ai - 67) * 46 / 43;
        gfx_pixel(cx + i, yy, near);
        if ((i & 7) == 0) gfx_vline(cx + i, yy, by - 22, mid);
      }
      gfx_circle(cx - 100, by - 6, 18, near); gfx_circle(cx + 110, by - 4, 22, near);
      break;
    case 1: /* Madrid: Puerta de Alcala */
      gfx_rect(cx - 60, by - 44, 120, 44, near);
      gfx_rect(cx - 66, by - 48, 132, 5, near);
      gfx_tri(cx - 26, by - 48, cx + 26, by - 48, cx, by - 64, near);
      gfx_rect(cx - 8, by - 72, 16, 10, near);
      arch(cx - 9, by - 34, 18, 34, mid);
      arch(cx - 38, by - 30, 14, 30, mid); arch(cx + 24, by - 30, 14, 30, mid);
      for (i = -56; i <= 56; i += 14) gfx_rect(cx + i, by - 44, 3, 44, K_NIGHT3);
      break;
    case 2: /* Paris: the iron tower */
      gfx_tri(cx - 40, by, cx - 4, by - 60, cx - 22, by, near);
      gfx_tri(cx + 40, by, cx + 4, by - 60, cx + 22, by, near);
      gfx_rect(cx - 30, by - 30, 60, 4, near);
      gfx_tri(cx - 14, by - 58, cx + 14, by - 58, cx, by - 118, near);
      gfx_rect(cx - 16, by - 62, 32, 4, near);
      gfx_rect(cx - 1, by - 130, 2, 14, near);
      arch(cx - 18, by - 22, 36, 22, mid);
      if ((t / 15u) & 1u) gfx_pixel(cx, by - 130, K_GOLD4);
      break;
    case 3: { /* Brussels: the atom of nine spheres */
      static const int8_t ax[9] = {0, -34, 34, -34, 34, -20, 20, 0, 0};
      static const int8_t ay[9] = {-50, -84, -84, -16, -16, -50, -50, -92, -8};
      for (i = 1; i < 9; ++i) gfx_line(cx, by - 50, cx + ax[i], by + ay[i], near);
      gfx_line(cx - 34, by - 84, cx + 34, by - 84, near); gfx_line(cx - 34, by - 16, cx + 34, by - 16, near);
      gfx_line(cx - 34, by - 84, cx - 34, by - 16, near); gfx_line(cx + 34, by - 84, cx + 34, by - 16, near);
      for (i = 0; i < 9; ++i) {
        gfx_circle(cx + ax[i], by + ay[i], 9, near);
        gfx_circle(cx + ax[i] - 3, by + ay[i] - 3, 3, K_STEEL3);
      }
      gfx_rect(cx - 3, by - 8, 6, 8, near);
      break;
    }
    case 4: /* Amsterdam: canal houses */
      for (i = 0; i < 9; ++i) {
        int hx = cx - 108 + i * 24, hh = 38 + ((i * 7) % 4) * 8;
        gfx_rect(hx, by - hh, 22, hh, (i & 1) ? near : mid);
        gfx_rect(hx + 4, by - hh - 6, 14, 6, (i & 1) ? near : mid);
        gfx_rect(hx + 7, by - hh - 11, 8, 5, (i & 1) ? near : mid);
        windows(hx, by - hh, 22, hh - 6, (uint32_t)i * 99u, lit, dim);
      }
      gfx_rect(x0, by - 4, w, 4, K_NIGHT3);
      break;
    case 5: /* Copenhagen: harbour houses and a spiral spire */
      for (i = 0; i < 8; ++i) {
        int hx = cx - 110 + i * 20;
        gfx_rect(hx, by - 30, 18, 30, near);
        gfx_tri(hx, by - 30, hx + 18, by - 30, hx + 9, by - 40, near);
        windows(hx, by - 30, 18, 30, (uint32_t)i * 7u, lit, dim);
      }
      gfx_rect(cx + 60, by - 60, 16, 60, near);
      for (i = 0; i < 6; ++i) gfx_rect(cx + 62 + (i & 1) * 4, by - 64 - i * 6, 8 - i, 6, near);
      gfx_vline(cx + 68, by - 110, by - 98, near);
      gfx_line(cx - 20, by - 2, cx + 20, by - 50, mid);
      break;
    case 6: /* Stockholm: brick tower with three crowns */
      gfx_rect(cx - 90, by - 30, 150, 30, near);
      gfx_rect(cx + 40, by - 96, 24, 96, near);
      gfx_rect(cx + 36, by - 100, 32, 6, near);
      gfx_rect(cx + 46, by - 112, 12, 12, near);
      gfx_vline(cx + 52, by - 126, by - 112, near);
      for (i = -1; i <= 1; ++i) gfx_circle(cx + 52 + i * 4, by - 128, 2, K_GOLD3);
      windows(cx - 90, by - 30, 130, 30, 4u, lit, dim);
      break;
    case 7: /* Helsinki: white cathedral with green domes */
      gfx_rect(cx - 50, by - 40, 100, 40, near);
      gfx_tri(cx - 30, by - 40, cx + 30, by - 40, cx, by - 52, near);
      gfx_rect(cx - 16, by - 70, 32, 20, near);
      gfx_circle(cx, by - 72, 16, near);
      gfx_vline(cx, by - 96, by - 86, near);
      for (i = -1; i <= 1; i += 2) {
        gfx_rect(cx + i * 42 - 6, by - 56, 12, 16, near);
        gfx_circle(cx + i * 42, by - 58, 6, near);
      }
      for (i = -40; i <= 40; i += 10) gfx_rect(cx + i, by - 36, 3, 30, mid);
      gfx_rect(cx - 70, by - 6, 140, 6, near);
      break;
    case 8: /* Warsaw: tiered palace tower */
      gfx_rect(cx - 70, by - 26, 140, 26, near);
      gfx_rect(cx - 34, by - 60, 68, 34, near);
      gfx_rect(cx - 22, by - 88, 44, 28, near);
      gfx_rect(cx - 14, by - 108, 28, 20, near);
      gfx_rect(cx - 8, by - 120, 16, 12, near);
      gfx_tri(cx - 6, by - 120, cx + 6, by - 120, cx, by - 150, near);
      windows(cx - 34, by - 60, 68, 34, 11u, lit, dim);
      windows(cx - 22, by - 88, 44, 28, 12u, lit, dim);
      break;
    case 9: /* Prague: bridge arches and gothic towers */
      gfx_rect(x0, by - 22, w, 6, near);
      for (i = 0; i < 7; ++i) {
        gfx_rect(x0 + 10 + i * 44, by - 16, 10, 16, near);
      }
      for (i = -1; i <= 1; i += 2) {
        int tx = cx + i * 70;
        gfx_rect(tx - 10, by - 72, 20, 52, near);
        gfx_tri(tx - 12, by - 72, tx + 12, by - 72, tx, by - 100, near);
        gfx_tri(tx - 12, by - 72, tx - 6, by - 72, tx - 9, by - 84, near);
        gfx_tri(tx + 6, by - 72, tx + 12, by - 72, tx + 9, by - 84, near);
      }
      gfx_tri(cx - 20, by - 40, cx + 20, by - 40, cx, by - 110, mid);
      break;
    case 10: /* Vienna: the giant wheel and a cathedral spire */
      for (i = 0; i < 16; ++i) {
        static const int8_t cs[16] = {0, 15, 28, 37, 40, 37, 28, 15, 0, -15, -28, -37, -40, -37, -28, -15};
        int ex = cx - 40 + cs[i] * 50 / 40, ey = by - 64 + cs[(i + 4) & 15] * 50 / 40;
        gfx_line(cx - 40, by - 64, ex, ey, mid);
        gfx_rect(ex - 2, ey - 2, 5, 4, near);
      }
      gfx_circle(cx - 40, by - 64, 4, near);
      gfx_line(cx - 40, by - 64, cx - 60, by, near); gfx_line(cx - 40, by - 64, cx - 20, by, near);
      gfx_rect(cx + 50, by - 50, 30, 50, near);
      gfx_tri(cx + 52, by - 50, cx + 78, by - 50, cx + 65, by - 126, near);
      gfx_tri(cx + 30, by - 40, cx + 100, by - 40, cx + 65, by - 62, near);
      break;
    case 11: /* Rome: the amphitheatre and a dome */
      gfx_rect(cx - 90, by - 52, 120, 52, near);
      gfx_tri(cx + 30, by - 52, cx + 30, by, cx + 44, by, near);
      for (i = 0; i < 8; ++i) {
        arch(cx - 86 + i * 14, by - 48, 9, 13, mid);
        arch(cx - 86 + i * 14, by - 32, 9, 13, mid);
        arch(cx - 86 + i * 14, by - 16, 9, 16, mid);
      }
      gfx_rect(cx + 60, by - 36, 50, 36, near);
      gfx_circle(cx + 85, by - 40, 20, near);
      gfx_rect(cx + 82, by - 70, 6, 12, near);
      gfx_vline(cx + 85, by - 78, by - 70, near);
      break;
    default: /* Hamburg: concert hall wave roof and harbour cranes */
      gfx_rect(x0, by - 6, w, 6, K_NIGHT3);
      gfx_rect(cx - 60, by - 40, 120, 34, near);
      windows(cx - 60, by - 40, 120, 34, 5u, K_ORANGE3, K_ORANGE1);
      gfx_rect(cx - 60, by - 64, 120, 24, K_CYAN0);
      for (i = -60; i < 60; ++i) {
        int top = by - 66 - (i < -20 ? (i + 60) / 4 : i < 10 ? 10 - (i + 20) / 6 : (i - 10) / 3);
        gfx_vline(cx + i, top, by - 64, K_CYAN0);
        if (((i + 60) & 7) == 0) gfx_vline(cx + i, top + 2, by - 42, K_CYAN1);
      }
      windows(cx - 58, by - 62, 116, 20, 9u, K_CYAN3, K_CYAN2);
      for (i = 0; i < 3; ++i) {
        int kx = x0 + 18 + i * 34;
        gfx_rect(kx, by - 70, 4, 64, near);
        gfx_rect(kx - 14, by - 74, 40, 4, near);
        gfx_line(kx + 2, by - 90, kx + 26, by - 74, near);
        gfx_line(kx + 2, by - 90, kx - 14, by - 74, near);
        gfx_vline(kx + 2, by - 92, by - 70, near);
        gfx_vline(kx + 20, by - 70, by - 50 + (int)((t / 4u + (uint32_t)i * 9u) % 12u), mid);
      }
      break;
  }
}
