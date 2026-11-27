#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
/* JF VIZ (JJ DA PLUG): the visual engine, see render.h.
 * Canvas: 16-bit RGBx per pixel (smooth trails without banding). Coordinates: y in [-1, 1] (up), x in [-aspect, aspect].
 * Heavy passes (warp, full-screen layers, post) are split over worker threads by rows. */
#include "render.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef JV_DESKTOP   /* JF VIZ Desktop (Windows/macOS/Linux): compat.h has the threads, no MPC core pinning */
#include "compat.h"
#else
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <pthread.h>
#endif

#define PI 3.14159265f
#define TAU 6.2831853f
#ifndef MAXTH
#define MAXTH 4
#endif
#define NPART 2400
#define NSTARS 420
#define NBOLT 6
#define BOLTSEG 64
#define NSHOCK 12

typedef struct { float x, y, vx, vy, life, decay, hue, size; int layer; } part_t;
typedef struct { float x, y, z, px, py; int valid; } star_t;
typedef struct { float pts[BOLTSEG + 1][2]; float life; float hue; int n; } bolt_t;
typedef struct { float r, life, speed, hue; } shock_t;

typedef struct { float r[256], g[256], b[256]; } pal_t;

typedef struct {
    float spin_acc, phase, move_x, move_y, hue_acc;
    float size_e, bright_e, hue_e;     /* effective values this frame */
    float cx, cy;
    pal_t pal;
    star_t stars[NSTARS];
    int stars_init;
    bolt_t bolts[NBOLT];
    shock_t shocks[NSHOCK];
    float emit_acc;
} lstate_t;

struct renderer {
    int w, h, nth;
    float asp, s;                    /* s: pixels per unit (h/2) */
    uint16_t *cur, *prev, *ovl;      /* 4 x u16 per pixel */
    int *meshx, *meshy, gx, gy;      /* mesh of source coords, 16.16 pixel units */
    uint8_t *vig;                    /* radial falloff 0..255 */
    uint32_t *polar; int polar_w, polar_h;
    float t;
    uint32_t rng;
    part_t part[NPART];
    int npart_next;
    lstate_t ls[NLAYERS];
    float flash_env, shake_x, shake_y;
    /* frame context for workers */
    const preset_t *p; const perf_t *pf; const viz_in_t *in; const clipframe_t *clip;
    int job; int layer; uint32_t *out; int stride;
    float post_env, cmat[9], decay;
    /* thread pool */
    pthread_t th[MAXTH];
    struct { struct renderer *r; int idx; } targ[MAXTH];
    pthread_mutex_t mu; pthread_cond_t cv, done;
    int gen, pending, quit;
    int fast;                        /* 1: live screen (smooth fields per 2x2 block, clip without bilinear); 0: export, full detail */
};

static const uint8_t *g_logo; static int g_logo_w, g_logo_h;
void rn_set_logo(const uint8_t *a, int w, int h) { g_logo = a; g_logo_w = w; g_logo_h = h; }

/* ------------------------------------------------------------------ math */
static float SINT[4096];
static void init_tables(void) {
    static int done;
    if (done) return;
    for (int i = 0; i < 4096; i++) SINT[i] = sinf(i * TAU / 4096);
    done = 1;
}
static inline float fsin(float x) { int i = (int)(x * (4096 / TAU)); return SINT[i & 4095]; }
static inline float fcos(float x) { return fsin(x + PI / 2); }
static inline float fatan2(float y, float x) {
    float ax = fabsf(x), ay = fabsf(y), mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    if (mx < 1e-12f) return 0;
    float a = mn / mx, s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) r = PI / 2 - r;
    if (x < 0) r = PI - r;
    return y < 0 ? -r : r;
}
static inline float flog(float x) {   /* natural log, ~1e-4 accurate, no libm call */
    union { float f; uint32_t i; } u = { x };
    float e = (float)((int)((u.i >> 23) & 255) - 127);
    u.i = (u.i & 0x007fffff) | 0x3f800000;   /* mantissa in [1, 2) */
    float m = u.f;
    float l2 = e + (-1.7417939f + (2.8212026f + (-1.4699568f + (0.44717955f - 0.056570851f * m) * m) * m) * m);
    return l2 * 0.69314718f;
}
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float fracf(float x) { return x - floorf(x); }
static inline float sstep(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static inline uint32_t rnd(renderer_t *r) { r->rng ^= r->rng << 13; r->rng ^= r->rng >> 17; r->rng ^= r->rng << 5; return r->rng; }
static inline float frnd(renderer_t *r) { return (rnd(r) >> 8) * (1.0f / 16777216.0f); }

static void hsv(float h, float s, float v, float *r, float *g, float *b) {
    h = fracf(h) * 6; int i = (int)h; float f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i) { case 0: *r = v; *g = t; *b = p; break; case 1: *r = q; *g = v; *b = p; break; case 2: *r = p; *g = v; *b = t; break;
                 case 3: *r = p; *g = q; *b = v; break; case 4: *r = t; *g = p; *b = v; break; default: *r = v; *g = p; *b = q; }
}

/* ------------------------------------------------------------------ palettes */
typedef struct { float t; uint32_t c; } stop_t;
static const stop_t P_FIRE[] = { {0, 0x000000}, {0.25f, 0x5a0800}, {0.5f, 0xd83a00}, {0.75f, 0xffb21a}, {1, 0xfff6d0} };
static const stop_t P_ICE[] = { {0, 0x000814}, {0.3f, 0x063a7a}, {0.6f, 0x1aa6ff}, {0.85f, 0x9ef0ff}, {1, 0xffffff} };
static const stop_t P_NEON[] = { {0, 0xff1fa8}, {0.33f, 0x7a2bff}, {0.66f, 0x00e5ff}, {1, 0xff1fa8} };
static const stop_t P_GOLD[] = { {0, 0x1a0e00}, {0.35f, 0x7a4a08}, {0.65f, 0xe0a82a}, {0.85f, 0xffe08a}, {1, 0xfffbea} };
static const stop_t P_TOXIC[] = { {0, 0x001a05}, {0.4f, 0x2fbf00}, {0.7f, 0xc8ff1a}, {1, 0xfaffc0} };
static const stop_t P_CANDY[] = { {0, 0xff6fd8}, {0.25f, 0xffd36f}, {0.5f, 0x6fffd0}, {0.75f, 0x7f8bff}, {1, 0xff6fd8} };
static const stop_t P_SUNSET[] = { {0, 0x1b0236}, {0.35f, 0x8a1b6e}, {0.6f, 0xff4d4d}, {0.8f, 0xff9e3d}, {1, 0xfff07a} };
static const stop_t P_MONO[] = { {0, 0x000000}, {1, 0xffffff} };
static const stop_t P_TOON[] = { {0, 0xff2a2a}, {0.2f, 0xffd400}, {0.4f, 0x1fd94f}, {0.6f, 0x1f8bff}, {0.8f, 0xb03dff}, {1, 0xff2a2a} };

static void pal_stops(pal_t *p, const stop_t *s, int n) {
    for (int i = 0; i < 256; i++) {
        float t = i / 255.0f; int k = 0;
        while (k < n - 2 && t > s[k + 1].t) k++;
        float u = clampf((t - s[k].t) / (s[k + 1].t - s[k].t + 1e-9f), 0, 1);
        uint32_t a = s[k].c, b = s[k + 1].c;
        p->r[i] = (((a >> 16) & 255) * (1 - u) + ((b >> 16) & 255) * u) / 255.0f;
        p->g[i] = (((a >> 8) & 255) * (1 - u) + ((b >> 8) & 255) * u) / 255.0f;
        p->b[i] = ((a & 255) * (1 - u) + (b & 255) * u) / 255.0f;
    }
}

/* rotates the hue of a palette in place by `h` turns and sets its saturation scale */
static void pal_hue(pal_t *p, float h, float sat) {
    float c = cosf(h * TAU), s = sinf(h * TAU);
    /* rotation about the grey axis */
    float k = (1 - c) / 3, q = sqrtf(1.0f / 3) * s;
    float m[9] = { c + k, k - q, k + q, k + q, c + k, k - q, k - q, k + q, c + k };
    for (int i = 0; i < 256; i++) {
        float r = p->r[i], g = p->g[i], b = p->b[i];
        float nr = m[0] * r + m[1] * g + m[2] * b, ng = m[3] * r + m[4] * g + m[5] * b, nb = m[6] * r + m[7] * g + m[8] * b;
        float l = 0.3f * nr + 0.59f * ng + 0.11f * nb;
        p->r[i] = clampf(l + (nr - l) * sat, 0, 1.5f); p->g[i] = clampf(l + (ng - l) * sat, 0, 1.5f); p->b[i] = clampf(l + (nb - l) * sat, 0, 1.5f);
    }
}

static void build_pal(pal_t *p, const layer_t *L, float hue_shift) {
    switch (L->color) {
    case CM_SOLID: case CM_DUO: case CM_RAINBOW:
        for (int i = 0; i < 256; i++) {
            float t = i / 255.0f, h;
            if (L->color == CM_SOLID) h = L->hue;
            else if (L->color == CM_DUO) { float u = 0.5f - 0.5f * cosf(t * TAU); h = L->hue + (L->hue2 - L->hue) * u; }
            else h = L->hue + t;
            hsv(h + hue_shift, L->sat, 1, &p->r[i], &p->g[i], &p->b[i]);
        }
        return;
    case CM_FIRE: pal_stops(p, P_FIRE, 5); break;
    case CM_ICE: pal_stops(p, P_ICE, 5); break;
    case CM_NEON: pal_stops(p, P_NEON, 4); break;
    case CM_GOLD: pal_stops(p, P_GOLD, 5); break;
    case CM_TOXIC: pal_stops(p, P_TOXIC, 4); break;
    case CM_CANDY: pal_stops(p, P_CANDY, 5); break;
    case CM_SUNSET: pal_stops(p, P_SUNSET, 5); break;
    case CM_MONO: pal_stops(p, P_MONO, 2); break;
    default: pal_stops(p, P_TOON, 6); break;
    }
    /* a named palette keeps its colours at the default hue (0.55, layer_default): before, that default turned every named
     * palette by 0.55 turns (gold came out blue, fire turquoise); the hue now shifts it relative to the default */
    float sh = L->hue - 0.55f + hue_shift;
    if (fabsf(sh) > 1e-4f || L->sat != 1) pal_hue(p, sh, L->sat);
}

