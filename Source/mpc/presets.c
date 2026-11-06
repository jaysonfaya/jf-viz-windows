/* JF VIZ (JJ DA PLUG): preset format, factory presets, random presets.
 * Text format (user presets, the clipboard of the editor, the recorder): one "key=value" per line,
 * globals by name ("zoom=1.02"), layers as "L1.type=tunnel", "L1.size=0.8". Enums by name. */
#include "render.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compat.h"

const char *const CAT_NAMES[NCATS] = { "TUNNEL", "LIQUID", "GEOMETRY", "PARTICLE", "WAVES", "RETRO", "PSYCHO", "CLIP", "JF" };
const char *const LT_NAMES[LT_COUNT] = { "off", "wave", "wavering", "bars", "specring", "shape", "polytunnel", "particles",
    "starfield", "tunnel", "plasma", "chevron", "shockwave", "grid", "lasers", "blobs", "spaghetti", "dots", "logo", "clip",
    "lightning", "spiral", "flower", "solid" };
const char *const SRC_NAMES[SRC_COUNT] = { "none", "level", "bass", "mid", "treble", "kick", "snare", "hats", "beat", "pads" };
const char *const TG_NAMES[TG_COUNT] = { "size", "glow", "spin", "move", "color", "all" };
const char *const CM_NAMES[CM_COUNT] = { "solid", "duo", "rainbow", "fire", "ice", "neon", "gold", "toxic", "candy", "sunset", "mono", "toon" };
const char *const BL_NAMES[BL_COUNT] = { "add", "screen", "mix", "mult", "diff", "max" };
const char *const ED_NAMES[ED_COUNT] = { "wrap", "mirror", "clamp", "black" };

enum { F_FLOAT, F_INT, F_ENUM };
typedef struct { const char *key; int type; size_t off; const char *const *names; int nnames; float lo, hi; } fdesc_t;

#define G(k, f, lo, hi) { k, F_FLOAT, offsetof(preset_t, f), NULL, 0, lo, hi }
#define GI(k, f, lo, hi) { k, F_INT, offsetof(preset_t, f), NULL, 0, lo, hi }
#define GE(k, f, n, c) { k, F_ENUM, offsetof(preset_t, f), n, c, 0, (float)(c - 1) }
static const fdesc_t GF[] = {
    G("decay", decay, 0, 1), G("zoom", zoom, 0.9f, 1.12f), G("rot", rot, -1, 1), G("warp", warp, 0, 2),
    G("warp_scale", warp_scale, 0, 2), G("warp_speed", warp_speed, 0, 4), G("swirl", swirl, -1, 1), G("dx", dx, -1, 1),
    G("dy", dy, -1, 1), G("ripple", ripple, 0, 1), G("hue_drift", hue_drift, -1, 1), G("zoom_react", zoom_react, -1, 2),
    G("rot_react", rot_react, -1, 1), G("warp_react", fb_src_f, 0, 4), GE("edge", edge, ED_NAMES, ED_COUNT),
    GE("fb_src", fb_src, SRC_NAMES, SRC_COUNT), GI("kaleido", kaleido, 0, 16), GI("mirror", mirror, 0, 3),
    GE("flash_src", flash_src, SRC_NAMES, SRC_COUNT), G("kal_spin", kal_spin, -2, 2), G("rgb_split", rgb_split, 0, 2),
    G("strobe", strobe, 0, 1), G("invert", invert, 0, 1), G("bright", bright, 0, 2), G("contrast", contrast, 0.5f, 2),
    G("sat", sat, 0, 2), G("vignette", vignette, 0, 1), G("shake", shake, 0, 2), G("punch", punch, 0, 2), G("echo", echo, 0, 1),
    G("pixelate", pixelate, 0, 1), G("scan", scan, 0, 1), G("posterize", posterize, 0, 1),
};
#define NGF (int)(sizeof GF / sizeof GF[0])
#define LF(k, f, lo, hi) { k, F_FLOAT, offsetof(layer_t, f), NULL, 0, lo, hi }
#define LE(k, f, n, c) { k, F_ENUM, offsetof(layer_t, f), n, c, 0, (float)(c - 1) }
static const fdesc_t LFD[] = {
    LE("type", type, LT_NAMES, LT_COUNT), LE("src", src, SRC_NAMES, SRC_COUNT), LE("target", target, TG_NAMES, TG_COUNT),
    LE("color", color, CM_NAMES, CM_COUNT), LE("blend", blend, BL_NAMES, BL_COUNT), { "trails", F_INT, offsetof(layer_t, layer_fb), NULL, 0, 0, 1 },
    LF("size", size, 0, 3), LF("count", count, 0, 24), LF("react", react, 0, 2), LF("hue", hue, 0, 1), LF("hue2", hue2, 0, 1),
    LF("sat", sat, 0, 1), LF("bright", bright, 0, 2), LF("spin", spin, -2, 2), LF("x", x, -2, 2), LF("y", y, -1.5f, 1.5f),
    LF("thick", thick, 0, 1), LF("speed", speed, 0, 3), LF("shape", shape, 0, 1),
};
#define NLF (int)(sizeof LFD / sizeof LFD[0])

