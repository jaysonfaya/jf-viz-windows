/* JF VIZ (JJ DA PLUG): audio analysis, see analysis.h. */
#include "analysis.h"
#ifdef JV_DESKTOP
#include "compat.h"   /* strcasecmp, M_PI with MSVC */
#endif
#include <math.h>
#include <string.h>

#define SR 44100.0f

static void biquad(float *b, int type, float f, float q) {
    float w = 2.0f * (float)M_PI * f / SR, cw = cosf(w), sw = sinf(w), al = sw / (2 * q);
    float b0, b1, b2, a0 = 1 + al, a1 = -2 * cw, a2 = 1 - al;
    if (type == 0) { b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; }          /* low pass */
    else if (type == 1) { b0 = al; b1 = 0; b2 = -al; }                              /* band pass */
    else { b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; }                  /* high pass */
    b[0] = b0 / a0; b[1] = b1 / a0; b[2] = b2 / a0; b[3] = a1 / a0; b[4] = a2 / a0;
}

static inline float bq(const float *b, float *z, float x) {   /* transposed direct form II */
    float y = b[0] * x + z[0];
    z[0] = b[1] * x - b[3] * y + z[1];
    z[1] = b[2] * x - b[4] * y;
    return y;
}

void an_init(analysis_t *a) {
    memset(a, 0, sizeof *a);
    biquad(a->lp_b, 0, 110, 0.8f);
    biquad(a->bp_b, 1, 900, 0.7f);
    biquad(a->hp_b, 2, 6500, 0.7f);
    for (int i = 0; i < 4; i++) a->peak[i] = 0.02f;
    a->sens = 0.5f;
    a->est_bpm = 0;
}

void an_transport(analysis_t *a, double ppq, double bpm, int playing) {
    a->ppq = ppq; a->bpm = bpm; a->playing = playing; a->ppq_frames = a->frames;
}

/* one analysis step per 128 frames (~2.9 ms) */
static void step(analysis_t *a, const float e[4], int n) {
    static const float rel_fast = 0.80f, rel_slow = 0.985f;
    static const int refr_blocks[3] = { 40, 34, 20 };      /* ~115 ms, ~100 ms, ~58 ms */
    (void)n;
    float thr = 1.75f - 0.9f * a->sens;                    /* sens 0.5 -> 1.3x the running average */
    for (int b = 0; b < 4; b++) {
        float x = e[b];
        a->fast[b] = x > a->fast[b] ? x : a->fast[b] * rel_fast + x * (1 - rel_fast);
        float pk = a->peak[b] * 0.99985f;                  /* adaptive peak, falls over ~10 s */
        a->peak[b] = x > pk ? x : (pk < 1e-5f ? 1e-5f : pk);
        if (b < 3) {
            if (a->refr[b] > 0) a->refr[b]--;
            float floor_ = a->peak[b] * 0.06f + 1e-5f;
            if (a->refr[b] == 0 && a->fast[b] > a->slow[b] * thr && a->fast[b] > floor_ && a->fast[b] > a->hold[b] * 1.02f) {
                a->hits[b]++;
                float v = a->fast[b] / (a->peak[b] + 1e-9f);
                a->hitvel[b] = v > 1 ? 1 : v;
                a->refr[b] = refr_blocks[b];
                if (b == 0) {   /* tempo from kick intervals, folded into 70..180 */
                    double t = a->frames / SR, d = t - a->last_kick_t;
                    if (d > 0.25 && d < 2.0) {
                        double bpm = 60.0 / d;
                        while (bpm < 70) bpm *= 2;
                        while (bpm > 180) bpm /= 2;
                        a->est_bpm = a->est_bpm <= 0 ? bpm : a->est_bpm * 0.85 + bpm * 0.15;
                    }
                    a->last_kick_t = t;
                }
            }
            a->hold[b] = a->fast[b] > a->hold[b] ? a->fast[b] : a->hold[b] * 0.9f;
        }
        a->slow[b] = a->slow[b] * rel_slow + x * (1 - rel_slow);
    }
}

void an_process(analysis_t *a, const int16_t *lr, int frames) {
    float e[4] = { 0, 0, 0, 0 };
    int n = 0;
    for (int i = 0; i < frames; i++) {
        float m = (lr[2 * i] + lr[2 * i + 1]) * (0.5f / 32768.0f);
        float l = bq(a->lp_b, a->lp_z[0], m); l = bq(a->lp_b, a->lp_z[1], l);
        float md = bq(a->bp_b, a->bp_z[0], m);
        float h = bq(a->hp_b, a->hp_z[0], m); h = bq(a->hp_b, a->hp_z[1], h);
        e[0] += l * l; e[1] += md * md; e[2] += h * h; e[3] += m * m;
        a->wave[a->wpos++ & (AN_WAVE - 1)] = m;
        if (++n == 128) {
            for (int b = 0; b < 4; b++) e[b] = sqrtf(e[b] / 128);
            step(a, e, n);
            e[0] = e[1] = e[2] = e[3] = 0; n = 0;
        }
        a->frames += 1;
    }
    if (n > 16) { for (int b = 0; b < 4; b++) e[b] = sqrtf(e[b] / n); step(a, e, n); }
}