/* ------------------------------------------------------------------ thread pool */
static void run_job(renderer_t *r, int y0, int y1);

static void *worker(void *arg) {
    renderer_t *r = *(renderer_t **)arg;
    int idx = ((int *)((renderer_t **)arg + 1))[0], seen = 0;
#if defined(JV_DESKTOP)
    /* the desktop host decides */
#elif defined(__aarch64__)
    if (sysconf(_SC_NPROCESSORS_ONLN) >= 8) {   /* Live III: big cores 5-6 (4 is the screen thread, 7 stays MPC's) */
        cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(5 + idx % 2, &cs); sched_setaffinity(0, sizeof cs, &cs);
    }
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#else
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 14);   /* Live 1: the beat comes first */
#endif
    pthread_mutex_lock(&r->mu);
    while (!r->quit) {
        while (!r->quit && r->gen == seen) pthread_cond_wait(&r->cv, &r->mu);
        if (r->quit) break;
        seen = r->gen;
        pthread_mutex_unlock(&r->mu);
        int n = r->nth, k = idx + 1;
        run_job(r, r->h * k / n, r->h * (k + 1) / n);
        pthread_mutex_lock(&r->mu);
        if (--r->pending == 0) pthread_cond_signal(&r->done);
    }
    pthread_mutex_unlock(&r->mu);
    return NULL;
}

#ifdef RN_PROFILE
#include <time.h>
double rn_prof[4];
static double pnow(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }
#endif
static void par_(renderer_t *r, int job);
static void par(renderer_t *r, int job) {
#ifdef RN_PROFILE
    double t0 = pnow(); par_(r, job); rn_prof[job] += pnow() - t0;
#else
    par_(r, job);
#endif
}
static void par_(renderer_t *r, int job) {
    r->job = job;
    if (r->nth <= 1) { run_job(r, 0, r->h); return; }
    pthread_mutex_lock(&r->mu);
    r->pending = r->nth - 1; r->gen++;
    pthread_cond_broadcast(&r->cv);
    pthread_mutex_unlock(&r->mu);
    run_job(r, 0, r->h / r->nth);
    pthread_mutex_lock(&r->mu);
    while (r->pending) pthread_cond_wait(&r->done, &r->mu);
    pthread_mutex_unlock(&r->mu);
}

/* ------------------------------------------------------------------ setup */
static void resample(const uint16_t *src, int sw, int sh, uint16_t *dst, int dw, int dh) {
    for (int y = 0; y < dh; y++) {
        const uint16_t *row = src + (size_t)(y * sh / dh) * sw * 4;
        for (int x = 0; x < dw; x++) memcpy(dst + ((size_t)y * dw + x) * 4, row + (size_t)(x * sw / dw) * 4, 8);
    }
}

static int alloc_bufs(renderer_t *r, int w, int h) {
    uint16_t *oc = r->cur, *op = r->prev; int ow = r->w, oh = r->h;
    free(r->ovl); free(r->meshx); free(r->meshy); free(r->vig);
    r->cur = r->prev = r->ovl = NULL;
    r->w = w; r->h = h; r->asp = (float)w / h; r->s = h * 0.5f;
    r->gx = 48; r->gy = (int)(48 / r->asp + 0.5f); if (r->gy < 12) r->gy = 12;
    size_t n = (size_t)w * h * 4;
    r->cur = calloc(n, 2); r->prev = calloc(n, 2); r->ovl = calloc(n, 2);
    if (oc && op && r->cur && r->prev && ow > 0 && oh > 0) { resample(oc, ow, oh, r->cur, w, h); resample(op, ow, oh, r->prev, w, h); }   /* keep the picture */
    free(oc); free(op);
    r->meshx = calloc((size_t)(r->gx + 1) * (r->gy + 1), sizeof(int));
    r->meshy = calloc((size_t)(r->gx + 1) * (r->gy + 1), sizeof(int));
    r->vig = malloc((size_t)w * h);
    if (!r->cur || !r->prev || !r->ovl || !r->meshx || !r->meshy || !r->vig) return 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float nx = (x - w * 0.5f) / (w * 0.5f), ny = (y - h * 0.5f) / (h * 0.5f);
            float d = (nx * nx + ny * ny) * 0.5f;
            r->vig[y * w + x] = (uint8_t)(clampf(d, 0, 1) * 255);
        }
    return 1;
}

renderer_t *rn_create(int w, int h, int threads) {
    init_tables();
    renderer_t *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    if (!alloc_bufs(r, w, h)) { rn_destroy(r); return NULL; }
    r->rng = 0x9e3779b9u;
    r->nth = threads < 1 ? 1 : threads > MAXTH ? MAXTH : threads;
    pthread_mutex_init(&r->mu, NULL); pthread_cond_init(&r->cv, NULL); pthread_cond_init(&r->done, NULL);
    for (int i = 0; i < r->nth - 1; i++)
    {
        r->targ[i].r = r; r->targ[i].idx = i;
        if (pthread_create(&r->th[i], NULL, worker, &r->targ[i])) { r->nth = i + 1; break; }
    }
    return r;
}

void rn_destroy(renderer_t *r) {
    if (!r) return;
    pthread_mutex_lock(&r->mu); r->quit = 1; pthread_cond_broadcast(&r->cv); pthread_mutex_unlock(&r->mu);
    for (int i = 0; i < r->nth - 1; i++) pthread_join(r->th[i], NULL);
    free(r->cur); free(r->prev); free(r->ovl); free(r->meshx); free(r->meshy); free(r->vig); free(r->polar);
    free(r);
}

int rn_resize(renderer_t *r, int w, int h) {
    if (w == r->w && h == r->h) return 1;
    return alloc_bufs(r, w, h);
}
void rn_size(renderer_t *r, int *w, int *h) { *w = r->w; *h = r->h; }
void rn_set_fast(renderer_t *r, int on) { if (r) r->fast = on ? 1 : 0; }
float rn_time(renderer_t *r) { return r->t; }
void rn_seed(renderer_t *r, uint32_t seed) { r->rng = seed ? seed : 1; }

void rn_reset(renderer_t *r) {
    memset(r->cur, 0, (size_t)r->w * r->h * 8);
    memset(r->prev, 0, (size_t)r->w * r->h * 8);
    for (int i = 0; i < NPART; i++) r->part[i].life = 0;
    for (int l = 0; l < NLAYERS; l++) { memset(r->ls[l].bolts, 0, sizeof r->ls[l].bolts); memset(r->ls[l].shocks, 0, sizeof r->ls[l].shocks); r->ls[l].stars_init = 0; }
}

/* ------------------------------------------------------------------ pixel blending */
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline void blend_px(uint16_t *d, float cr, float cg, float cb, float a, int mode) {
    /* c* colour 0..1+, a coverage*opacity 0..1. Integer maths: this runs for every pixel of every layer */
    int ai = (int)(a * 256.0f);
    if (ai <= 0) return;
    if (ai > 256) ai = 256;
    float k = a * 65535.0f;
    int c[3] = { clampi((int)(cr * k), 0, 98302), clampi((int)(cg * k), 0, 98302), clampi((int)(cb * k), 0, 98302) };
    for (int i = 0; i < 3; i++) {
        int v = d[i], cp = c[i];
        switch (mode) {
        case BL_ADD: v += cp; break;
        case BL_SCREEN: { int cc = cp > 65535 ? 65535 : cp; v = v + cc - (int)(((unsigned)v * (unsigned)cc) >> 16); break; }
        case BL_MIX: v = v - ((v * ai) >> 8) + cp; break;
        case BL_MULT: v = v - ((v * ai) >> 8) + (int)(((long long)v * cp) >> 16); break;
        case BL_DIFF: v = v > cp ? v - cp : cp - v; break;
        default: if (cp > v) v = cp; break;
        }
        d[i] = (uint16_t)(v > 65535 ? 65535 : v < 0 ? 0 : v);
    }
}

typedef struct { renderer_t *r; uint16_t *buf; int mode; } canvas_t;

static inline void to_px(renderer_t *r, float x, float y, float *px, float *py) { *px = x * r->s + r->w * 0.5f; *py = r->h * 0.5f - y * r->s; }

/* soft capsule (line segment), radius rad (units), colour, alpha */
static void draw_line(canvas_t *c, float x0, float y0, float x1, float y1, float rad, float cr, float cg, float cb, float a) {
    renderer_t *r = c->r;
    float ax, ay, bx, by; to_px(r, x0, y0, &ax, &ay); to_px(r, x1, y1, &bx, &by);
    float R = rad * r->s; if (R < 0.6f) { a *= R / 0.6f; R = 0.6f; }
    float soft = 1.0f;
    int minx = (int)floorf((ax < bx ? ax : bx) - R - soft), maxx = (int)ceilf((ax > bx ? ax : bx) + R + soft);
    int miny = (int)floorf((ay < by ? ay : by) - R - soft), maxy = (int)ceilf((ay > by ? ay : by) + R + soft);
    if (minx < 0) minx = 0; if (miny < 0) miny = 0; if (maxx > r->w - 1) maxx = r->w - 1; if (maxy > r->h - 1) maxy = r->h - 1;
    if (minx > maxx || miny > maxy) return;
    float dx = bx - ax, dy = by - ay, L2 = dx * dx + dy * dy + 1e-6f;
    for (int y = miny; y <= maxy; y++) {
        uint16_t *row = c->buf + (size_t)y * r->w * 4;
        for (int x = minx; x <= maxx; x++) {
            float px = x + 0.5f - ax, py = y + 0.5f - ay;
            float t = clampf((px * dx + py * dy) / L2, 0, 1);
            float ex = px - t * dx, ey = py - t * dy, d = sqrtf(ex * ex + ey * ey) - R;
            if (d >= soft) continue;
            float cov = d <= -soft ? 1 : (soft - d) * (0.5f / soft);
            blend_px(row + x * 4, cr, cg, cb, a * cov, c->mode);
        }
    }
}

/* a glowing line: core + halo */
static void glow_line(canvas_t *c, float x0, float y0, float x1, float y1, float rad, float cr, float cg, float cb, float a) {
    draw_line(c, x0, y0, x1, y1, rad * 3.2f, cr, cg, cb, a * 0.16f);
    draw_line(c, x0, y0, x1, y1, rad, cr, cg, cb, a);
}

