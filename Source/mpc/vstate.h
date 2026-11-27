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
/* what a pad can fire along with its clip: one of the 16 FX, or a preset change (only when set; -1 = nothing) */
enum { PFX_NEXT = NFX, PFX_PREV, PFX_RANDOM, NPFX };
extern const char *const PFX_NAMES[NPFX];

typedef struct {
    preset_t p;
    perf_t pf;
    int pad_mode, cl_mode, chop, cl_over, cl_rev, cl_hold;
    float cl_speed, cl_opacity;
    /* the pad table: every pad plays its own clip (a bank slot) from st to en (frames). nslices = pads with a clip. */
    int st[NSLICE], en[NSLICE], pclip[NSLICE], nslices;
    char bank[NSLICE][64]; int bank_n[NSLICE];   /* clips in use, by folder name inside JF VIZ/Clips */
    double head; int slice, playing, seq_pos, held;
    float fx[NFX]; int freeze_t, black_t; float hue_jump;
    float pad_env; int pad_hits, pad_idx; float pad_vel;
    /* performance macros (Q-Links): offsets on top of the preset, 0 = the preset as saved */
    float m_form, m_size, m_dir, m_spin, m_trails, m_warp, m_split;
    int m_kal, m_pal, m_mirror;
    int pfx[NSLICE][2];     /* per pad: up to two FX / changes fired with the hit, -1 none */
    /* Q-Link effects (Q-Links 9-16 in full screen), 0 = off .. 1 = full; Q-Link 14 is the KALEIDO macro (m_kal) */
    float q_strobe, q_zoom, q_shake, q_glitch, q_stutter, q_echo, q_fade;
    double qclock;
    int want_preset;        /* set by a pad hit: +1 next, -1 previous, 2 random; the caller loads it and clears it */
} vstate_t;

void vs_init(vstate_t *v);
void vs_bank(vstate_t *v, int b, const char *name, int frames);   /* name "" clears the slot */
void vs_fill(vstate_t *v, int b, clip_t *c);         /* all pads = slices of bank b (chop mode) */
void vs_assign(vstate_t *v, int pad, int b, int st, int en);   /* one pad; b < 0 clears it */
void vs_clear_pads(vstate_t *v);
int vs_pads_text(const vstate_t *v, char *buf, int len);        /* "b,s,e;..." for 16 pads */
int vs_pfx_text(const vstate_t *v, char *buf, int len);         /* "a,b;..." for 16 pads */
void vs_fire(vstate_t *v, int fx, float vel);                   /* one FX or change, as an FX pad would */
/* returns 1 if the key was a state key (not a preset field); preset fields go to preset_set_field */
int vs_apply(vstate_t *v, const char *key, const char *val);
/* a pad: vel > 0 press, 0 release. Returns the pad index for the caller's own actions (PRESET mode) */
void vs_pad(vstate_t *v, int pad, float vel);
void vs_tick(vstate_t *v, float dt);
int vs_frame(const vstate_t *v, int *bank);        /* clip frame to show (in bank *bank), -1 none */
void vs_effective(const vstate_t *v, preset_t *p, perf_t *pf, int have_clip);
int vs_write(const vstate_t *v, char *buf, int len);   /* preset text + state lines */
void vs_parse(vstate_t *v, const char *text);