static int set_f(void *base, const fdesc_t *f, const char *val) {
    char *e;
    if (f->type == F_ENUM) {
        for (int i = 0; i < f->nnames; i++) if (!strcasecmp(val, f->names[i])) { *(int *)((char *)base + f->off) = i; return 1; }
        long n = strtol(val, &e, 10);
        if (e != val && n >= 0 && n < f->nnames) { *(int *)((char *)base + f->off) = (int)n; return 1; }
        return 0;
    }
    float v = strtof(val, &e);
    if (e == val) return 0;
    if (v < f->lo) v = f->lo;
    if (v > f->hi) v = f->hi;
    if (f->type == F_INT) *(int *)((char *)base + f->off) = (int)(v + (v >= 0 ? 0.5f : -0.5f));
    else *(float *)((char *)base + f->off) = v;
    return 1;
}

int preset_set_field(preset_t *p, const char *key, const char *val) {
    if (!strcmp(key, "name")) { snprintf(p->name, sizeof p->name, "%s", val); return 1; }
    if (!strcmp(key, "cat")) {
        for (int i = 0; i < NCATS; i++) if (!strcasecmp(val, CAT_NAMES[i])) { p->cat = i; return 1; }
        return 0;
    }
    if ((key[0] == 'L' || key[0] == 'l') && key[1] >= '1' && key[1] <= '0' + NLAYERS && key[2] == '.') {
        layer_t *l = &p->L[key[1] - '1'];
        for (int i = 0; i < NLF; i++) if (!strcmp(key + 3, LFD[i].key)) return set_f(l, &LFD[i], val);
        return 0;
    }
    for (int i = 0; i < NGF; i++) if (!strcmp(key, GF[i].key)) return set_f(p, &GF[i], val);
    return 0;
}

int preset_parse(preset_t *p, const char *text) {
    int n = 0;
    char line[160];
    while (*text) {
        int k = 0;
        while (*text && *text != '\n' && k < (int)sizeof line - 1) line[k++] = *text++;
        line[k] = 0;
        while (*text && *text != '\n') text++;
        if (*text) text++;
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = 0;
        char *key = line, *val = eq + 1;
        while (*key == ' ') key++;
        char *ke = eq - 1; while (ke > key && *ke == ' ') *ke-- = 0;
        while (*val == ' ') val++;
        char *ve = val + strlen(val) - 1; while (ve >= val && (*ve == ' ' || *ve == '\r')) *ve-- = 0;
        n += preset_set_field(p, key, val);
    }
    return n;
}

static int put_f(char *b, int len, const char *prefix, const void *base, const fdesc_t *f) {
    if (f->type == F_ENUM) return snprintf(b, len, "%s%s=%s\n", prefix, f->key, f->names[*(const int *)((const char *)base + f->off)]);
    if (f->type == F_INT) return snprintf(b, len, "%s%s=%d\n", prefix, f->key, *(const int *)((const char *)base + f->off));
    return snprintf(b, len, "%s%s=%.4g\n", prefix, f->key, *(const float *)((const char *)base + f->off));
}

int preset_write(const preset_t *p, char *buf, int len) {
    int o = snprintf(buf, len, "# JF VIZ preset (JJ DA PLUG)\nname=%s\ncat=%s\n", p->name, CAT_NAMES[p->cat % NCATS]);
    for (int i = 0; i < NGF && o < len; i++) o += put_f(buf + o, len - o, "", p, &GF[i]);
    for (int l = 0; l < NLAYERS && o < len; l++) {
        char pre[8]; snprintf(pre, sizeof pre, "L%d.", l + 1);
        if (p->L[l].type == LT_OFF) { o += snprintf(buf + o, len - o, "%stype=off\n", pre); continue; }
        for (int i = 0; i < NLF && o < len; i++) o += put_f(buf + o, len - o, pre, &p->L[l], &LFD[i]);
    }
    return o < len ? o : len - 1;
}

void layer_default(layer_t *l, int type) {
    memset(l, 0, sizeof *l);
    l->type = type; l->src = SRC_BASS; l->target = TG_SIZE; l->color = CM_RAINBOW; l->blend = BL_ADD; l->layer_fb = 1;
    l->size = 0.5f; l->count = 3; l->react = 0.6f; l->hue = 0.55f; l->hue2 = 0.85f; l->sat = 1; l->bright = 0.8f;
    l->spin = 0; l->x = 0; l->y = 0; l->thick = 0.3f; l->speed = 0.3f; l->shape = 0;
}

void preset_default(preset_t *p) {
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "INIT");
    p->decay = 0.94f; p->zoom = 1.0f; p->warp_scale = 0.5f; p->warp_speed = 1; p->fb_src = SRC_KICK; p->edge = ED_WRAP;
    p->flash_src = SRC_KICK; p->bright = 1; p->contrast = 1; p->sat = 1; p->vignette = 0.3f;
    for (int i = 0; i < NLAYERS; i++) layer_default(&p->L[i], LT_OFF);
}