/* shapes by signed distance. kind: 0 circle, 1..6 polygon with kind+2 sides, 7 star; outline 0 = filled else width (units) */
static float poly_sdf(float px, float py, float R, int kind, float rot) {
    float d = sqrtf(px * px + py * py);
    if (kind == 0) return d - R;
    float a = fatan2(py, px) - rot;
    if (kind == 7) {   /* 5-point star */
        float seg = TAU / 5, u = a / seg; u = (u - floorf(u)) * seg - seg / 2;
        float t = fabsf(u) / (seg / 2);
        float rr = R * (0.45f + 0.55f * t * t);
        return (d - rr * (1 - 0.15f * (1 - t))) * 0.8f;
    }
    int n = kind + 2;
    float seg = TAU / n, u = a / seg; u = (u - floorf(u)) * seg - seg / 2;
    return d * fcos(u) - R * fcos(seg / 2);
}

static void draw_shape(canvas_t *c, float cx, float cy, float R, int kind, float rot, float outline, const pal_t *pal, float a, float hue_t) {
    renderer_t *r = c->r;
    float px0, py0; to_px(r, cx, cy, &px0, &py0);
    float Rp = R * r->s, ow = outline * r->s, ext = Rp + (ow > 0 ? ow : 0) + 2;
    if (Rp < 0.5f) return;
    int minx = (int)(px0 - ext), maxx = (int)(px0 + ext), miny = (int)(py0 - ext), maxy = (int)(py0 + ext);
    if (minx < 0) minx = 0; if (miny < 0) miny = 0; if (maxx > r->w - 1) maxx = r->w - 1; if (maxy > r->h - 1) maxy = r->h - 1;
    float inv = 1.0f / r->s;
    for (int y = miny; y <= maxy; y++) {
        uint16_t *row = c->buf + (size_t)y * r->w * 4;
        float qy = -(y + 0.5f - py0) * inv;
        for (int x = minx; x <= maxx; x++) {
            float qx = (x + 0.5f - px0) * inv;
            float d = poly_sdf(qx, qy, R, kind, rot) * r->s;
            float cov, shade;
            if (ow > 0) { float e = fabsf(d) - ow * 0.5f; if (e >= 1) continue; cov = e <= -1 ? 1 : (1 - e) * 0.5f; shade = 1; }
            else { if (d >= 1) continue; cov = d <= -1 ? 1 : (1 - d) * 0.5f; shade = clampf(-d / (Rp + 1), 0, 1); }
            int pi = (int)(fracf(hue_t + shade * 0.35f) * 255);
            blend_px(row + x * 4, pal->r[pi], pal->g[pi], pal->b[pi], a * cov * (0.55f + 0.45f * (1 - shade)), c->mode);
        }
    }
}

