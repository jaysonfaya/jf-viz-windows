/* JF VIZ (JJ DA PLUG): audio analysis. The audio thread feeds blocks (int16 stereo, 44.1 kHz); the render thread takes a
 * snapshot per frame (levels, kick/snare/hat hits, beat phase, spectrum, waveform). Deterministic: the export replays the
 * recorded audio through the same code. */
#pragma once
#include <stdint.h>

#define AN_WAVE 1024      /* ring of mono samples kept for the scope and the FFT */
#define AN_BANDS 32

typedef struct {
    /* filters (biquad state) */
    float lp_b[5], lp_z[2][2];     /* low band  (kick)  */
    float bp_b[5], bp_z[2][2];     /* mid band  (snare) */
    float hp_b[5], hp_z[2][2];     /* high band (hats)  */
    /* per band: fast envelope, slow average, adaptive peak, refractory counter */
    float fast[4], slow[4], peak[4], hold[4];
    int refr[4];
    /* events counted since the last snapshot */
    unsigned hits[3];
    float hitvel[3];
    float wave[AN_WAVE];
    unsigned wpos;
    float sens;                    /* 0..1, default 0.5 */
    double frames;                 /* frames analysed */
    /* tempo from the host (ppq) or from the onset tracker */
    double ppq, bpm; int playing; double ppq_frames;  /* frames at which ppq was taken */
    double last_kick_t, ioi, est_bpm;                 /* own tempo estimate from kick intervals */
} analysis_t;

typedef struct {
    float level, bass, mid, treb;          /* smoothed, ~0..1.2 */
    float kick, snare, hat;                /* pulse envelopes, 1 on a hit, decaying */
    int kick_hit, snare_hit, hat_hit;      /* hits since last frame */
    float beat;                            /* phase within the beat 0..1 */
    int beat_hit, bar_hit;
    float bpm;
    float pad; int pad_hit, pad_idx; float pad_vel;   /* filled by the engine from MIDI */
    float spec[AN_BANDS];
    float wave[256];
} viz_in_t;

void an_init(analysis_t *a);
void an_process(analysis_t *a, const int16_t *lr, int frames);
void an_transport(analysis_t *a, double ppq, double bpm, int playing);
/* builds the frame snapshot; keeps the smoothing state in `st` (owned by the reader) */
typedef struct {
    float level, bass, mid, treb, kick, snare, hat, pad;
    unsigned seen[3];
    double last_beat;
    float spec[AN_BANDS];
} an_reader_t;
void an_read(analysis_t *a, an_reader_t *st, viz_in_t *out, float dt);
