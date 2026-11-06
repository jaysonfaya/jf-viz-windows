/* JF VIZ (JJ DA PLUG): visual state, see vstate.h. */
#include "vstate.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const FX_NAMES[NFX] = { "FLASH", "INVERT", "STROBE", "KALEIDO", "MIRROR", "PUNCH", "SHAKE", "RGB SPLIT",
    "PIXEL", "HUE JUMP", "ZOOM", "SPIN", "WARP", "TRAILS", "FREEZE", "BLACKOUT" };
const char *const PM_NAMES[PM_COUNT] = { "CLIP SLICES", "SCENE SEQ", "PRESETS", "FX" };

void vs_init(vstate_t *v) {
    memset(v, 0, sizeof *v);
    preset_factory(0, &v->p);
    v->pf.intensity = 1; v->pf.speed = 1; v->pf.bright = 1; v->pf.fb_mul = 1;
    v->cl_speed = 1; v->cl_opacity = 1; v->cl_over = CO_MIX; v->cl_hold = 1;
    v->slice = -1;
}

void vs_set_clip(vstate_t *v, clip_t *c) {
    v->clip_n = clip_frames(c);
    v->nslices = c ? clip_slices(c, v->chop, v->st, v->en) : 0;
    if (!c) { v->playing = 0; v->slice = -1; }
}

static int geti(const char *s) { return atoi(s); }
static float getf(const char *s) { return (float)atof(s); }

int vs_apply(vstate_t *v, const char *k, const char *val) {
    if (!strcmp(k, "intensity")) v->pf.intensity = getf(val);
    else if (!strcmp(k, "speed")) v->pf.speed = getf(val);
    else if (!strcmp(k, "hue")) v->pf.hue = getf(val);
    else if (!strcmp(k, "bright")) v->pf.bright = getf(val);
    else if (!strcmp(k, "hold")) v->pf.freeze = geti(val);
    else if (!strcmp(k, "black")) v->pf.blackout = geti(val);
    else if (!strcmp(k, "pad_mode")) v->pad_mode = geti(val) % PM_COUNT;
    else if (!strcmp(k, "cl_mode")) v->cl_mode = geti(val) % CLM_COUNT;
    else if (!strcmp(k, "cl_over")) v->cl_over = geti(val) % CO_COUNT;
    else if (!strcmp(k, "cl_rev")) v->cl_rev = geti(val);
    else if (!strcmp(k, "cl_hold")) v->cl_hold = geti(val);
    else if (!strcmp(k, "cl_speed")) v->cl_speed = getf(val);
    else if (!strcmp(k, "cl_opacity")) v->cl_opacity = getf(val);
    else if (!strcmp(k, "chop")) v->chop = geti(val) & 3;   /* the caller recomputes slices */
    else if (!strcmp(k, "slices")) {   /* "s0,e0,s1,e1,..." (export replays the live slices exactly) */
        const char *s = val; char *e; int i = 0;
        while (i < NSLICE) { long a = strtol(s, &e, 10); if (e == s) break; s = *e == ',' ? e + 1 : e; long b = strtol(s, &e, 10); if (e == s) break; s = *e == ',' ? e + 1 : e; v->st[i] = (int)a; v->en[i] = (int)b; i++; }
        if (i) v->nslices = i;
    }
    else if (!strcmp(k, "clip_n")) v->clip_n = geti(val);
    else if (!strcmp(k, "m_form")) v->m_form = getf(val);
    else if (!strcmp(k, "m_size")) v->m_size = getf(val);
    else if (!strcmp(k, "m_dir")) v->m_dir = getf(val);
    else if (!strcmp(k, "m_spin")) v->m_spin = getf(val);
    else if (!strcmp(k, "m_trails")) v->m_trails = getf(val);
    else if (!strcmp(k, "m_warp")) v->m_warp = getf(val);
    else if (!strcmp(k, "m_split")) v->m_split = getf(val);
    else if (!strcmp(k, "m_kal")) v->m_kal = geti(val);
    else if (!strcmp(k, "m_palette")) v->m_pal = geti(val);
    else if (!strcmp(k, "m_mirror")) v->m_mirror = geti(val);
    else if (!strcmp(k, "preset_text")) { /* handled by the caller */ return 1; }
    else return 0;
    return 1;
}

