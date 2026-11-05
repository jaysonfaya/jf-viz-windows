/* JF VIZ Desktop (JJ DA PLUG): what a visual is made of. A preset = up to 6 layers (a shape that reacts to the music) plus the
 * feedback ("MilkDrop") motion and the post effects. Plain data, no JUCE. MIT. */
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace jv
{
constexpr int NUM_LAYERS = 6;
constexpr int NUM_MACROS = 16;
constexpr int NUM_PADS = 16;

enum Shape
{
    SH_OFF, SH_RING, SH_ORB, SH_POLYGON, SH_STAR, SH_TUNNEL, SH_SPIRAL, SH_WAVE, SH_CIRCLEWAVE, SH_BARS, SH_RADIALBARS,
    SH_PARTICLES, SH_STARFIELD, SH_LASERS, SH_GRID, SH_CUBE, SH_BLOBS, SH_FLOWER, SH_LISSAJOUS, SH_LOGO, SH_CLIP, SH_RAYS,
    SH_PLASMA, SH_DOTS, NUM_SHAPES
};
extern const char* const SHAPE_NAMES[NUM_SHAPES];

/* what a layer reacts to */
enum Source { SRC_NONE, SRC_LEVEL, SRC_KICK, SRC_SNARE, SRC_HATS, SRC_BASS, SRC_MID, SRC_HIGH, SRC_BEAT, SRC_PADS, NUM_SOURCES };
extern const char* const SOURCE_NAMES[NUM_SOURCES];

/* what the reaction moves (bit flags) */
enum Target { TG_SIZE = 1, TG_GLOW = 2, TG_SPIN = 4, TG_POS = 8, TG_COLOR = 16, TG_COUNT = 32 };
constexpr int NUM_TARGETS = 6;
extern const char* const TARGET_NAMES[NUM_TARGETS];

constexpr int NUM_PALETTES = 14;
extern const char* const PALETTE_NAMES[NUM_PALETTES];

struct Layer
{
    int shape = SH_OFF;
    int src = SRC_KICK;
    float amt = 0.6f;         // how strongly it reacts, 0..1
    int targets = TG_SIZE | TG_GLOW;
    float size = 0.4f;        // 0..1 (of the screen height)
    float x = 0, y = 0;       // -1..1
    float spin = 0;           // -1..1 turns
    int count = 8;            // 1..64: rings, sides of copies, particles ...
    float thick = 0.3f;       // 0..1 line width
    float form = 0.5f;        // 0..1, means something per shape (sides, twist, depth ...)
    float hue = 0;            // 0..1 position in the palette
    float hueSpeed = 0.1f;    // -1..1 how fast the colour runs through the palette
    float bright = 0.8f;      // 0..1
    int sym = 1;              // 1..8 rotated copies
};

struct Fx
{
    float decay = 0.90f;      // trails: 0.5 (none) .. 0.995 (forever)
    float zoom = 0.1f;        // -1..1 (positive flies in)
    float rot = 0;            // -1..1
    float warp = 0.2f;        // 0..1.5
    float warpSpeed = 0.4f;   // 0..1
    float swirl = 0;          // -1..1
    float dx = 0, dy = 0;     // -1..1 drift
    float beatZoom = 0.3f;    // 0..1 zoom punch on the kick
    int kaleido = 0;          // 0 off, else 2..16 segments
    float kaleidoSpin = 0;    // -1..1
    int mirror = 0;           // 0 off, 1 X, 2 Y, 3 both
    float rgbSplit = 0;       // 0..1
    float strobe = 0;         // 0..1 white flash on the beat
    int invert = 0;           // 0 off, 1 on the snare
    float punch = 0.2f;       // 0..1 brighter on the kick
    float shake = 0;          // 0..1
    float pixel = 0;          // 0..1
    float scan = 0;           // 0..1 scanlines
    float sens = 0.5f;        // beat sensitivity 0..1
};

struct Preset
{
    std::string name = "INIT", category = "INIT";
    int palette = 0;
    Layer layers[NUM_LAYERS];
    Fx fx;
    std::string toJson() const;
    bool fromJson (const std::string&);   // false if it is not a preset
};

enum Macro
{
    M_INTENSITY, M_TEMPO, M_COLOR, M_BRIGHT, M_FORM, M_SIZE, M_DIRECTION, M_SPIN, M_TRAILS, M_WARP, M_KALEIDO, M_PALETTE,
    M_RGB, M_MIRROR, M_PRESET, M_SENS
};
extern const char* const MACRO_NAMES[NUM_MACROS];
extern const char* const MACRO_IDS[NUM_MACROS];
float macroDefault (int m);

/* what the music is doing right now (filled by the analyser, read by the renderer) */
struct Features
{
    float level = 0, bass = 0, mid = 0, high = 0;   // 0..1, auto-levelled
    uint32_t kicks = 0, snares = 0, hats = 0;       // counters: a change = a hit
    float wave[512] = {};                            // the last 512 samples (mono)
    float bpm = 0;
};

/* pad modes and pad FX */
enum PadMode { PM_SLICES, PM_SCENESEQ, PM_PRESETS, PM_FX, NUM_PADMODES };
extern const char* const PADMODE_NAMES[NUM_PADMODES];
extern const char* const PADFX_NAMES[NUM_PADS];

std::vector<Preset> factoryPresets();   // the first one is INIT
extern const char* const CATEGORIES[];  // nullptr-terminated, in browser order
} // namespace jv