/* ---- factory presets: "NAME|CAT|globals|layer|layer..." (layer: "type key=val ...") ---- */
static const char *const FACTORY[] = {
    /* TUNNEL */
    "JF TUNNEL|TUNNEL|decay=.86 zoom=1.03 zoom_react=1.2 hue_drift=.3 punch=.6 vignette=.5 flash_src=kick"
        "|tunnel size=.7 count=8 color=neon speed=.6 spin=.1 react=.8 src=bass target=glow bright=.5 shape=.5"
        "|logo size=.55 color=mono sat=0 bright=.9 react=.9 src=kick target=size trails=0 blend=screen",
    "WARP DRIVE|TUNNEL|decay=.9 zoom=1.06 zoom_react=1.5 rgb_split=.6 vignette=.6 flash_src=kick punch=.4"
        "|starfield count=24 speed=1.4 react=.8 src=bass color=ice thick=.5 bright=1.2"
        "|shockwave src=kick size=1.4 speed=.8 color=ice thick=.3 bright=.8",
    "CHECKER HOLE|TUNNEL|decay=.7 zoom=1.0 kaleido=0 vignette=.6 flash_src=snare invert=.6"
        "|tunnel size=.5 count=10 color=mono sat=0 speed=.8 spin=.15 react=.6 src=kick target=glow bright=1 shape=0"
        "|tunnel size=.5 count=10 color=neon speed=.8 spin=.15 react=1 src=hats target=color bright=.25 shape=.5 blend=screen",
    "CANDY WORMHOLE|TUNNEL|decay=.92 zoom=1.04 rot=.15 swirl=.3 hue_drift=.4 zoom_react=.8"
        "|tunnel size=.6 count=6 color=candy speed=.5 spin=-.2 react=.7 src=bass target=all bright=.4 shape=.9"
        "|wavering size=.5 count=2 color=candy thick=.4 react=.8 src=mid bright=.8",
    "POLY TUBE|TUNNEL|decay=.88 zoom=1.02 hue_drift=.2 vignette=.4 punch=.5"
        "|polytunnel count=12 shape=.3 color=rainbow speed=.6 spin=.4 thick=.4 react=.8 src=bass target=glow bright=1.1",
    "HYPERSPACE|TUNNEL|decay=.95 zoom=1.08 zoom_react=2 echo=.3 vignette=.5 rgb_split=.4 flash_src=kick strobe=.25"
        "|starfield count=24 speed=2 react=1 src=kick color=duo hue=.6 hue2=.95 thick=.8 bright=1.4",
    "SPIRAL GATE|TUNNEL|decay=.8 rot=.1 hue_drift=.2 vignette=.5 kaleido=0 punch=.5"
        "|spiral count=4 size=.4 color=sunset speed=.7 thick=.3 react=.8 src=bass target=glow bright=1"
        "|shockwave src=snare size=1.2 color=sunset thick=.2 bright=.6",
    /* LIQUID */
    "LIQUID GOLD|LIQUID|decay=.96 zoom=1.01 warp=.8 warp_scale=.6 warp_speed=.6 hue_drift=.05 vignette=.4 contrast=1.15"
        "|blobs count=6 size=.9 color=gold speed=.4 react=.8 src=bass target=size bright=.6 thick=.4"
        "|particles src=hats count=4 size=.6 color=gold speed=.4 bright=.9",
    "DEEP BLUE|LIQUID|decay=.97 zoom=1.015 warp=1.2 warp_scale=.4 warp_speed=.5 swirl=.2 vignette=.6 contrast=1.2"
        "|blobs count=7 size=.8 color=ice speed=.35 react=.9 src=bass target=all bright=.5 thick=.5"
        "|particles src=kick count=6 size=.9 color=ice speed=.6 bright=1.1 thick=.4",
    "TOXIC SLIME|LIQUID|decay=.95 zoom=.995 warp=1 warp_scale=.8 swirl=-.3 hue_drift=.03 contrast=1.2"
        "|blobs count=5 size=1.1 color=toxic speed=.5 react=.8 src=bass bright=.6 thick=.2"
        "|spaghetti count=5 size=.6 color=toxic thick=.2 react=.6 bright=.5 speed=.5",
    "LAVA LAMP|LIQUID|decay=.93 zoom=1.0 warp=.6 warp_speed=.3 vignette=.5 contrast=1.3"
        "|blobs count=8 size=1 color=fire speed=.25 react=.6 src=level bright=.7 thick=.6"
        "|blobs count=4 size=.6 color=sunset speed=.4 react=.8 src=kick bright=.4 thick=.2 blend=screen",
    "MILK FLOW|LIQUID|decay=.975 zoom=1.02 warp=1.4 warp_scale=1 warp_speed=.8 hue_drift=.15 sat=1.2"
        "|wave count=2 size=.5 thick=.5 color=rainbow react=1 src=level bright=1"
        "|particles src=snare count=5 size=.7 color=rainbow bright=1",
    "OCEAN WAVE|LIQUID|decay=.96 zoom=1.0 dy=.15 warp=.9 warp_scale=.3 warp_speed=.7 vignette=.3"
        "|wave count=3 size=.7 thick=.6 color=ice react=1 src=level bright=.9"
        "|blobs count=4 size=.5 color=ice speed=.4 bright=.3 react=.8 src=bass",
    "CHROME DRIP|LIQUID|decay=.95 zoom=1.01 dy=.25 warp=.7 sat=.2 contrast=1.4 vignette=.5"
        "|blobs count=6 size=.8 color=mono speed=.3 react=.8 src=bass bright=.6 thick=.3"
        "|lightning src=snare count=2 size=.9 color=ice bright=1",
    /* GEOMETRY */
    "NEON CHEVRON|GEOMETRY|decay=.0 zoom=1.0 vignette=.3 flash_src=kick punch=.7 shake=.3"
        "|chevron count=6 size=.8 color=duo hue=.6 hue2=.0 sat=.4 speed=1 thick=.6 react=.8 src=bass target=glow bright=1.1 shape=0 trails=0",
    "DIAMOND PULSE|GEOMETRY|decay=.6 zoom=1.02 vignette=.4 rgb_split=.5 punch=.8 flash_src=kick"
        "|chevron count=4 size=.6 color=neon speed=.8 thick=.8 react=1 src=kick target=all bright=1 shape=0"
        "|shape count=1 size=.4 shape=.3 thick=.3 color=mono sat=0 react=1 src=kick bright=1 trails=0",
    "SACRED SPIN|GEOMETRY|decay=.9 zoom=.99 rot=.2 kaleido=6 kal_spin=.3 hue_drift=.2"
        "|shape count=6 size=.7 shape=.15 thick=.2 spin=.4 color=rainbow react=.8 src=bass bright=.9"
        "|flower count=6 size=.8 thick=.3 color=gold react=.6 src=mid bright=.7",
    "CUBE DANCE|GEOMETRY|decay=.85 zoom=1.01 hue_drift=.1 vignette=.4 echo=.3"
        "|solid count=3 size=.9 shape=0 spin=.6 color=neon thick=.4 react=1 src=bass target=size bright=1"
        "|shockwave src=kick size=1.5 shape=.3 color=neon thick=.2 bright=.6",
    "HEX GRID|GEOMETRY|decay=.75 zoom=1.0 kaleido=6 kal_spin=.2 vignette=.5 flash_src=snare strobe=.2"
        "|shape count=12 size=.9 shape=.6 thick=.15 spin=.2 color=ice react=1 src=hats target=glow bright=1"
        "|shape count=1 size=.6 shape=.6 thick=.1 spin=-.3 color=neon react=1 src=kick bright=1",
    "SQUARE ROOT|GEOMETRY|decay=.0 vignette=.2 punch=.5 flash_src=kick"
        "|chevron count=8 size=.7 color=duo hue=.95 hue2=.55 speed=.9 thick=.9 react=.8 src=bass target=glow bright=1 shape=.5 trails=0",
    "TRIFORCE|GEOMETRY|decay=.88 zoom=1.03 rot=.1 hue_drift=.1 punch=.4 flash_src=kick"
        "|polytunnel count=9 shape=.15 color=gold speed=.5 spin=.2 thick=.5 react=.8 src=bass target=glow bright=1.1"
        "|particles src=kick count=5 color=gold size=.7 bright=.8",
    "OCTA FLOW|GEOMETRY|decay=.92 zoom=1.02 swirl=.3 hue_drift=.15 kaleido=4"
        "|solid count=2 size=.8 shape=.8 spin=.4 color=candy thick=.3 react=.8 src=bass bright=1",
    /* PARTICLE */
    "FIREWORKS|PARTICLE|decay=.93 zoom=1.0 dy=-.05 vignette=.3 flash_src=kick strobe=.15"
        "|particles src=kick count=12 size=1.2 color=rainbow speed=.1 thick=.4 shape=.8 bright=1.3"
        "|particles src=snare count=8 size=.9 color=gold speed=.1 thick=.3 shape=.7 bright=1 x=.6 y=.3",
    "SPARK STORM|PARTICLE|decay=.9 zoom=1.02 swirl=.4 hue_drift=.2 rgb_split=.3"
        "|particles src=hats count=6 size=.8 color=neon speed=1 thick=.3 shape=.5 bright=1.2"
        "|particles src=kick count=14 size=1.4 color=fire speed=.2 thick=.6 shape=.5 bright=1",
    "GALAXY|PARTICLE|decay=.96 zoom=1.0 rot=.15 swirl=.5 vignette=.5"
        "|particles src=level count=3 size=.5 color=ice speed=2 thick=.2 shape=.5 bright=1.1"
        "|spiral count=2 size=.3 color=ice speed=.2 thick=.6 bright=.15 react=.5 src=bass",
    "STAR RAIN|PARTICLE|decay=.88 zoom=1.0 dy=.4 vignette=.3"
        "|starfield count=20 speed=1 react=.8 src=bass color=duo hue=.55 hue2=.8 thick=.4 bright=1.2"
        "|particles src=snare count=8 size=1 color=duo hue=.55 hue2=.8 shape=.9 bright=1",
    "FIREFLIES|PARTICLE|decay=.95 zoom=1.005 warp=.6 warp_speed=.4 vignette=.6"
        "|particles src=hats count=3 size=.4 color=toxic speed=1.5 thick=.7 shape=.48 bright=1.2"
        "|blobs count=3 size=.5 color=toxic speed=.3 bright=.15 react=.5",
    "EMBER|PARTICLE|decay=.94 zoom=1.0 dy=.3 warp=.4 hue_drift=.02"
        "|particles src=kick count=10 size=.7 color=fire speed=.8 thick=.5 shape=.25 bright=1.3 y=-.7",
    "BIG BANG|PARTICLE|decay=.92 zoom=1.05 zoom_react=1.5 flash_src=kick strobe=.3 punch=.6 rgb_split=.4"
        "|particles src=kick count=20 size=1.8 color=rainbow speed=.1 thick=.5 shape=.5 bright=1.3"
        "|shockwave src=kick size=1.8 color=rainbow thick=.3 bright=.8",
    /* WAVES */
    "MILK SCOPE|WAVES|decay=.96 zoom=1.02 warp=.6 hue_drift=.3 rot=.05"
        "|wave count=1 size=.6 thick=.4 color=rainbow react=1 src=level bright=1.1"
        "|wavering count=1 size=.5 thick=.3 color=rainbow react=1 bright=.6",
    "SPECTRUM CITY|WAVES|decay=.6 zoom=1.0 dy=.1 vignette=.2"
        "|bars size=.8 thick=0 color=neon react=1 bright=1 trails=1"
        "|wave count=1 size=.3 thick=.2 color=mono sat=0 bright=.7 trails=0 y=.5",
    "RING SPECTRUM|WAVES|decay=.88 zoom=1.03 rot=.1 hue_drift=.2 kaleido=0"
        "|specring size=.9 thick=.4 color=rainbow spin=.3 bright=1.1"
        "|wavering count=2 size=.4 thick=.3 color=rainbow bright=.7",
    "OSCILLO|WAVES|decay=.8 vignette=.3 scan=.4"
        "|wave count=3 size=.8 thick=.5 color=toxic sat=.8 react=1 src=level bright=1.2",
    "SOUND RINGS|WAVES|decay=.93 zoom=1.04 hue_drift=.25 punch=.4"
        "|wavering count=4 size=.4 thick=.3 color=candy react=.8 src=bass bright=.9 spin=.2",
    "EQ MIRROR|WAVES|decay=.7 mirror=2 vignette=.3 rgb_split=.3"
        "|bars size=.9 thick=1 color=sunset bright=1 trails=1",
    "SPAGHETTI|WAVES|decay=.9 zoom=1.0 hue_drift=.1 rgb_split=.2"
        "|spaghetti count=12 size=.9 thick=.3 color=rainbow react=.8 speed=.6 bright=1",
    "FLOWER POWER|WAVES|decay=.9 zoom=1.02 rot=.2 kaleido=0 hue_drift=.3"
        "|flower count=5 size=.9 thick=.4 color=candy react=1 src=level spin=.3 bright=1"
        "|flower count=3 size=.5 thick=.3 color=candy react=.8 src=bass spin=-.4 bright=.7",
    /* RETRO */
    "SYNTHWAVE|RETRO|decay=.0 vignette=.4 scan=.35 rgb_split=.3"
        "|grid count=6 size=1 shape=.55 color=sunset speed=.8 thick=.3 react=.6 src=bass target=glow bright=1.1 trails=0"
        "|bars size=.25 thick=0 color=sunset bright=.4 trails=0 y=.3",
    "ARCADE|RETRO|decay=.5 pixelate=.35 scan=.5 vignette=.3 posterize=.6 flash_src=kick"
        "|chevron count=5 size=.8 color=toon speed=.7 thick=.9 react=.8 src=bass bright=1 shape=.5"
        "|shape count=4 size=.6 shape=.3 thick=0 spin=.6 color=toon react=1 src=kick bright=1",
    "VHS DREAM|RETRO|decay=.9 zoom=1.01 warp=.4 rgb_split=1 scan=.6 vignette=.6 sat=.8"
        "|plasma size=.6 color=sunset speed=.4 bright=.45 react=.6 src=bass"
        "|wave count=1 size=.4 thick=.3 color=mono sat=0 bright=.8 trails=0",
    "OUTRUN|RETRO|decay=.0 scan=.3 vignette=.5"
        "|grid count=10 size=1.2 shape=.6 color=neon speed=1.4 thick=.25 react=.8 src=kick target=glow bright=1.2 trails=0"
        "|starfield count=8 speed=.3 color=neon bright=.6 trails=0 y=.5",
    "8 BIT PARTY|RETRO|decay=.7 pixelate=.6 posterize=.8 flash_src=snare invert=.5"
        "|dots count=8 size=1 color=toon bright=1.1 trails=0"
        "|particles src=kick count=8 size=1 color=toon bright=1",
    "CRT LOGO|RETRO|decay=.85 zoom=1.01 scan=.7 rgb_split=.8 vignette=.6"
        "|logo size=.9 color=toxic react=.8 src=bass target=glow bright=1.1 trails=1"
        "|wave count=1 size=.3 thick=.2 color=toxic bright=.6 y=-.7",
    "DISCO DOTS|RETRO|decay=.0 vignette=.3 flash_src=kick strobe=.2"
        "|dots count=10 size=1.4 color=candy bright=1.2 trails=0",
    /* PSYCHO */
    "ACID TRIP|PSYCHO|decay=.97 zoom=1.02 rot=.2 warp=1.2 swirl=.6 hue_drift=.8 kaleido=8 kal_spin=.4 sat=1.3"
        "|plasma size=.5 color=rainbow speed=.6 bright=.25 react=.8 src=bass"
        "|wavering count=2 size=.5 thick=.4 color=rainbow bright=.8",
    "KALEIDO BLOOM|PSYCHO|decay=.93 zoom=1.03 kaleido=12 kal_spin=.3 hue_drift=.4 zoom_react=1"
        "|particles src=hats count=5 size=.7 color=candy bright=1.1"
        "|flower count=7 size=.6 thick=.3 color=candy react=.8 bright=.7",
    "MUSHROOM|PSYCHO|decay=.96 zoom=1.01 warp=1.5 warp_scale=.9 swirl=-.4 hue_drift=.5 kaleido=6 sat=1.4"
        "|blobs count=5 size=.7 color=candy speed=.4 bright=.4 react=.8 src=bass"
        "|spaghetti count=6 size=.6 thick=.3 color=rainbow bright=.6",
    "THIRD EYE|PSYCHO|decay=.9 zoom=1.04 hue_drift=.3 kaleido=8 kal_spin=-.3 vignette=.6 punch=.5"
        "|spiral count=6 size=.3 color=neon speed=.8 thick=.4 react=.9 src=bass bright=.7"
        "|shape count=1 size=.25 shape=0 thick=.08 color=mono sat=0 react=1 src=kick bright=1 trails=0",
    "MELT|PSYCHO|decay=.98 zoom=.99 dy=-.3 warp=1 warp_scale=1.4 hue_drift=.6 sat=1.2"
        "|wave count=2 size=.7 thick=.6 color=rainbow react=1 bright=1"
        "|particles src=kick count=6 color=rainbow size=.7 bright=1",
    "LASER SHOW|PSYCHO|decay=.6 vignette=.5 flash_src=kick strobe=.2 rgb_split=.4"
        "|lasers count=12 size=1 thick=.7 color=neon spin=.4 react=.8 src=bass target=glow bright=1.2 trails=0"
        "|lasers count=6 size=.8 thick=.9 color=ice spin=-.6 react=1 src=hats target=glow bright=.6 trails=0",
    "STROBE CITY|PSYCHO|decay=.4 flash_src=kick strobe=.6 invert=.4 punch=.8 shake=.5"
        "|chevron count=3 size=.6 color=mono sat=0 speed=1.5 thick=1 react=1 src=kick bright=1 shape=1",
    "THUNDER|PSYCHO|decay=.85 zoom=1.02 flash_src=snare strobe=.4 shake=.6 vignette=.6"
        "|lightning src=snare count=4 size=1 thick=.5 color=ice bright=1.3"
        "|lightning src=kick count=2 size=.8 thick=.4 color=neon bright=1",
    /* CLIP (use the CLIPS page: the clip layer shows the slices you play on the pads) */
    "CLIP CLEAN|CLIP|decay=.0 vignette=.1"
        "|clip size=1 bright=1 sat=1 trails=0 blend=mix",
    "CLIP TRAILS|CLIP|decay=.9 zoom=1.02 hue_drift=.1"
        "|clip size=1 bright=.6 sat=1 trails=1 blend=mix react=0",
    "CLIP KALEIDO|CLIP|decay=.0 kaleido=6 kal_spin=.3"
        "|clip size=1.2 bright=1 sat=1.2 trails=0 blend=mix",
    "CLIP TOON|CLIP|decay=.5 posterize=.5 contrast=1.3 flash_src=kick punch=.6"
        "|clip size=1 bright=1 color=toon trails=0 blend=mix"
        "|shockwave src=kick size=1.4 color=toon thick=.2 bright=.6 trails=0",
    "CLIP GLITCH|CLIP|decay=.3 rgb_split=1.5 scan=.4 flash_src=snare pixelate=.4 shake=.6"
        "|clip size=1 bright=1 trails=0 blend=mix",
    "CLIP NEON|CLIP|decay=.88 zoom=1.01 hue_drift=.2"
        "|clip size=1 bright=1 color=neon trails=0 blend=mix shape=1"
        "|wave count=1 size=.4 thick=.3 color=neon bright=.8",
    "CLIP MIRROR|CLIP|decay=.0 mirror=1 vignette=.3 flash_src=kick punch=.5"
        "|clip size=1 bright=1 trails=0 blend=mix",
    /* JF */
    "JF GOLD|JF|decay=.92 zoom=1.02 hue_drift=.0 vignette=.5 punch=.5 flash_src=kick"
        "|particles src=hats count=4 size=.8 color=gold bright=1"
        "|logo size=.8 color=gold react=.8 src=kick target=size bright=1 trails=0 blend=screen",
    "JF NEON|JF|decay=.9 zoom=1.03 rot=.05 hue_drift=.3 rgb_split=.4"
        "|logo size=.7 color=neon react=1 src=bass target=glow bright=1.1 trails=1"
        "|wavering count=1 size=.8 thick=.3 color=neon bright=.6",
    "JF KALEIDO|JF|decay=.94 zoom=1.02 kaleido=8 kal_spin=.3 hue_drift=.2"
        /* desktop fix: was "logo ... x=.35" alone. The kaleidoscope's wedge turns once in ~140 s and often caught only the gaps of
         * the logo: black for 40 s and more. Now the logo sits nearer the middle and turns slowly, and a ring always fills the wedge. */
        "|logo size=.5 color=rainbow react=.8 src=bass bright=.9 x=.1 spin=.25"
        "|wavering count=1 size=.55 thick=.25 color=rainbow react=.6 src=level bright=.5",
    "JF FIRE|JF|decay=.93 zoom=1.0 dy=.35 warp=.5 vignette=.5"
        "|particles src=kick count=8 size=.7 color=fire bright=1.1 y=-.6"
        "|logo size=.75 color=fire react=.8 src=kick target=glow bright=1 trails=0 blend=screen",
    "JF CHROME|JF|decay=.0 vignette=.4 contrast=1.2"
        "|chevron count=5 size=.7 color=mono sat=0 speed=.6 thick=.7 react=.6 src=bass bright=.5 shape=0 trails=0"
        "|logo size=.85 color=ice react=.9 src=kick target=size bright=1.2 trails=0 blend=mix",
    "JF STARS|JF|decay=.9 zoom=1.04 zoom_react=1"
        "|starfield count=20 speed=1.2 color=ice bright=1"
        "|logo size=.6 color=mono sat=0 react=1 src=kick target=size bright=1 trails=0 blend=screen",
    "JF TUNNEL 2|JF|decay=.9 zoom=1.05 hue_drift=.4 zoom_react=1"
        "|polytunnel count=10 shape=.3 color=rainbow speed=.7 thick=.4 react=.8 src=bass bright=1"
        "|logo size=.45 color=mono sat=0 react=1 src=kick bright=1 trails=0 blend=screen",
};
#define NFACT (int)(sizeof FACTORY / sizeof FACTORY[0])

