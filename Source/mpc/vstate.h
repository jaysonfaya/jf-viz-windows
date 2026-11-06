/* JF VIZ (JJ DA PLUG): everything that decides the picture apart from the audio: the preset, the performance controls,
 * the pads and the clip player. The live plugin and the video export both drive one of these, so an export replays a
 * recorded take with the same rules. */
#pragma once
#include "render.h"
#include "clips.h"

enum { PM_CLIP, PM_SEQ, PM_PRESET, PM_FX, PM_COUNT };
enum { CLM_ONESHOT, CLM_LOOP, CLM_GATE, CLM_COUNT };
enum { CO_OFF, CO_MIX, CO_ADD, CO_SCREEN, CO_KEY, CO_COUNT };
#define NFX 16
extern const char *const FX_NAMES[NFX];
extern const char *const PM_NAMES[PM_COUNT];

typedef struct {
    preset_t p;
    perf_t pf;
    int pad_mode, cl_mode, chop, cl_over, cl_rev, cl_hold;
    float cl_speed, cl_opacity;
    int st[NSLICE], en[NSLICE], nslices, clip_n;
    double head; int slice, playing, seq_pos, held;
    float fx[NFX]; int freeze_t, black_t; float hue_jump;
    float pad_env; int pad_hits, pad_idx; float pad_vel;
    /* performance macros (Q-Links): offsets on top of the preset, 0 = the preset as saved */
    float m_form, m_size, m_dir, m_spin, m_trails, m_warp, m_split;
    int m_kal, m_pal, m_mirror;
} vstate_t;

void vs_init(vstate_t *v);
void vs_set_clip(vstate_t *v, clip_t *c);          /* recomputes slices (c may be NULL) */
/* returns 1 if the key was a state key (not a preset field); preset fields go to preset_set_field */
int vs_apply(vstate_t *v, const char *key, const char *val);
/* a pad: vel > 0 press, 0 release. Returns the pad index for the caller's own actions (PRESET mode) */
void vs_pad(vstate_t *v, int pad, float vel);
void vs_tick(vstate_t *v, float dt);
int vs_frame(const vstate_t *v);                   /* clip frame to show, -1 none */
void vs_effective(const vstate_t *v, preset_t *p, perf_t *pf, int have_clip);
int vs_write(const vstate_t *v, char *buf, int len);   /* preset text + state lines */
void vs_parse(vstate_t *v, const char *text);
