/* Sound effects: short note sequences played on synth channels 4..7 while the
 * MOD music uses channels 0..3. The bridge turns OnNote events into
 * prg32_audio_note_on_pan / note_off calls; the host tools ignore them.
 * Instruments (audio/audio.json): 0 pulse blip, 1 bell (triangle),
 * 2 noise, 3 saw. */
#include "on.h"

typedef struct { uint8_t note, frames, instr, vol; } Step;
#define SFX_STEPS 6
/* note 0 = rest, 0xFF = end */
static const Step sfx_tab[SFX_COUNT][SFX_STEPS] = {
  /* 0 */ {{0xFF, 0, 0, 0}},
  /* BLIP   */ {{84, 2, 0, 70}, {0xFF, 0, 0, 0}},
  /* OK     */ {{76, 3, 0, 80}, {83, 4, 0, 80}, {0xFF, 0, 0, 0}},
  /* BUY    */ {{79, 3, 1, 100}, {84, 3, 1, 100}, {91, 8, 1, 90}, {0xFF, 0, 0, 0}},
  /* ERR    */ {{46, 5, 3, 90}, {0, 2, 0, 0}, {41, 8, 3, 90}, {0xFF, 0, 0, 0}},
  /* OFFER  */ {{88, 3, 1, 100}, {91, 3, 1, 100}, {96, 3, 1, 100}, {91, 3, 1, 90}, {96, 10, 1, 90}, {0xFF, 0, 0, 0}},
  /* COFFEE */ {{60, 4, 2, 50}, {67, 4, 1, 80}, {72, 10, 1, 80}, {0xFF, 0, 0, 0}},
  /* TRAVEL */ {{55, 6, 3, 70}, {62, 6, 3, 70}, {67, 6, 3, 70}, {74, 14, 1, 90}, {0xFF, 0, 0, 0}},
  /* RANK   */ {{72, 5, 1, 110}, {76, 5, 1, 110}, {79, 5, 1, 110}, {84, 20, 1, 110}, {0xFF, 0, 0, 0}},
  /* PICK   */ {{70, 2, 0, 70}, {77, 3, 0, 70}, {0xFF, 0, 0, 0}},
  /* SELL   */ {{86, 3, 1, 90}, {79, 3, 1, 90}, {74, 6, 1, 80}, {0xFF, 0, 0, 0}},
  /* CLOSE  */ {{77, 2, 0, 60}, {70, 3, 0, 60}, {0xFF, 0, 0, 0}},
  /* SHIELD */ {{60, 2, 3, 90}, {67, 2, 3, 90}, {72, 2, 1, 100}, {79, 3, 1, 100}, {84, 12, 1, 90}, {0xFF, 0, 0, 0}},
  /* HIT    */ {{40, 3, 2, 110}, {52, 4, 3, 90}, {47, 4, 3, 90}, {43, 8, 3, 80}, {0xFF, 0, 0, 0}},
  /* FIRE   */ {{81, 1, 0, 60}, {88, 2, 1, 60}, {0xFF, 0, 0, 0}},
  /* TEMPT  */ {{93, 2, 1, 80}, {98, 2, 1, 80}, {93, 2, 1, 70}, {98, 4, 1, 60}, {0xFF, 0, 0, 0}},
  /* BOSSHIT*/ {{48, 2, 2, 100}, {60, 3, 3, 90}, {0xFF, 0, 0, 0}},
  /* BOSSDWN*/ {{60, 4, 3, 110}, {64, 4, 3, 110}, {67, 4, 1, 110}, {72, 4, 1, 110}, {79, 20, 1, 110}, {0xFF, 0, 0, 0}},
};

void sfx_init(OnSfx *s) { on_memset(s, 0, sizeof(*s)); }

void sfx_start(OnSfx *s, uint8_t id) {
  int i, best = 0;
  if (id == 0 || id >= SFX_COUNT) return;
  for (i = 0; i < 4; ++i)
    if (!s->active[i]) { best = i; break; }
  if (i == 4) { /* steal the oldest-running channel */
    uint16_t far = 0;
    for (i = 0; i < 4; ++i) if (s->pos[i] >= far) { far = s->pos[i]; best = i; }
  }
  s->id[best] = id;
  s->pos[best] = 0;
  s->active[best] = 1;
}

/* pos counts frames; the step is found by walking the sequence */
void sfx_frame(OnSfx *s, OnNoteFn fn, void *ctx) {
  int c;
  for (c = 0; c < 4; ++c) {
    const Step *st;
    int k = 0, t = 0;
    OnNote n;
    if (!s->active[c]) continue;
    st = sfx_tab[s->id[c]];
    while (k < SFX_STEPS && st[k].note != 0xFF && t + st[k].frames <= s->pos[c]) { t += st[k].frames; k++; }
    n.channel = (uint8_t)(4 + c);
    n.pan = (int8_t)((c & 1) ? 20 : -20);
    if (k >= SFX_STEPS || st[k].note == 0xFF) {
      n.on = 0; n.instrument = 0; n.note = 0; n.volume = 0;
      fn(ctx, &n);
      s->active[c] = 0;
      continue;
    }
    if (t == s->pos[c]) { /* step begins */
      n.on = st[k].note != 0;
      n.instrument = st[k].instr;
      n.note = st[k].note;
      n.volume = st[k].vol;
      fn(ctx, &n);
    }
    s->pos[c]++;
  }
}