int preset_factory_count(void) { return NFACT; }

static void parse_kv_list(void *base, const char *s, int is_layer, preset_t *p) {
    char tok[64];
    while (*s) {
        while (*s == ' ') s++;
        int k = 0;
        while (*s && *s != ' ' && k < 63) tok[k++] = *s++;
        tok[k] = 0;
        char *eq = strchr(tok, '=');
        if (!eq) continue;
        *eq = 0;
        if (is_layer) {
            layer_t *l = base;
            for (int i = 0; i < NLF; i++) if (!strcmp(tok, LFD[i].key)) { set_f(l, &LFD[i], eq + 1); break; }
        } else preset_set_field(p, tok, eq + 1);
    }
}

void preset_factory(int idx, preset_t *p) {
    preset_default(p);
    if (idx < 0 || idx >= NFACT) return;
    const char *s = FACTORY[idx];
    char part[600];
    int field = 0, li = 0;
    while (1) {
        const char *e = strchr(s, '|');
        int n = e ? (int)(e - s) : (int)strlen(s);
        if (n > (int)sizeof part - 1) n = sizeof part - 1;
        memcpy(part, s, n); part[n] = 0;
        if (field == 0) snprintf(p->name, sizeof p->name, "%s", part);
        else if (field == 1) preset_set_field(p, "cat", part);
        else if (field == 2) parse_kv_list(NULL, part, 0, p);
        else if (li < NLAYERS) {
            char ty[24]; int k = 0; const char *q = part;
            while (*q == ' ') q++;
            while (*q && *q != ' ' && k < 23) ty[k++] = *q++;
            ty[k] = 0;
            int t = LT_OFF;
            for (int i = 0; i < LT_COUNT; i++) if (!strcmp(ty, LT_NAMES[i])) t = i;
            layer_default(&p->L[li], t);
            parse_kv_list(&p->L[li], q, 1, p);
            li++;
        }
        field++;
        if (!e) break;
        s = e + 1;
    }
}