static void draw_dot(canvas_t *c, float x, float y, float rad, float cr, float cg, float cb, float a) {
    renderer_t *r = c->r;
    float px, py; to_px(r, x, y, &px, &py);
    float R = rad * r->s;
    if (R < 1.2f) {   /* bilinear splat */
        int ix = (int)floorf(px - 0.5f), iy = (int)floorf(py - 0.5f);
        float fx = px - 0.5f - ix, fy = py - 0.5f - iy, w4[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
        a *= R / 1.2f + 0.2f;
        for (int k = 0; k < 4; k++) {
            int xx = ix + (k & 1), yy = iy + (k >> 1);
            if ((unsigned)xx < (unsigned)r->w && (unsigned)yy < (unsigned)r->h)
                blend_px(c->buf + ((size_t)yy * r->w + xx) * 4, cr, cg, cb, a * w4[k], c->mode);
        }
        return;
    }
    int minx = (int)(px - R - 1), maxx = (int)(px + R + 1), miny = (int)(py - R - 1), maxy = (int)(py + R + 1);
    if (minx < 0) minx = 0; if (miny < 0) miny = 0; if (maxx > r->w - 1) maxx = r->w - 1; if (maxy > r->h - 1) maxy = r->h - 1;
    float inv = 1.0f / (R * R);
    for (int yy = miny; yy <= maxy; yy++) {
        uint16_t *row = c->buf + (size_t)yy * r->w * 4;
        for (int xx = minx; xx <= maxx; xx++) {
            float dx = xx + 0.5f - px, dy = yy + 0.5f - py, q = (dx * dx + dy * dy) * inv;
            if (q >= 1) continue;
            float f = (1 - q); f *= f;
            blend_px(row + xx * 4, cr, cg, cb, a * f, c->mode);
        }
    }
}

/* ------------------------------------------------------------------ reactivity */
static float srcval(const viz_in_t *in, int src) {
    switch (src) {
    case SRC_LEVEL: return in->level;
    case SRC_BASS: return in->bass;
    case SRC_MID: return in->mid;
    case SRC_TREB: return in->treb;
    case SRC_KICK: return in->kick;
    case SRC_SNARE: return in->snare;
    case SRC_HAT: return in->hat;
    case SRC_BEAT: { float b = 1 - in->beat; return b * b * b; }
    case SRC_PADS: return in->pad;
    default: return 0;
    }
}
static int srchit(const viz_in_t *in, int src) {
    switch (src) {
    case SRC_KICK: case SRC_BASS: return in->kick_hit;
    case SRC_SNARE: case SRC_MID: return in->snare_hit;
    case SRC_HAT: case SRC_TREB: return in->hat_hit;
    case SRC_BEAT: return in->beat_hit;
    case SRC_PADS: return in->pad_hit;
    case SRC_LEVEL: return in->kick_hit + in->snare_hit;
    default: return 0;
    }
}

/* ------------------------------------------------------------------ per-pixel jobs */
enum { JOB_WARP, JOB_FIELD, JOB_POST, JOB_COPY };

static void job_warp(renderer_t *r, int y0, int y1) {
    const int w = r->w, h = r->h, gx = r->gx, gy = r->gy, edge = r->p->edge;
    const uint16_t *src = r->prev;
    int32_t m[9];   /* 12-bit fixed point: 65535 * 4096 * 3 fits in 32 bits, no 64-bit multiply in the inner loop */
    for (int i = 0; i < 9; i++) m[i] = (int32_t)(r->cmat[i] * r->decay * 4096);
    const int diag = m[1] == 0 && m[2] == 0 && m[3] == 0 && m[5] == 0 && m[6] == 0 && m[7] == 0 && m[0] == m[4] && m[4] == m[8];
    const int32_t m0 = m[0];
    for (int y = y0; y < y1; y++) {
        float fy = (y + 0.5f) * gy / h; int j = (int)fy; if (j >= gy) j = gy - 1; float ty = fy - j;
        int32_t tyq = (int32_t)(ty * 65536);
        uint16_t *dst = r->cur + (size_t)y * w * 4;
        for (int i = 0; i < gx; i++) {
            int x0 = i * w / gx, x1 = (i + 1) * w / gx;
            if (x1 <= x0) continue;
            int a = j * (gx + 1) + i, b = a + 1, c = a + gx + 1, d = c + 1;
            int64_t lx0 = r->meshx[a] + (((int64_t)(r->meshx[c] - r->meshx[a]) * tyq) >> 16);
            int64_t ly0 = r->meshy[a] + (((int64_t)(r->meshy[c] - r->meshy[a]) * tyq) >> 16);
            int64_t lx1 = r->meshx[b] + (((int64_t)(r->meshx[d] - r->meshx[b]) * tyq) >> 16);
            int64_t ly1 = r->meshy[b] + (((int64_t)(r->meshy[d] - r->meshy[b]) * tyq) >> 16);
            int n = x1 - x0;
            int32_t sx = (int32_t)lx0, sy = (int32_t)ly0, dsx = (int32_t)((lx1 - lx0) / n), dsy = (int32_t)((ly1 - ly0) / n);
            for (int x = x0; x < x1; x++, sx += dsx, sy += dsy) {
                int ix = sx >> 16, iy = sy >> 16;
                uint32_t fx = (sx >> 8) & 255, fyq = (sy >> 8) & 255;
                const uint16_t *p00, *p01, *p10, *p11;
                if ((unsigned)ix < (unsigned)(w - 1) && (unsigned)iy < (unsigned)(h - 1)) {
                    p00 = src + ((size_t)iy * w + ix) * 4; p01 = p00 + 4; p10 = p00 + w * 4; p11 = p10 + 4;
                } else {
                    int xa = ix, xb = ix + 1, ya = iy, yb = iy + 1;
                    if (edge == ED_BLACK && (ix < -1 || iy < -1 || ix >= w || iy >= h)) { dst[x * 4] = dst[x * 4 + 1] = dst[x * 4 + 2] = 0; continue; }
                    if (edge == ED_WRAP) {
                        xa = ((xa % w) + w) % w; xb = ((xb % w) + w) % w; ya = ((ya % h) + h) % h; yb = ((yb % h) + h) % h;
                    } else if (edge == ED_MIRROR) {
                        int pw = 2 * w, ph = 2 * h;
                        xa = ((xa % pw) + pw) % pw; if (xa >= w) xa = pw - 1 - xa;
                        xb = ((xb % pw) + pw) % pw; if (xb >= w) xb = pw - 1 - xb;
                        ya = ((ya % ph) + ph) % ph; if (ya >= h) ya = ph - 1 - ya;
                        yb = ((yb % ph) + ph) % ph; if (yb >= h) yb = ph - 1 - yb;
                    } else {
                        xa = xa < 0 ? 0 : xa >= w ? w - 1 : xa; xb = xb < 0 ? 0 : xb >= w ? w - 1 : xb;
                        ya = ya < 0 ? 0 : ya >= h ? h - 1 : ya; yb = yb < 0 ? 0 : yb >= h ? h - 1 : yb;
                    }
                    p00 = src + ((size_t)ya * w + xa) * 4; p01 = src + ((size_t)ya * w + xb) * 4;
                    p10 = src + ((size_t)yb * w + xa) * 4; p11 = src + ((size_t)yb * w + xb) * 4;
                }
                int32_t c3[3];
                for (int k = 0; k < 3; k++) {
                    int32_t t0 = p00[k] + (((int32_t)(p01[k] - p00[k]) * (int32_t)fx) >> 8);
                    int32_t t1 = p10[k] + (((int32_t)(p11[k] - p10[k]) * (int32_t)fx) >> 8);
                    c3[k] = t0 + (((t1 - t0) * (int32_t)fyq) >> 8);
                }
                if (diag) {   /* no colour drift: just the fade */
                    for (int k = 0; k < 3; k++) { int32_t v = ((m0 * c3[k]) >> 12) - 40; dst[x * 4 + k] = (uint16_t)(v < 0 ? 0 : v > 65535 ? 65535 : v); }
                } else
                for (int k = 0; k < 3; k++) {
                    int32_t v = ((m[k * 3] * c3[0] + m[k * 3 + 1] * c3[1] + m[k * 3 + 2] * c3[2]) >> 12) - 40;
                    dst[x * 4 + k] = (uint16_t)(v < 0 ? 0 : v > 65535 ? 65535 : v);
                }
            }
        }
    }
}

/* full-screen procedural layers */
static void job_field(renderer_t *r, int y0, int y1) {
    const layer_t *L = &r->p->L[r->layer];
    lstate_t *S = &r->ls[r->layer];
    const pal_t *pal = &S->pal;
    uint16_t *buf = L->layer_fb ? r->cur : r->ovl;
    const int w = r->w, mode = L->blend;
    const float inv = 1.0f / r->s, t = r->t, sz = S->size_e, br = S->bright_e, cnt = L->count, spd = L->speed;
    const float ox = L->x + S->move_x, oy = L->y + S->move_y, shp = L->shape, th = L->thick;
    const float ph = S->phase, spin = S->spin_acc, huet = S->hue_acc;
    const viz_in_t *in = r->in;
    const float fbn = L->layer_fb ? clampf((1 - r->p->decay) * 5, 0.12f, 1) : 1;
    float powlut[1024];
    if (L->type == LT_LASERS) { float sharp = 6 + th * 60; for (int i = 0; i < 1024; i++) powlut[i] = powf(i / 1023.0f, sharp); }
    /* blobs: positions for this frame */
    float bx[12], by[12], brad[12]; int nb = (int)cnt; if (nb < 1) nb = 1; if (nb > 12) nb = 12;
    if (L->type == LT_BLOBS)
        for (int k = 0; k < nb; k++) {
            float u = ph * (0.6f + 0.13f * k) + k * 1.7f;
            bx[k] = ox + r->asp * 0.62f * fsin(u * 0.9f + k) * fcos(u * 0.37f + k * 2.1f);
            by[k] = oy + 0.62f * fsin(u * 0.71f + k * 0.8f);
            float q = sz * 0.24f * (0.7f + 0.3f * fsin(u * 1.3f + k)); brad[k] = q * q;
        }
    /* live screen: the smooth procedural fields are worked out once per 2x2 block (a quarter of the maths) */
    const int fs = r->fast && L->type != LT_CLIP && L->type != LT_DOTS && L->type != LT_GRID ? 2 : 1;
    const float half = fs == 2 ? 1.0f : 0.5f;
    for (int y = y0; y < y1; y += fs) {
        uint16_t *row = buf + (size_t)y * w * 4;
        uint16_t *row2 = fs == 2 && y + 1 < y1 ? row + (size_t)w * 4 : NULL;
        float qy = -(y + half - r->h * 0.5f) * inv;
        for (int x = 0; x < w; x += fs) {
            float qx = (x + half - w * 0.5f) * inv;
            float px = qx - ox, py = qy - oy, v = 0, ci = 0;
            switch (L->type) {
            case LT_TUNNEL: {
                float rr = sqrtf(px * px + py * py) + 1e-4f, a = fatan2(py, px);
                float depth = sz * 0.6f / rr + ph, ang = a * (1.0f / TAU) * (int)(cnt < 1 ? 1 : cnt) + spin;
                float pat;
                if (shp < 0.34f) pat = ((int)floorf(depth * 2) + (int)floorf(ang * 2)) & 1 ? 1.0f : 0.15f;
                else if (shp < 0.67f) pat = 0.5f + 0.5f * fsin(depth * TAU);
                else pat = sstep(0.4f, 0.5f, fabsf(fracf(ang) - 0.5f) * 2) * (0.6f + 0.4f * fsin(depth * TAU * 0.5f));
                float fog = clampf(rr * 1.6f, 0, 1);
                v = pat * fog; ci = fracf(depth * 0.12f + huet);
                break; }
            case LT_PLASMA: {
                float f = 2.2f / (sz + 0.15f);
                float s = fsin(px * f + ph) + fsin(py * f * 1.27f - ph * 0.71f) + fsin((px + py) * f * 0.73f + ph * 1.13f)
                        + fsin(sqrtf(px * px + py * py) * f * 1.6f - ph * 1.31f);
                ci = fracf(s * 0.125f + 0.5f + huet);
                v = shp > 0.5f ? sstep(0.35f, 0.65f, 0.5f + 0.5f * fsin(s * PI * (1 + cnt * 0.25f))) : 0.55f + 0.45f * fsin(s * 1.3f);
                break; }
            case LT_CHEVRON: {
                float ax = fabsf(px), ay = fabsf(py);
                float dmd = ax + ay, sq = ax > ay ? ax : ay, cir = sqrtf(px * px + py * py), d;
                if (shp < 0.5f) d = dmd + (sq - dmd) * (shp * 2); else d = sq + (cir - sq) * ((shp - 0.5f) * 2);
                float bands = 0.5f + 0.5f * fsin((d * (cnt + 1) * 2.5f / (sz + 0.2f) - ph) * TAU * 0.5f);
                float hard = 0.5f - th * 0.45f;
                v = sstep(hard, 1 - hard, bands); ci = fracf(d * 0.3f + huet);
                break; }
            case LT_GRID: {
                float hz = shp * 0.8f - 0.1f, yy = hz - qy;
                if (yy > 0.01f) {
                    float z = 0.42f / yy, gxv = fracf(qx * z * (cnt * 0.18f + 0.6f) + 0.5f), gzv = fracf(z * 1.2f - ph);
                    float lw = th * 0.08f + 0.02f;
                    float l1 = sstep(lw * z * 0.6f + 0.02f, 0, fabsf(gxv - 0.5f) - (0.5f - lw)), l2 = 1 - sstep(0, lw * 2 + 0.02f, fabsf(gzv - 0.5f) * 2 - (1 - lw * 2));
                    l1 = gxv < lw || gxv > 1 - lw ? 1 : 0;
                    l2 = gzv < lw * 2 || gzv > 1 - lw * 2 ? 1 : 0;
                    float fog = clampf(yy * 2.4f, 0, 1);
                    v = (l1 > l2 ? l1 : l2) * fog; ci = fracf(0.55f + yy * 0.4f + huet);
                } else {
                    float sy = qy - hz, sr = sqrtf(qx * qx + (sy - sz * 0.45f) * (sy - sz * 0.45f));
                    float sun = sr < sz * 0.38f ? 1 : 0;
                    if (sun && sy < sz * 0.45f) { float st = fracf((sz * 0.45f - sy) * 14); if (st < (sz * 0.45f - sy) * 1.6f) sun = 0; }
                    v = sun * 0.95f + clampf(0.12f - sy * 0.25f, 0, 0.12f); ci = fracf(0.1f + sy * 0.5f + huet);
                }
                break; }
            case LT_LASERS: {
                float a = fatan2(py, px) + spin, rr = sqrtf(px * px + py * py);
                int n = (int)cnt; if (n < 1) n = 1;
                float u = 0.5f + 0.5f * fcos(a * n);
                u = powlut[(int)(u * 1023)];
                v = u * clampf(1.2f - rr / (sz * 1.6f + 0.1f), 0, 1); ci = fracf(rr * 0.4f + huet + a * (0.5f / PI));
                break; }
            case LT_BLOBS: {
                float f = 0;
                for (int k = 0; k < nb; k++) { float dx = qx - bx[k], dy = qy - by[k]; f += brad[k] / (dx * dx + dy * dy + 1e-4f); }
                float edge_ = 0.18f + th * 0.3f;
                v = sstep(1 - edge_, 1 + edge_, f) * 0.85f + clampf(f * 0.12f, 0, 0.3f);
                ci = fracf(clampf(f * 0.25f, 0, 1) * 0.7f + huet);
                break; }
            case LT_DOTS: {
                int n = (int)(cnt * 2 + 6); float cell = 2.0f / n;
                float cxv = floorf(qx / cell) * cell + cell * 0.5f, cyv = floorf(qy / cell) * cell + cell * 0.5f;
                float dx = qx - cxv, dy = qy - cyv, dist = sqrtf(cxv * cxv + cyv * cyv);
                int bi = (int)(clampf(dist / (r->asp + 0.01f), 0, 0.999f) * AN_BANDS);
                float lvl = in->spec[bi] * (0.5f + sz) + 0.08f;
                float rad = cell * 0.5f * clampf(lvl, 0, 1);
                float d = sqrtf(dx * dx + dy * dy);
                v = clampf((rad - d) * r->s * 0.8f, 0, 1); ci = fracf(dist * 0.35f + huet - ph * 0.05f);
                break; }
            case LT_SPIRAL: {
                float rr = sqrtf(px * px + py * py) + 1e-4f, a = fatan2(py, px);
                int arms = (int)cnt; if (arms < 1) arms = 1;
                float lr = flog(rr);
                float u = a * arms + lr * (2.5f + sz * 6) - ph * 2 + spin * arms;
                float s = 0.5f + 0.5f * fsin(u);
                float hard = 0.48f - th * 0.45f; if (hard < 0.02f) hard = 0.02f;
                v = sstep(hard, 1 - hard, s) * clampf(rr * 2.2f, 0, 1) * clampf(1.6f - rr * 0.7f, 0, 1);
                ci = fracf(lr * 0.2f + huet);
                break; }
            case LT_CLIP: {
                const clipframe_t *cf = r->clip;
                if (!cf || !cf->rgb) {   /* no clip loaded yet: a soft placeholder field */
                    float q = fsin(px * 2.1f + ph) + fsin(py * 2.7f - ph * 0.7f) + fsin((px + py) * 1.7f + ph * 1.1f);
                    v = 0.25f + 0.2f * fsin(q * 1.3f); ci = fracf(q * 0.12f + huet + 0.5f); break; }
                float fit = (float)cf->w / cf->h, sc = sz < 0.05f ? 0.05f : sz;
                float uvx, uvy;   /* cover the canvas */
                if (fit > r->asp) { uvy = -py / sc; uvx = px / (sc * fit); }
                else { uvx = px / (sc * r->asp); uvy = -py / (sc * r->asp / fit); }
                float sxp = (uvx * 0.5f + 0.5f) * cf->w, syp = (uvy * 0.5f + 0.5f) * cf->h;
                if (sxp < 0 || syp < 0 || sxp >= cf->w - 1 || syp >= cf->h - 1) { v = 0; break; }
                int ix = (int)sxp, iy = (int)syp;
                const uint8_t *q0 = cf->rgb + ((size_t)iy * cf->w + ix) * 3;
                float cc[3];
                if (r->fast) for (int k = 0; k < 3; k++) cc[k] = q0[k] * (1.0f / 255);   /* screen: nearest (the clip is about canvas size) */
                else {
                    const uint8_t *q1 = q0 + cf->w * 3; float fx = sxp - ix, fy = syp - iy;
                    for (int k = 0; k < 3; k++) { float a0 = q0[k] + (q0[k + 3] - q0[k]) * fx, a1 = q1[k] + (q1[k + 3] - q1[k]) * fx; cc[k] = (a0 + (a1 - a0) * fy) * (1.0f / 255); }
                }
                float lum = 0.3f * cc[0] + 0.59f * cc[1] + 0.11f * cc[2];
                for (int k = 0; k < 3; k++) cc[k] = lum + (cc[k] - lum) * L->sat;
                if (L->color == CM_TOON) for (int k = 0; k < 3; k++) cc[k] = floorf(cc[k] * 4 + 0.5f) / 4;
                float a = br * cf->alpha * fbn;
                if (cf->key || L->shape > 0.5f) a *= sstep(0.06f, 0.2f, lum);
                if (L->color >= CM_FIRE && L->color != CM_TOON) { int pi = (int)(clampf(lum, 0, 1) * 255); cc[0] = pal->r[pi] * (0.3f + lum); cc[1] = pal->g[pi] * (0.3f + lum); cc[2] = pal->b[pi] * (0.3f + lum); }
                blend_px(row + x * 4, cc[0], cc[1], cc[2], clampf(a, 0, 1), mode);
                continue; }
            default: v = 0; break;
            }
            if (v <= 0.002f) continue;
            int pi = (int)(ci * 255.0f) & 255;
            float al = clampf(v * br * fbn, 0, 1);
            blend_px(row + x * 4, pal->r[pi], pal->g[pi], pal->b[pi], al, mode);
            if (fs == 2) {
                if (x + 1 < w) blend_px(row + (x + 1) * 4, pal->r[pi], pal->g[pi], pal->b[pi], al, mode);
                if (row2) { blend_px(row2 + x * 4, pal->r[pi], pal->g[pi], pal->b[pi], al, mode); if (x + 1 < w) blend_px(row2 + (x + 1) * 4, pal->r[pi], pal->g[pi], pal->b[pi], al, mode); }
            }
        }
    }
}

/* post: canvas -> XRGB8888. All integer: a polar table for the kaleidoscope, 16.16 coordinates, a tone table. */
static int32_t COS16[4096];   /* cos * 65536, 4096 steps per turn */
static void init_cos16(void) { static int done; if (done) return; for (int i = 0; i < 4096; i++) COS16[i] = (int32_t)lrintf(cosf(i * TAU / 4096) * 65536); done = 1; }

/* polar table of the canvas (radius in 1/16 pixel, angle 0..65535 per turn) */
static void ensure_polar(renderer_t *r) {
    if (r->polar && r->polar_w == r->w && r->polar_h == r->h) return;
    free(r->polar);
    r->polar = malloc((size_t)r->w * r->h * sizeof(uint32_t));
    if (!r->polar) return;
    r->polar_w = r->w; r->polar_h = r->h;
    float cx = r->w * 0.5f, cy = r->h * 0.5f;
    for (int y = 0; y < r->h; y++)
        for (int x = 0; x < r->w; x++) {
            float dx = x + 0.5f - cx, dy = cy - (y + 0.5f);
            float rr = sqrtf(dx * dx + dy * dy) * 16, a = atan2f(dy, dx);
            uint32_t ai = (uint32_t)(int32_t)lrintf(a * (65536.0f / TAU)) & 0xffff;
            uint32_t ri = rr > 65535 ? 65535 : (uint32_t)rr;
            r->polar[(size_t)y * r->w + x] = (ri << 16) | ai;
        }
}

static inline void samp_i(const uint16_t *src, int w, int h, int32_t sx, int32_t sy, int *c) {   /* 16.16 coords, bilinear */
    int ix = sx >> 16, iy = sy >> 16, fx = (sx >> 8) & 255, fy = (sy >> 8) & 255;
    if (ix < 0) { ix = 0; fx = 0; } else if (ix > w - 2) { ix = w - 2; fx = 255; }
    if (iy < 0) { iy = 0; fy = 0; } else if (iy > h - 2) { iy = h - 2; fy = 255; }
    const uint16_t *q0 = src + ((size_t)iy * w + ix) * 4, *q1 = q0 + w * 4;
    for (int k = 0; k < 3; k++) {
        int a0 = q0[k] + (((q0[k + 4] - q0[k]) * fx) >> 8), a1 = q1[k] + (((q1[k + 4] - q1[k]) * fx) >> 8);
        c[k] = a0 + (((a1 - a0) * fy) >> 8);
    }
}
static inline int samp_1(const uint16_t *src, int w, int h, int32_t sx, int32_t sy, int k) {
    int ix = sx >> 16, iy = sy >> 16, fx = (sx >> 8) & 255, fy = (sy >> 8) & 255;
    if (ix < 0) { ix = 0; fx = 0; } else if (ix > w - 2) { ix = w - 2; fx = 255; }
    if (iy < 0) { iy = 0; fy = 0; } else if (iy > h - 2) { iy = h - 2; fy = 255; }
    const uint16_t *q0 = src + ((size_t)iy * w + ix) * 4 + k, *q1 = q0 + w * 4;
    int a0 = q0[0] + (((q0[4] - q0[0]) * fx) >> 8), a1 = q1[0] + (((q1[4] - q1[0]) * fx) >> 8);
    return a0 + (((a1 - a0) * fy) >> 8);
}

static inline int samp_n1(const uint16_t *src, int w, int h, int32_t sx, int32_t sy, int k) {   /* nearest, one channel */
    int ix = (sx + 32768) >> 16, iy = (sy + 32768) >> 16;
    ix = ix < 0 ? 0 : ix > w - 1 ? w - 1 : ix; iy = iy < 0 ? 0 : iy > h - 1 ? h - 1 : iy;
    return src[((size_t)iy * w + ix) * 4 + k];
}
static inline void samp_n(const uint16_t *src, int w, int h, int32_t sx, int32_t sy, int *c) {
    int ix = (sx + 32768) >> 16, iy = (sy + 32768) >> 16;
    ix = ix < 0 ? 0 : ix > w - 1 ? w - 1 : ix; iy = iy < 0 ? 0 : iy > h - 1 ? h - 1 : iy;
    const uint16_t *q = src + ((size_t)iy * w + ix) * 4; c[0] = q[0]; c[1] = q[1]; c[2] = q[2];
}
static void job_post(renderer_t *r, int y0, int y1) {
    const preset_t *p = r->p; const perf_t *pf = r->pf;
    const int w = r->w, h = r->h;
    const uint16_t *src = r->ovl;
    const float env = r->post_env;
    int kal = p->kaleido, mir = p->mirror;
    float punch = 1.0f / (1.0f + p->punch * env * 0.25f + pf->punch_add * 0.3f);
    float split = (p->rgb_split * (0.3f + env) + pf->split_add * 1.5f) * r->s * 0.02f;
    float contrast = p->contrast, sat = p->sat, bright = p->bright * pf->bright;
    float inv = clampf(p->invert * env + pf->inv_add, 0, 1);
    float strobe = r->flash_env * p->strobe + (pf->flash ? 1 : 0) + pf->strobe_add;
    float echo = p->echo, vig = p->vignette, scan = p->scan;
    int pix = (int)((p->pixelate * (0.5f + env) + pf->pix_add) * 10); if (pix < 1) pix = 1;
    float post_lv = p->posterize > 0.02f ? 2 + (1 - p->posterize) * 14 : 0;
    float cxp = w * 0.5f, cyp = h * 0.5f;
    uint8_t tone[1024];
    for (int i = 0; i < 1024; i++) {
        float v = i / 512.0f;
        v = (v - 0.5f) * contrast + 0.5f;
        v *= bright;
        if (v > 0.8f) v = 0.8f + 0.2f * (1 - expf(-(v - 0.8f) * 5));
        if (post_lv > 0) v = floorf(v * post_lv + 0.5f) / post_lv;
        tone[i] = (uint8_t)(clampf(v, 0, 1) * 255 + 0.5f);
    }
    int ident = kal < 2 && mir == 0 && pix <= 1 && fabsf(punch - 1) < 0.002f && fabsf(r->shake_x) * r->s < 0.05f &&
                fabsf(r->shake_y) * r->s < 0.05f && split < 0.5f && echo <= 0.01f;
    int sat256 = (int)lrintf(sat * 256), fast_sat = sat256 == 256;
    int vigq = (int)(vig * 256), invq = (int)(inv * 256), strq = (int)(strobe * 255);
    int black = pf->blackout;
    const int fastp = r->fast;
    /* transform: source = centre + (dest - centre) * punch + shake, in 16.16 */
    int32_t P = (int32_t)lrintf(punch * 65536);
    int32_t shx = (int32_t)lrintf(r->shake_x * r->s * 65536), shy = (int32_t)lrintf(-r->shake_y * r->s * 65536);
    int32_t cxq = (int32_t)lrintf((cxp - 0.5f) * 65536), cyq = (int32_t)lrintf((cyp - 0.5f) * 65536);
    int32_t spq = (int32_t)lrintf(split * 65536), E6 = 39322;   /* echo: 0.6 */
    int echo_q = (int)(echo * 256 * 0.6f);
    uint32_t kspin = (uint32_t)(int32_t)lrintf(r->t * p->kal_spin * 0.15f * (65536.0f / TAU)) & 0xffff;
    uint32_t seg = kal >= 2 ? 65536u / (uint32_t)kal : 65536;
    if (kal >= 2) { init_cos16(); if (!r->polar || r->polar_w != w || r->polar_h != h) kal = 0; }
    for (int y = y0; y < y1; y++) {
        uint32_t *o = r->out + (size_t)y * r->stride;
        int scanq = (scan > 0 && (y & 1)) ? (int)(256 - scan * 128) : 256;
        const uint8_t *vr = r->vig + (size_t)y * w;
        if (ident && fast_sat && !black) {   /* the common case */
            const uint16_t *q = src + (size_t)y * w * 4;
            for (int x = 0; x < w; x++, q += 4) {
                int vg = 256 - ((vigq * vr[x]) >> 8);
                uint32_t px = 0;
                for (int k = 0; k < 3; k++) {
                    int iv = (tone[q[k] >> 7] * vg * scanq) >> 16;
                    if (invq) iv += ((255 - 2 * iv) * invq) >> 8;
                    iv += strq;
                    px = (px << 8) | (uint32_t)(iv > 255 ? 255 : iv < 0 ? 0 : iv);
                }
                o[x] = px;
            }
            continue;
        }
        int yy = y;
        if (pix > 1) yy = (y / pix) * pix + pix / 2;
        if ((mir == 2 || mir == 3) && yy < h / 2) yy = h - 1 - yy;   /* top half shows the bottom half, mirrored */
        if (yy >= h) yy = h - 1;
        int32_t dyq = (int32_t)(((int64_t)(((int32_t)yy << 16) - cyq) * P) >> 16);
        for (int x = 0; x < w; x++) {
            int xx = x;
            if (pix > 1) { xx = (x / pix) * pix + pix / 2; if (xx >= w) xx = w - 1; }
            if ((mir == 1 || mir == 3) && xx >= w / 2) xx = w - 1 - xx;
            int32_t sx, sy;
            if (kal >= 2) {
                uint32_t pr = r->polar[(size_t)yy * w + xx];
                uint32_t a = ((pr & 0xffff) + kspin) & 0xffff, u = a % seg;
                if (u > seg / 2) u = seg - u;
                uint32_t ao = (u - kspin) & 0xffff;
                int32_t rad = (int32_t)(pr >> 16);                 /* 1/16 px */
                int32_t ci = COS16[ao >> 4], si = COS16[((ao >> 4) + 3072) & 4095];   /* sin = cos(a - 90deg) */
                int32_t dx = (int32_t)(((int64_t)rad * ci) >> 4), dy = -(int32_t)(((int64_t)rad * si) >> 4);   /* 16.16 px */
                sx = cxq + (int32_t)(((int64_t)dx * P) >> 16) + shx;
                sy = cyq + (int32_t)(((int64_t)dy * P) >> 16) + shy;
            } else {
                sx = cxq + (int32_t)(((int64_t)(((int32_t)xx << 16) - cxq) * P) >> 16) + shx;
                sy = cyq + dyq + shy;
            }
            int c[3];
            samp_i(src, w, h, sx, sy, c);
            if (spq >= 32768) {   /* screen: the split channels and the echo sample the nearest pixel (they are blurred colour anyway) */
                if (fastp) { c[0] = samp_n1(src, w, h, sx + spq, sy, 0); c[2] = samp_n1(src, w, h, sx - spq, sy, 2); }
                else { c[0] = samp_1(src, w, h, sx + spq, sy, 0); c[2] = samp_1(src, w, h, sx - spq, sy, 2); }
            }
            if (echo_q) {
                int e[3]; int32_t ex = cxq + (int32_t)(((int64_t)(sx - cxq) * E6) >> 16), ey = cyq + (int32_t)(((int64_t)(sy - cyq) * E6) >> 16);
                if (fastp) samp_n(src, w, h, ex, ey, e); else samp_i(src, w, h, ex, ey, e);
                for (int k = 0; k < 3; k++) { int e2 = (e[k] * echo_q) >> 8; if (e2 > c[k]) c[k] += ((e2 - c[k]) * 154) >> 8; }
            }
            int lum = (77 * c[0] + 150 * c[1] + 29 * c[2]) >> 8;
            int vg = 256 - ((vigq * vr[x]) >> 8);
            uint32_t px = 0;
            for (int k = 0; k < 3; k++) {
                int v = fast_sat ? c[k] : lum + (((c[k] - lum) * sat256) >> 8);
                v = v < 0 ? 0 : v > 131071 ? 131071 : v;
                int iv = (tone[v >> 7] * vg * scanq) >> 16;
                if (invq) iv += ((255 - 2 * iv) * invq) >> 8;
                iv += strq;
                px = (px << 8) | (uint32_t)(iv > 255 ? 255 : iv < 0 ? 0 : iv);
            }
            o[x] = black ? 0 : px;
        }
    }
}

static void job_copy(renderer_t *r, int y0, int y1) {
    size_t a = (size_t)y0 * r->w * 4, n = (size_t)(y1 - y0) * r->w * 4;
    memcpy(r->ovl + a, r->cur + a, n * 2);
}

static void run_job(renderer_t *r, int y0, int y1) {
    if (y1 <= y0) return;
    switch (r->job) {
    case JOB_WARP: job_warp(r, y0, y1); break;
    case JOB_FIELD: job_field(r, y0, y1); break;
    case JOB_POST: job_post(r, y0, y1); break;
    case JOB_COPY: job_copy(r, y0, y1); break;
    }
}

/* ------------------------------------------------------------------ mesh */
static void build_mesh(renderer_t *r, const preset_t *p, const perf_t *pf, const viz_in_t *in, float dt) {
    float k = dt * 60; if (k > 3) k = 3;
    float re = srcval(in, p->fb_src) * pf->intensity;
    float zoom = 1 + ((p->zoom - 1) + p->zoom_react * re * 0.06f) * k * pf->fb_mul;
    float rot = (p->rot * 0.02f + p->rot_react * re * 0.02f) * k * pf->fb_mul;
    float warp = p->warp * 0.012f * k * (1 + re * p->fb_src_f), ws = p->warp_scale * 3 + 0.5f, wsp = p->warp_speed;
    float swirl = p->swirl * 0.03f * k, rip = p->ripple * 0.01f * k;
    float dx = p->dx * 0.01f * k, dy = p->dy * 0.01f * k, t = r->t;
    float sc = r->s;
    for (int j = 0; j <= r->gy; j++)
        for (int i = 0; i <= r->gx; i++) {
            float x = ((float)i / r->gx * 2 - 1) * r->asp, y = 1 - (float)j / r->gy * 2;
            float rr = sqrtf(x * x + y * y);
            float a = rot + swirl * (1 - clampf(rr, 0, 1.4f) / 1.4f) * 2;
            float ca = cosf(a), sa = sinf(a);
            float u = (x * ca - y * sa) / zoom, v = (x * sa + y * ca) / zoom;
            u += warp * fsin(y * ws + t * wsp * 1.1f + 0.3f) + warp * 0.5f * fsin(x * ws * 0.7f - t * wsp * 0.7f);
            v += warp * fcos(x * ws * 1.13f + t * wsp * 0.9f) + warp * 0.5f * fcos(y * ws * 0.6f + t * wsp * 1.3f);
            if (rip != 0) { float f = 1 + rip * fsin(rr * 14 - t * 5); u *= f; v *= f; }
            u -= dx; v -= dy;
            float px = u * sc + r->w * 0.5f - 0.5f, py = r->h * 0.5f - v * sc - 0.5f;
            r->meshx[j * (r->gx + 1) + i] = (int)(px * 65536);
            r->meshy[j * (r->gx + 1) + i] = (int)(py * 65536);
        }
    /* colour matrix: hue drift per frame */
    float hd = p->hue_drift * 0.01f * k * TAU, c = cosf(hd), s = sinf(hd), kk = (1 - c) / 3, q = sqrtf(1.0f / 3) * s;
    float m[9] = { c + kk, kk - q, kk + q, kk + q, c + kk, kk - q, kk - q, kk + q, c + kk };
    memcpy(r->cmat, m, sizeof m);
    float dec = p->decay; if (pf->freeze) dec = 1;
    r->decay = powf(clampf(dec, 0, 1.0f), k) * (dec >= 0.999f ? 1 : 1);
}

/* ------------------------------------------------------------------ primitive layers */
static void layer_prims(renderer_t *r, int li, float dt) {
    const layer_t *L = &r->p->L[li];
    lstate_t *S = &r->ls[li];
    const viz_in_t *in = r->in;
    canvas_t cv = { r, L->layer_fb ? r->cur : r->ovl, L->blend };
    const pal_t *pal = &S->pal;
    float sz = S->size_e, br = S->bright_e * (L->layer_fb ? clampf((1 - r->p->decay) * 9, 0.4f, 1) : 1), ox = L->x + S->move_x, oy = L->y + S->move_y;
    float th = L->thick, spin = S->spin_acc, huet = S->hue_acc;
    int cnt = (int)(L->count + 0.5f);
    float A = r->asp;
    switch (L->type) {
    case LT_WAVE: {
        int n = 128, lines = cnt < 1 ? 1 : cnt > 6 ? 6 : cnt;
        for (int l = 0; l < lines; l++) {
            float off = lines > 1 ? (l - (lines - 1) * 0.5f) * 0.28f * sz : 0;
            float px_ = 0, py_ = 0;
            for (int i = 0; i <= n; i++) {
                float u = (float)i / n, x = (u * 2 - 1) * A * 1.02f;
                float wv = in->wave[(int)(u * 255)] * sz * 0.8f;
                float y = oy + off + wv;
                float ca = fcos(spin), sa = fsin(spin);
                float xr = ox + x * ca - (y - oy) * sa, yr = oy + x * sa + (y - oy) * ca;
                if (i) {
                    int pi = (int)(fracf(u * 0.5f + huet + l * 0.17f) * 255);
                    glow_line(&cv, px_, py_, xr, yr, th * 0.012f + 0.003f, pal->r[pi], pal->g[pi], pal->b[pi], br);
                }
                px_ = xr; py_ = yr;
            }
        }
        break; }
    case LT_WAVERING: {
        int n = 160, rings = cnt < 1 ? 1 : cnt > 5 ? 5 : cnt;
        for (int l = 0; l < rings; l++) {
            float R0 = sz * 0.45f * (1 + l * 0.35f), px_ = 0, py_ = 0;
            for (int i = 0; i <= n; i++) {
                float u = (float)i / n, a = u * TAU + spin * (l & 1 ? -1 : 1);
                float wv = in->wave[(int)(u < 0.5f ? u * 2 * 255 : (1 - u) * 2 * 255)];
                float R = R0 * (1 + wv * 0.45f);
                float x = ox + R * fcos(a), y = oy + R * fsin(a);
                if (i) { int pi = (int)(fracf(u + huet + l * 0.2f) * 255); glow_line(&cv, px_, py_, x, y, th * 0.01f + 0.003f, pal->r[pi], pal->g[pi], pal->b[pi], br); }
                px_ = x; py_ = y;
            }
        }
        break; }
    case LT_BARS: {
        int nbar = AN_BANDS * 2;
        float bw = 2 * A / nbar;
        for (int i = 0; i < nbar; i++) {
            int b = i < AN_BANDS ? AN_BANDS - 1 - i : i - AN_BANDS;
            float v = in->spec[b] * sz * 1.1f;
            float x = -A + (i + 0.5f) * bw + ox;
            float base = oy - 0.9f * (th < 0.5f ? 1 : 0), top = base + v * 1.6f;
            if (th >= 0.5f) { base = oy - v * 0.8f; top = oy + v * 0.8f; }
            int pi = (int)(fracf((float)b / AN_BANDS * 0.7f + huet) * 255);
            draw_line(&cv, x, base, x, top, bw * 0.36f, pal->r[pi], pal->g[pi], pal->b[pi], br);
            draw_dot(&cv, x, top, bw * 0.55f, pal->r[pi], pal->g[pi], pal->b[pi], br * 0.8f);
        }
        break; }
    case LT_SPECRING: {
        int n = AN_BANDS * 2;
        for (int i = 0; i < n; i++) {
            int b = i < AN_BANDS ? i : n - 1 - i;
            float a = (float)i / n * TAU + spin, v = in->spec[b];
            float R0 = sz * 0.35f, R1 = R0 + v * sz * 0.6f + 0.01f;
            int pi = (int)(fracf((float)i / n + huet) * 255);
            draw_line(&cv, ox + R0 * fcos(a), oy + R0 * fsin(a), ox + R1 * fcos(a), oy + R1 * fsin(a), th * 0.012f + 0.006f, pal->r[pi], pal->g[pi], pal->b[pi], br);
        }
        break; }
    case LT_SHAPE: {
        int kind = (int)(L->shape * 7.99f);
        int copies = cnt < 1 ? 1 : cnt > 24 ? 24 : cnt;
        for (int i = 0; i < copies; i++) {
            float a = (float)i / copies * TAU + spin * 0.3f, R = copies > 1 ? sz * 0.6f : 0;
            float cx = ox + R * fcos(a), cy = oy + R * fsin(a);
            float s1 = copies > 1 ? sz * 0.22f : sz * 0.5f;
            draw_shape(&cv, cx, cy, s1, kind, spin + a, th * 0.06f, pal, br, huet + (float)i / copies);
        }
        break; }
    case LT_STAR: {   /* nested polygons zooming outward */
        int kind = (int)(L->shape * 7.99f), n = cnt < 2 ? 2 : cnt > 16 ? 16 : cnt;
        for (int i = 0; i < n; i++) {
            float u = fracf((float)i / n + S->phase * 0.1f);
            float R = sz * 1.6f * u * u + 0.01f;
            draw_shape(&cv, ox, oy, R, kind, spin + u * 1.5f, th * 0.03f + 0.004f, pal, br * sstep(0, 0.15f, u) * (1.1f - u), huet + u * 0.5f);
        }
        break; }
    case LT_PARTICLES: {
        /* emit on hits, plus a steady trickle scaled by the source */
        int hits = srchit(in, L->src);
        int burst = hits ? (int)(cnt * 6 * (0.6f + srcval(in, L->src))) : 0;
        S->emit_acc += dt * L->speed * 60 * (0.2f + srcval(in, L->src));
        int steady = (int)S->emit_acc; S->emit_acc -= steady;
        for (int k = 0; k < burst + steady; k++) {
            part_t *q = &r->part[r->npart_next]; r->npart_next = (r->npart_next + 1) % NPART;
            float a = frnd(r) * TAU, v = (0.2f + frnd(r)) * sz * (k < burst ? 1.6f : 0.5f);
            q->x = ox; q->y = oy; q->vx = v * fcos(a) * 0.9f; q->vy = v * fsin(a) * 0.9f;
            q->life = 1; q->decay = 0.5f + frnd(r) * 0.8f; q->hue = frnd(r); q->size = (0.004f + frnd(r) * 0.012f) * (0.5f + th * 2);
            q->layer = li;
        }
        float grav = (L->shape - 0.5f) * 1.2f;
        for (int i = 0; i < NPART; i++) {
            part_t *q = &r->part[i];
            if (q->life <= 0 || q->layer != li) continue;
            q->vy -= grav * dt; q->vx *= 1 - dt * 0.6f; q->vy *= 1 - dt * 0.6f;
            q->x += q->vx * dt; q->y += q->vy * dt; q->life -= dt * q->decay;
            if (q->life <= 0) continue;
            int pi = (int)(fracf(q->hue * 0.3f + huet + (1 - q->life) * 0.3f) * 255);
            draw_dot(&cv, q->x, q->y, q->size * (0.5f + q->life), pal->r[pi], pal->g[pi], pal->b[pi], br * q->life);
        }
        break; }
    case LT_STARFIELD: {
        if (!S->stars_init) {
            for (int i = 0; i < NSTARS; i++) { S->stars[i].x = (frnd(r) * 2 - 1) * 2; S->stars[i].y = (frnd(r) * 2 - 1) * 2; S->stars[i].z = frnd(r) * 3 + 0.05f; S->stars[i].valid = 0; }
            S->stars_init = 1;
        }
        int n = (int)(NSTARS * clampf(L->count / 24.0f, 0.1f, 1));
        float spd = L->speed * (0.6f + srcval(in, L->src) * L->react * 3) * 1.8f;
        float ca = fcos(spin), sa = fsin(spin);
        for (int i = 0; i < n; i++) {
            star_t *st = &S->stars[i];
            st->z -= dt * spd;
            if (st->z < 0.05f) { st->x = (frnd(r) * 2 - 1) * 2; st->y = (frnd(r) * 2 - 1) * 2; st->z = 3; st->valid = 0; }
            float x = st->x / st->z * 0.5f, y = st->y / st->z * 0.5f;
            float xr = ox + x * ca - y * sa, yr = oy + x * sa + y * ca;
            float bri = clampf((3 - st->z) / 2.2f, 0, 1) * br;
            int pi = (int)(fracf(huet + st->x * 0.1f) * 255);
            if (st->valid) draw_line(&cv, st->px, st->py, xr, yr, (0.002f + th * 0.006f) * (1.5f - st->z * 0.4f), pal->r[pi], pal->g[pi], pal->b[pi], bri);
            st->px = xr; st->py = yr; st->valid = fabsf(xr) < A * 1.2f && fabsf(yr) < 1.2f;
        }
        break; }
    case LT_RINGS: {   /* shockwaves */
        if (srchit(in, L->src) || (L->src == SRC_NONE && fracf(r->t * L->speed) < dt * L->speed))
            for (int i = 0; i < NSHOCK; i++) if (S->shocks[i].life <= 0) { S->shocks[i].r = 0.02f; S->shocks[i].life = 1; S->shocks[i].speed = 0.8f + L->speed; S->shocks[i].hue = frnd(r); break; }
        int kind = (int)(L->shape * 7.99f);
        for (int i = 0; i < NSHOCK; i++) {
            shock_t *s = &S->shocks[i];
            if (s->life <= 0) continue;
            s->r += dt * s->speed * sz; s->life -= dt * 0.9f;
            if (s->life <= 0) continue;
            draw_shape(&cv, ox, oy, s->r, kind, spin, (th * 0.05f + 0.006f) * (0.4f + s->life), pal, br * s->life, huet + s->hue * 0.3f);
        }
        break; }
    case LT_SPAGHETTI: {
        int lines = cnt < 1 ? 1 : cnt > 24 ? 24 : cnt, n = 96;
        for (int l = 0; l < lines; l++) {
            float f1 = 1.3f + l * 0.37f, f2 = 2.7f + l * 0.21f, s1 = 0.7f + l * 0.13f, s2 = 1.1f - l * 0.03f, phs = l * 2.3f;
            float px_ = 0, py_ = 0;
            for (int i = 0; i <= n; i++) {
                float u = (float)i / n, x = (u * 2 - 1) * A * 1.05f;
                float y = oy + sz * 0.5f * (fsin(x * f1 + S->phase * s1 + phs) * 0.6f + fsin(x * f2 - S->phase * s2 + phs * 0.5f) * 0.4f)
                          + in->wave[(i * 2 + l * 9) & 255] * 0.15f * L->react;
                y += (l - lines * 0.5f) * 0.6f / lines;
                if (i) { int pi = (int)(fracf((float)l / lines + huet + u * 0.2f) * 255); draw_line(&cv, px_, py_, x, y, th * 0.008f + 0.0025f, pal->r[pi], pal->g[pi], pal->b[pi], br); }
                px_ = x; py_ = y;
            }
        }
        break; }
    case LT_LIGHTNING: {
        if (srchit(in, L->src) || (L->src == SRC_NONE && fracf(r->t * L->speed) < dt * L->speed)) {
            int nb = cnt < 1 ? 1 : cnt > NBOLT ? NBOLT : cnt;
            for (int b = 0; b < nb; b++) {
                bolt_t *bo = &S->bolts[b];
                float a = frnd(r) * TAU, len = sz * (0.6f + frnd(r) * 0.8f);
                float ex = ox + len * fcos(a) * A, ey = oy + len * fsin(a);
                bo->n = BOLTSEG;
                for (int i = 0; i <= BOLTSEG; i++) { float u = (float)i / BOLTSEG; bo->pts[i][0] = ox + (ex - ox) * u; bo->pts[i][1] = oy + (ey - oy) * u; }
                for (int step = BOLTSEG / 2, amp = 1; step >= 1; step /= 2, amp++) {
                    float disp = len * 0.25f / amp;
                    for (int i = step; i < BOLTSEG; i += step * 2) {
                        bo->pts[i][0] = (bo->pts[i - step][0] + bo->pts[i + step][0]) * 0.5f + (frnd(r) - 0.5f) * disp;
                        bo->pts[i][1] = (bo->pts[i - step][1] + bo->pts[i + step][1]) * 0.5f + (frnd(r) - 0.5f) * disp;
                    }
                }
                bo->life = 1; bo->hue = frnd(r);
            }
        }
        for (int b = 0; b < NBOLT; b++) {
            bolt_t *bo = &S->bolts[b];
            if (bo->life <= 0) continue;
            bo->life -= dt * (2.5f + L->speed * 2);
            if (bo->life <= 0) continue;
            int pi = (int)(fracf(huet + bo->hue * 0.2f) * 255);
            for (int i = 0; i < bo->n; i++)
                glow_line(&cv, bo->pts[i][0], bo->pts[i][1], bo->pts[i + 1][0], bo->pts[i + 1][1], th * 0.008f + 0.003f, pal->r[pi], pal->g[pi], pal->b[pi], br * bo->life);
        }
        break; }
    case LT_FLOWER: {   /* rose curve */
        float k = cnt < 1 ? 1 : (float)cnt; int n = 360;
        float px_ = 0, py_ = 0;
        for (int i = 0; i <= n; i++) {
            float u = (float)i / n, a = u * TAU * (cnt % 2 ? 1 : 2);
            float rr = sz * 0.7f * fcos(k * a * (cnt % 2 ? 1 : 0.5f) + S->phase * 0.3f) * (1 + in->wave[(i * 255 / n)] * 0.15f * L->react);
            float x = ox + rr * fcos(a + spin), y = oy + rr * fsin(a + spin);
            if (i) { int pi = (int)(fracf(u * 2 + huet) * 255); glow_line(&cv, px_, py_, x, y, th * 0.01f + 0.003f, pal->r[pi], pal->g[pi], pal->b[pi], br); }
            px_ = x; py_ = y;
        }
        break; }
    case LT_CUBE: {   /* wireframe solids: shape <0.33 cube, <0.66 octahedron, else tetra+ */
        static const float cubev[8][3] = { {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1} };
        static const int cubee[12][2] = { {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7} };
        static const float octv[6][3] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
        static const int octe[12][2] = { {0,2},{0,3},{0,4},{0,5},{1,2},{1,3},{1,4},{1,5},{2,4},{4,3},{3,5},{5,2} };
        const float (*V)[3] = L->shape < 0.5f ? cubev : octv; const int (*E)[2] = L->shape < 0.5f ? cubee : octe;
        int nv = L->shape < 0.5f ? 8 : 6;
        int copies = cnt < 1 ? 1 : cnt > 6 ? 6 : cnt;
        for (int c = 0; c < copies; c++) {
            float a1 = spin + c * 0.4f, a2 = spin * 0.7f + S->phase * 0.2f + c * 0.3f, sc = sz * 0.35f * (1 + c * 0.45f);
            float P[8][2];
            for (int i = 0; i < nv; i++) {
                float x = V[i][0], y = V[i][1], z = V[i][2];
                float x1 = x * cosf(a1) - z * sinf(a1), z1 = x * sinf(a1) + z * cosf(a1);
                float y1 = y * cosf(a2) - z1 * sinf(a2), z2 = y * sinf(a2) + z1 * cosf(a2);
                float pz = 3.2f / (3.2f + z2);
                P[i][0] = ox + x1 * sc * pz; P[i][1] = oy + y1 * sc * pz;
            }
            for (int e = 0; e < 12; e++) {
                int pi = (int)(fracf(huet + e / 12.0f * 0.5f + c * 0.13f) * 255);
                glow_line(&cv, P[E[e][0]][0], P[E[e][0]][1], P[E[e][1]][0], P[E[e][1]][1], th * 0.01f + 0.003f, pal->r[pi], pal->g[pi], pal->b[pi], br);
            }
        }
        break; }
    case LT_LOGO: {
        if (!g_logo) break;
        float hgt = sz * 1.1f, wid = hgt * g_logo_w / g_logo_h;
        float px0, py0; to_px(r, ox, oy, &px0, &py0);
        float Hp = hgt * r->s, Wp = wid * r->s;
        float ca = fcos(-spin * 0.2f), sa = fsin(-spin * 0.2f);
        float ext = sqrtf(Hp * Hp + Wp * Wp) * 0.5f + 2;
        int minx = (int)(px0 - ext), maxx = (int)(px0 + ext), miny = (int)(py0 - ext), maxy = (int)(py0 + ext);
        if (minx < 0) minx = 0; if (miny < 0) miny = 0; if (maxx > r->w - 1) maxx = r->w - 1; if (maxy > r->h - 1) maxy = r->h - 1;
        for (int y = miny; y <= maxy; y++) {
            uint16_t *row = cv.buf + (size_t)y * r->w * 4;
            for (int x = minx; x <= maxx; x++) {
                float dx = x + 0.5f - px0, dy = y + 0.5f - py0;
                float u = (dx * ca - dy * sa) / Wp + 0.5f, v = (dx * sa + dy * ca) / Hp + 0.5f;
                if (u < 0 || v < 0 || u >= 1 || v >= 1) continue;
                float lx = u * (g_logo_w - 1), ly = v * (g_logo_h - 1);
                int ix = (int)lx, iy = (int)ly; float fx = lx - ix, fy = ly - iy;
                if (ix >= g_logo_w - 1) { ix = g_logo_w - 2; fx = 1; }
                if (iy >= g_logo_h - 1) { iy = g_logo_h - 2; fy = 1; }
                const uint8_t *q = g_logo + (size_t)iy * g_logo_w + ix;
                float a0 = q[0] + (q[1] - q[0]) * fx, a1 = q[g_logo_w] + (q[g_logo_w + 1] - q[g_logo_w]) * fx;
                float al = (a0 + (a1 - a0) * fy) * (1.0f / 255);
                if (al < 0.01f) continue;
                int pi = (int)(fracf(v * 0.5f + huet) * 255);
                blend_px(row + x * 4, pal->r[pi], pal->g[pi], pal->b[pi], al * br, cv.mode);
            }
        }
        break; }
    default: break;
    }
}

static int is_field(int t) {
    return t == LT_TUNNEL || t == LT_PLASMA || t == LT_CHEVRON || t == LT_GRID || t == LT_LASERS || t == LT_BLOBS ||
           t == LT_DOTS || t == LT_SPIRAL || t == LT_CLIP;
}

/* ------------------------------------------------------------------ frame */
void rn_frame(renderer_t *r, const preset_t *p, const perf_t *pf, const viz_in_t *in, const clipframe_t *clip,
              float dt, uint32_t *out, int stride) {
    if (dt <= 0) dt = 1.0f / 60; if (dt > 0.1f) dt = 0.1f;
    r->p = p; r->pf = pf; r->in = in; r->clip = clip; r->out = out; r->stride = stride;
    float sdt = dt * pf->speed;
    if (!pf->freeze) r->t += sdt;
    /* swap and warp the feedback */
    uint16_t *tmp = r->prev; r->prev = r->cur; r->cur = tmp;
    if (pf->freeze) memcpy(r->cur, r->prev, (size_t)r->w * r->h * 8);
    else { build_mesh(r, p, pf, in, sdt); par(r, JOB_WARP); }
    /* layer state */
    int any_ovl = 0;
    for (int i = 0; i < NLAYERS; i++) {
        const layer_t *L = &p->L[i];
        lstate_t *S = &r->ls[i];
        if (L->type == LT_OFF) continue;
        float sv = srcval(in, L->src), m = L->react * pf->intensity * sv;
        int tg = L->target;
        S->size_e = L->size * (1 + ((tg == TG_SIZE || tg == TG_ALL) ? m * 0.8f : 0));
        float rr = clampf(L->react, 0, 1);
        S->bright_e = L->bright * ((tg == TG_GLOW || tg == TG_ALL) ? (1 - rr * 0.65f + m * 0.9f) : 1);
        S->spin_acc += sdt * (L->spin * 2 + ((tg == TG_SPIN) ? m * 6 : 0));
        S->phase += sdt * L->speed * (1 + ((tg == TG_SPIN || tg == TG_ALL) ? m : 0)) * 2;
        S->hue_acc = (L->color == CM_RAINBOW ? r->t * 0.05f : 0) + ((tg == TG_COLOR || tg == TG_ALL) ? m * 0.25f : 0);
        if (tg == TG_MOVE && srchit(in, L->src)) { S->move_x = (frnd(r) - 0.5f) * 0.6f * L->react; S->move_y = (frnd(r) - 0.5f) * 0.6f * L->react; }
        S->move_x *= powf(0.9f, dt * 60); S->move_y *= powf(0.9f, dt * 60);
        build_pal(&S->pal, L, pf->hue + (L->color == CM_RAINBOW ? 0 : 0));
        if (!L->layer_fb) any_ovl = 1;
    }
    /* feedback layers */
    for (int i = 0; i < NLAYERS; i++) {
        const layer_t *L = &p->L[i];
        if (L->type == LT_OFF || !L->layer_fb) continue;
        r->layer = i;
        if (is_field(L->type)) par(r, JOB_FIELD); else layer_prims(r, i, sdt);
    }
    /* overlay layers on a copy */
    if (any_ovl) {
        par(r, JOB_COPY);
        for (int i = 0; i < NLAYERS; i++) {
            const layer_t *L = &p->L[i];
            if (L->type == LT_OFF || L->layer_fb) continue;
            r->layer = i;
            if (is_field(L->type)) par(r, JOB_FIELD); else layer_prims(r, i, sdt);
        }
    }
    uint16_t *keep = r->ovl;
    if (!any_ovl) r->ovl = r->cur;   /* post reads ovl: without overlay layers it reads the canvas itself */
    r->post_env = clampf(srcval(in, p->flash_src) * pf->intensity, 0, 1.5f);
    float dtk = dt * 60;
    if (srchit(in, p->flash_src)) r->flash_env = 1; else r->flash_env *= powf(0.7f, dtk);
    if (p->shake > 0 && srchit(in, p->flash_src)) { r->shake_x = (frnd(r) - 0.5f) * p->shake * 0.1f; r->shake_y = (frnd(r) - 0.5f) * p->shake * 0.1f; }
    r->shake_x *= powf(0.8f, dtk); r->shake_y *= powf(0.8f, dtk);
    if (p->kaleido >= 2) ensure_polar(r);
    par(r, JOB_POST);
    r->ovl = keep;
}
