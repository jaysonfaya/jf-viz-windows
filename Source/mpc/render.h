/* JF VIZ (JJ DA PLUG): the visual engine. Runs on the CPU, resolution independent: the same preset gives the same picture
 * at 320x180 on the MPC screen or 1920x1080 in an export. MilkDrop-style: every frame the previous frame is warped
 * (zoom, rotation, swirl, waves), faded and colour-shifted, new layers are drawn into it, then a post stage (kaleidoscope,
 * mirror, RGB split, strobe, punch, ...) makes the picture you see. */
#pragma once
#include <stdint.h>
#include "analysis.h"

#define NLAYERS 6

enum {   /* layer types */
    LT_OFF, LT_WAVE, LT_WAVERING, LT_BARS, LT_SPECRING, LT_SHAPE, LT_STAR, LT_PARTICLES, LT_STARFIELD, LT_TUNNEL,
    LT_PLASMA, LT_CHEVRON, LT_RINGS, LT_GRID, LT_LASERS, LT_BLOBS, LT_SPAGHETTI, LT_DOTS, LT_LOGO, LT_CLIP,
    LT_LIGHTNING, LT_SPIRAL, LT_FLOWER, LT_CUBE, LT_COUNT
};
enum { SRC_NONE, SRC_LEVEL, SRC_BASS, SRC_MID, SRC_TREB, SRC_KICK, SRC_SNARE, SRC_HAT, SRC_BEAT, SRC_PADS, SRC_COUNT };
enum { TG_SIZE, TG_GLOW, TG_SPIN, TG_MOVE, TG_COLOR, TG_ALL, TG_COUNT };
enum { CM_SOLID, CM_DUO, CM_RAINBOW, CM_FIRE, CM_ICE, CM_NEON, CM_GOLD, CM_TOXIC, CM_CANDY, CM_SUNSET, CM_MONO, CM_TOON, CM_COUNT };
enum { BL_ADD, BL_SCREEN, BL_MIX, BL_MULT, BL_DIFF, BL_MAX, BL_COUNT };
enum { ED_WRAP, ED_MIRROR, ED_CLAMP, ED_BLACK, ED_COUNT };

typedef struct {
    int type, src, target, color, blend, layer_fb;    /* layer_fb: 1 = drawn into the feedback (trails), 0 = on top */
    float size, count, react, hue, hue2, sat, bright, spin, x, y, thick, speed, shape;
} layer_t;

typedef struct {
    char name[28];
    int cat;
    /* feedback */
    float decay, zoom, rot, warp, warp_scale, warp_speed, swirl, dx, dy, ripple, hue_drift, zoom_react, rot_react, fb_src_f;
    int edge, fb_src;
    /* post */
    int kaleido, mirror, flash_src;
    float kal_spin, rgb_split, strobe, invert, bright, contrast, sat, vignette, shake, punch, echo, pixelate, scan, posterize;
    layer_t L[NLAYERS];
} preset_t;

/* performance controls, not part of a preset */
typedef struct {
    float intensity, speed, hue, bright, fb_mul;   /* intensity 0..2 (1), speed 0..2 (1), hue 0..1, bright 0..2 (1) */
    int blackout, freeze, flash;                    /* flash: one white frame requested */
    float inv_add, strobe_add, punch_add, split_add, pix_add;   /* performance FX (pads), 0..1 */
} perf_t;

/* a clip frame supplied by the clip player for LT_CLIP layers (RGB 8-bit, may be NULL) */
typedef struct { const uint8_t *rgb; int w, h; float alpha; int key; } clipframe_t;

typedef struct renderer renderer_t;

renderer_t *rn_create(int w, int h, int threads);
void rn_destroy(renderer_t *r);
int rn_resize(renderer_t *r, int w, int h);
void rn_reset(renderer_t *r);                      /* clear the canvas and particles (preset change: optional) */
/* renders one frame; out is XRGB8888 (w*h), stride in pixels */
void rn_frame(renderer_t *r, const preset_t *p, const perf_t *pf, const viz_in_t *in, const clipframe_t *clip,
              float dt, uint32_t *out, int stride);
void rn_size(renderer_t *r, int *w, int *h);
void rn_set_fast(renderer_t *r, int on);         /* live screen: lighter maths where the eye can't tell (exports stay full) */
float rn_time(renderer_t *r);
void rn_seed(renderer_t *r, uint32_t seed);
void rn_set_logo(const uint8_t *alpha, int w, int h);   /* the JF logo mask, set once */

/* ---- presets (presets.c) ---- */
#define NCATS 9
extern const char *const CAT_NAMES[NCATS];
extern const char *const LT_NAMES[LT_COUNT];
extern const char *const SRC_NAMES[SRC_COUNT];
extern const char *const TG_NAMES[TG_COUNT];
extern const char *const CM_NAMES[CM_COUNT];
extern const char *const BL_NAMES[BL_COUNT];
extern const char *const ED_NAMES[ED_COUNT];
int preset_factory_count(void);
void preset_factory(int i, preset_t *p);
void preset_default(preset_t *p);
void layer_default(layer_t *l, int type);
int preset_parse(preset_t *p, const char *text);           /* key=value text, returns fields read */
int preset_write(const preset_t *p, char *buf, int len);    /* full text */
int preset_set_field(preset_t *p, const char *key, const char *val);   /* one field, e.g. "zoom" or "L2.size" */
void preset_random(preset_t *p, uint32_t seed);
/* field tables for a generic editor (JF VIZ Desktop): type 0 float, 1 int, 2 enum */
int preset_field_count(int layer);
const char *preset_field_info(int layer, int i, int *type, float *lo, float *hi, const char *const **names, int *nnames);
float preset_get_num(const preset_t *p, const char *key);