void vs_pad(vstate_t *v, int pad, float vel) {
    if (pad < 0 || pad >= 16) return;
    if (vel <= 0) {   /* release */
        if (v->held == pad + 1) {
            v->held = 0;
            if (v->cl_mode == CLM_GATE && (v->pad_mode == PM_CLIP || v->pad_mode == PM_SEQ)) v->playing = 0;
        }
        return;
    }
    v->pad_env = 0.5f + 0.5f * vel; v->pad_hits++; v->pad_idx = pad; v->pad_vel = vel;
    v->held = pad + 1;
    switch (v->pad_mode) {
    case PM_CLIP: case PM_SEQ: {
        if (!v->nslices || !v->clip_n) break;
        int s = v->pad_mode == PM_CLIP ? pad : v->seq_pos;
        if (v->pad_mode == PM_SEQ) v->seq_pos = (v->seq_pos + 1) % (v->nslices > 0 ? v->nslices : 1);
        s %= NSLICE;
        v->slice = s; v->playing = 1;
        v->head = v->cl_rev ? v->en[s] - 1 : v->st[s];
        break; }
    case PM_FX:
        if (pad == 14) v->freeze_t ^= 1;
        else if (pad == 15) v->black_t ^= 1;
        else if (pad == 9) v->hue_jump += 0.17f + 0.2f * vel;
        else v->fx[pad] = 1;
        break;
    default: break;   /* PRESET: the caller loads one */
    }
}

void vs_tick(vstate_t *v, float dt) {
    if (v->playing && v->slice >= 0 && v->clip_n) {
        int s = v->slice;
        double step = dt * CLIP_FPS * v->cl_speed * (v->cl_rev ? -1 : 1);
        v->head += step;
        if (v->cl_rev ? v->head < v->st[s] : v->head >= v->en[s]) {
            if (v->cl_mode == CLM_LOOP || (v->cl_mode == CLM_GATE && v->held)) v->head = v->cl_rev ? v->en[s] - 1 : v->st[s];
            else { v->head = v->cl_rev ? v->st[s] : v->en[s] - 1; if (!v->cl_hold) v->playing = 0; else v->playing = 2; }
        }
    }
    float k = dt * 60;
    for (int i = 0; i < NFX; i++) { float d = (i == 2 || i == 0) ? 0.75f : 0.88f; for (int j = 0; j < (int)(k + 0.5f); j++) v->fx[i] *= d; }
    float dec = 1; for (int j = 0; j < (int)(k + 0.5f); j++) dec *= 0.86f;
    v->pad_env *= dec;
    v->hue_jump -= (float)(int)v->hue_jump;
}

int vs_frame(const vstate_t *v) {
    if (!v->playing || v->slice < 0 || !v->clip_n) return -1;
    int f = (int)v->head;
    if (f < 0) f = 0;
    if (f >= v->clip_n) f = v->clip_n - 1;
    return f;
}