static float rf(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return (*s >> 8) * (1.0f / 16777216.0f); }

void preset_random(preset_t *p, uint32_t seed) {
    uint32_t s = seed * 2654435761u + 1;
    for (int i = 0; i < 4; i++) rf(&s);
    preset_default(p);
    snprintf(p->name, sizeof p->name, "RANDOM %04u", seed % 10000);
    p->cat = 6;
    p->decay = 0.8f + rf(&s) * 0.18f;
    p->zoom = 0.99f + rf(&s) * 0.05f;
    p->rot = (rf(&s) - 0.5f) * 0.4f;
    p->warp = rf(&s) < 0.5f ? rf(&s) * 1.2f : 0;
    p->swirl = (rf(&s) - 0.5f) * 0.6f;
    p->hue_drift = rf(&s) * 0.5f;
    p->zoom_react = rf(&s) * 1.2f;
    p->kaleido = rf(&s) < 0.35f ? (int)(rf(&s) * 4 + 2) * 2 : 0;
    p->punch = rf(&s) * 0.6f;
    p->rgb_split = rf(&s) < 0.3f ? rf(&s) * 0.8f : 0;
    p->vignette = 0.2f + rf(&s) * 0.4f;
    static const int field_t[] = { LT_TUNNEL, LT_PLASMA, LT_CHEVRON, LT_BLOBS, LT_SPIRAL, LT_LASERS };
    static const int prim_t[] = { LT_WAVE, LT_WAVERING, LT_SHAPE, LT_STAR, LT_PARTICLES, LT_STARFIELD, LT_RINGS, LT_SPAGHETTI, LT_FLOWER, LT_CUBE, LT_SPECRING, LT_LIGHTNING };
    int nl = 1 + (int)(rf(&s) * 2.99f);
    int col = 2 + (int)(rf(&s) * 9.99f);
    for (int i = 0; i < nl; i++) {
        int t = (i == 0 && rf(&s) < 0.5f) ? field_t[(int)(rf(&s) * 5.99f)] : prim_t[(int)(rf(&s) * 11.99f)];
        layer_t *l = &p->L[i];
        layer_default(l, t);
        l->color = rf(&s) < 0.7f ? col : (int)(rf(&s) * 11.99f);
        l->size = 0.4f + rf(&s) * 0.7f; l->count = 2 + (int)(rf(&s) * 10); l->react = 0.5f + rf(&s) * 0.6f;
        l->src = 1 + (int)(rf(&s) * 7.99f); l->target = (int)(rf(&s) * 5.99f);
        l->spin = (rf(&s) - 0.5f) * 0.8f; l->speed = 0.2f + rf(&s) * 0.8f; l->thick = 0.1f + rf(&s) * 0.6f;
        l->shape = rf(&s); l->hue = rf(&s); l->hue2 = rf(&s);
        l->bright = (t == LT_TUNNEL || t == LT_PLASMA || t == LT_CHEVRON || t == LT_BLOBS || t == LT_SPIRAL || t == LT_LASERS) ? 0.4f + rf(&s) * 0.4f : 0.8f + rf(&s) * 0.4f;
        if (t == LT_PARTICLES) l->src = 5 + (int)(rf(&s) * 2.99f);
    }
}