/* ---- render side ---- */
static void fft(float *re, float *im, int n) {
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        float ang = -2 * (float)M_PI / len, wr = cosf(ang), wi = sinf(ang);
        for (int i = 0; i < n; i += len) {
            float cr = 1, ci = 0;
            for (int k = 0; k < len / 2; k++) {
                int p = i + k, q = p + len / 2;
                float tr = re[q] * cr - im[q] * ci, ti = re[q] * ci + im[q] * cr;
                re[q] = re[p] - tr; im[q] = im[p] - ti; re[p] += tr; im[p] += ti;
                float nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
            }
        }
    }
}

static inline float smooth(float cur, float x, float att, float rel) { return cur + (x - cur) * (x > cur ? att : rel); }

void an_read(analysis_t *a, an_reader_t *st, viz_in_t *o, float dt) {
    float k = dt * 60.0f;                       /* the rates below are per 60 Hz frame */
    if (k > 4) k = 4;
    float att = 1 - powf(1 - 0.6f, k), rel = 1 - powf(1 - 0.12f, k);
    float nb = a->fast[0] / (a->peak[0] + 1e-9f), nm = a->fast[1] / (a->peak[1] + 1e-9f);
    float nh = a->fast[2] / (a->peak[2] + 1e-9f), nl = a->fast[3] / (a->peak[3] + 1e-9f);
    float gate = a->peak[3] > 0.0015f ? 1.0f : a->peak[3] / 0.0015f;     /* silence stays dark */
    st->bass = smooth(st->bass, nb * gate, att, rel);
    st->mid = smooth(st->mid, nm * gate, att, rel);
    st->treb = smooth(st->treb, nh * gate, att, rel);
    st->level = smooth(st->level, nl * gate, att, rel);
    o->bass = st->bass; o->mid = st->mid; o->treb = st->treb; o->level = st->level;
    float dec = powf(0.86f, k);
    st->kick *= dec; st->snare *= dec; st->hat *= powf(0.78f, k);
    unsigned h0 = a->hits[0], h1 = a->hits[1], h2 = a->hits[2];
    o->kick_hit = (int)(h0 - st->seen[0]); o->snare_hit = (int)(h1 - st->seen[1]); o->hat_hit = (int)(h2 - st->seen[2]);
    if (gate < 0.3f) o->kick_hit = o->snare_hit = o->hat_hit = 0;
    st->seen[0] = h0; st->seen[1] = h1; st->seen[2] = h2;
    if (o->kick_hit) st->kick = 0.6f + 0.4f * a->hitvel[0];
    if (o->snare_hit) st->snare = 0.6f + 0.4f * a->hitvel[1];
    if (o->hat_hit) st->hat = 0.5f + 0.5f * a->hitvel[2];
    o->kick = st->kick; o->snare = st->snare; o->hat = st->hat;
    /* beat phase */
    double beatpos;
    if (a->playing && a->bpm > 0 && a->ppq >= 0) {
        beatpos = a->ppq + (a->frames - a->ppq_frames) / SR * a->bpm / 60.0;
        o->bpm = (float)a->bpm;
    } else {
        double bpm = a->est_bpm > 0 ? a->est_bpm : 120;
        beatpos = (a->frames / SR - a->last_kick_t) * bpm / 60.0 + floor(st->last_beat);
        if (o->kick_hit) beatpos = floor(st->last_beat) + 1;
        o->bpm = (float)bpm;
    }
    o->beat = (float)(beatpos - floor(beatpos));
    o->beat_hit = floor(beatpos) != floor(st->last_beat);
    o->bar_hit = o->beat_hit && ((long)floor(beatpos) % 4 == 0);
    st->last_beat = beatpos;
    /* waveform (latest 256, mild smoothing) and spectrum (512-pt FFT, 32 log bands) */
    unsigned w = a->wpos;
    float re[512], im[512];
    for (int i = 0; i < 512; i++) {
        float x = a->wave[(w - 512 + i) & (AN_WAVE - 1)];
        float win = 0.5f - 0.5f * cosf(2 * (float)M_PI * i / 511);
        re[i] = x * win; im[i] = 0;
    }
    float wg = 1.0f / (sqrtf(a->peak[3]) * 3 + 0.05f);
    if (wg > 12) wg = 12;
    for (int i = 0; i < 256; i++) {
        float x = a->wave[(w - 256 + i) & (AN_WAVE - 1)] * wg * gate;
        o->wave[i] = x > 1 ? 1 : x < -1 ? -1 : x;
    }
    fft(re, im, 512);
    for (int b = 0; b < AN_BANDS; b++) {
        float f0 = 2.0f * powf(2.0f, b * 7.0f / AN_BANDS), f1 = 2.0f * powf(2.0f, (b + 1) * 7.0f / AN_BANDS);
        int i0 = (int)f0, i1 = (int)f1;
        if (i1 <= i0) i1 = i0 + 1;
        if (i1 > 256) i1 = 256;
        float s = 0;
        for (int i = i0; i < i1; i++) s += sqrtf(re[i] * re[i] + im[i] * im[i]);
        s = s / (i1 - i0);
        float v = logf(1 + s * 40) * 0.32f * (0.7f + b * 0.03f) * gate;
        if (v > 1.2f) v = 1.2f;
        st->spec[b] = smooth(st->spec[b], v, att, rel * 1.5f > 1 ? 1 : rel * 1.5f);
        o->spec[b] = st->spec[b];
    }
    st->pad *= powf(0.85f, k);
    o->pad = st->pad;
}