void vs_effective(const vstate_t *v, preset_t *p, perf_t *pf, int have_clip) {
    *p = v->p; *pf = v->pf;
    const float *fx = v->fx;
    pf->flash = fx[0] > 0.6f;
    pf->inv_add = fx[1] > 0.3f ? 1 : 0;
    pf->strobe_add = fx[2] > 0.5f ? (fx[2] > 0.8f ? 0.9f : 0) : 0;
    if (fx[3] > 0.15f && p->kaleido < 2) p->kaleido = 6;
    if (fx[4] > 0.15f && !p->mirror) p->mirror = 3;
    pf->punch_add = fx[5] * 2;
    pf->split_add = fx[7];
    pf->pix_add = fx[8] * 2;
    pf->hue += v->hue_jump;
    if (fx[6] > 0.05f) { pf->punch_add += fx[6] * 0.3f; }
    p->zoom += fx[10] * 0.08f;
    p->rot += fx[11] * 2;
    p->warp += fx[12] * 2;
    if (fx[13] > 0.05f) p->decay = p->decay + (0.985f - p->decay) * (fx[13] > 1 ? 1 : fx[13]);
    /* macros */
    {
        float fs = powf(2.0f, v->m_size), fc = powf(2.0f, v->m_form);
        for (int i = 0; i < NLAYERS; i++) {
            layer_t *L = &p->L[i];
            if (L->type == LT_OFF || L->type == LT_CLIP) continue;
            L->size *= fs;
            if (v->m_form != 0) {
                float sh = L->shape + v->m_form * 0.5f; L->shape = sh - floorf(sh);
                float c = L->count * fc; L->count = c < 1 ? 1 : c > 24 ? 24 : c;
                L->thick = L->thick * (1 - v->m_form * 0.3f);
            }
            L->spin += v->m_spin * 1.5f;
            if (v->m_pal > 0) L->color = (v->m_pal - 1) % CM_COUNT;
        }
        p->zoom += v->m_dir * 0.035f;
        p->rot += v->m_spin * 0.6f;
        if (v->m_trails > 0) p->decay += (0.985f - p->decay) * v->m_trails; else p->decay *= 1 + v->m_trails * 0.6f;
        p->warp += v->m_warp * 1.5f;
        p->rgb_split += v->m_split * 1.5f;
        if (v->m_kal >= 2) p->kaleido = v->m_kal;
        if (v->m_mirror > 0) p->mirror = v->m_mirror;
    }
    if (v->freeze_t) pf->freeze = 1;
    if (v->black_t) pf->blackout = 1;
    /* clip overlay: a preset without a clip layer still shows the playing clip */
    if (have_clip && v->cl_over != CO_OFF) {
        int has = 0, slot = NLAYERS - 1;
        for (int i = 0; i < NLAYERS; i++) if (p->L[i].type == LT_CLIP) has = 1;
        if (!has) {
            for (int i = NLAYERS - 1; i >= 0; i--) if (p->L[i].type == LT_OFF) { slot = i; break; }
            /* the clip goes on top: move it to the end of the list */
            layer_t cl; layer_default(&cl, LT_CLIP);
            cl.layer_fb = 0; cl.size = 1; cl.bright = v->cl_opacity; cl.react = 0; cl.sat = 1;
            cl.blend = v->cl_over == CO_ADD ? BL_ADD : v->cl_over == CO_SCREEN ? BL_SCREEN : BL_MIX;
            cl.shape = v->cl_over == CO_KEY ? 1 : 0;
            if (slot != NLAYERS - 1) { memmove(&p->L[slot], &p->L[slot + 1], (NLAYERS - 1 - slot) * sizeof(layer_t)); }
            p->L[NLAYERS - 1] = cl;
        } else for (int i = 0; i < NLAYERS; i++) if (p->L[i].type == LT_CLIP) p->L[i].bright *= v->cl_opacity;
    }
}

int vs_write(const vstate_t *v, char *buf, int len) {
    int o = preset_write(&v->p, buf, len);
    o += snprintf(buf + o, len - o, "intensity=%g\nspeed=%g\nhue=%g\nbright=%g\nhold=%d\nblack=%d\npad_mode=%d\ncl_mode=%d\n"
                  "cl_over=%d\ncl_rev=%d\ncl_hold=%d\ncl_speed=%g\ncl_opacity=%g\nchop=%d\nclip_n=%d\n"
                  "m_form=%g\nm_size=%g\nm_dir=%g\nm_spin=%g\nm_trails=%g\nm_warp=%g\nm_split=%g\nm_kal=%d\nm_palette=%d\nm_mirror=%d\nslices=",
                  v->pf.intensity, v->pf.speed, v->pf.hue, v->pf.bright, v->pf.freeze, v->pf.blackout, v->pad_mode, v->cl_mode,
                  v->cl_over, v->cl_rev, v->cl_hold, v->cl_speed, v->cl_opacity, v->chop, v->clip_n,
                  v->m_form, v->m_size, v->m_dir, v->m_spin, v->m_trails, v->m_warp, v->m_split, v->m_kal, v->m_pal, v->m_mirror);
    for (int i = 0; i < v->nslices && o < len - 24; i++) o += snprintf(buf + o, len - o, "%s%d,%d", i ? "," : "", v->st[i], v->en[i]);
    if (o < len - 2) { buf[o++] = '\n'; buf[o] = 0; }
    return o;
}

void vs_parse(vstate_t *v, const char *text) {
    preset_parse(&v->p, text);
    char line[400];
    while (*text) {
        int k = 0;
        while (*text && *text != '\n' && k < (int)sizeof line - 1) line[k++] = *text++;
        line[k] = 0;
        while (*text && *text != '\n') text++;
        if (*text) text++;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        vs_apply(v, line, eq + 1);
    }
}