/* ---- desktop: the field tables for a generic editor (JF VIZ Desktop) */
int preset_field_count(int layer) { return layer ? NLF : NGF; }
const char *preset_field_info(int layer, int i, int *type, float *lo, float *hi, const char *const **names, int *nnames) {
    const fdesc_t *f = layer ? (i >= 0 && i < NLF ? &LFD[i] : NULL) : (i >= 0 && i < NGF ? &GF[i] : NULL);
    if (!f) return NULL;
    if (type) *type = f->type;
    if (lo) *lo = f->lo;
    if (hi) *hi = f->hi;
    if (names) *names = f->names;
    if (nnames) *nnames = f->nnames;
    return f->key;
}
static float get_f(const void *base, const fdesc_t *f) {
    if (f->type == F_FLOAT) return *(const float *)((const char *)base + f->off);
    return (float)*(const int *)((const char *)base + f->off);
}
float preset_get_num(const preset_t *p, const char *key) {
    if ((key[0] == 'L' || key[0] == 'l') && key[1] >= '1' && key[1] <= '0' + NLAYERS && key[2] == '.') {
        const layer_t *l = &p->L[key[1] - '1'];
        for (int i = 0; i < NLF; i++) if (!strcmp(key + 3, LFD[i].key)) return get_f(l, &LFD[i]);
        return 0;
    }
    for (int i = 0; i < NGF; i++) if (!strcmp(key, GF[i].key)) return get_f(p, &GF[i]);
    return 0;
}
