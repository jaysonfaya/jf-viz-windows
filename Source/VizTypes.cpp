/* JF VIZ Desktop (JJ DA PLUG): shared names, INIT, the text format. MIT. */
#include "VizTypes.h"
#include <cmath>
#include <cstdio>
#include <vector>

namespace jv
{
const char* const MACRO_NAMES[NUM_MACROS] = { "INTENSITY", "TEMPO", "COLOUR", "BRIGHTNESS", "FORM", "SIZE", "DIRECTION", "SPIN",
    "TRAILS", "WARP", "KALEIDO", "PALETTE", "RGB SPLIT", "MIRROR", "PRESET", "BEAT SENS",
    "STROBE", "ZOOM PUNCH", "SHAKE", "GLITCH", "STUTTER", "ECHO", "FADE OUT" };
const char* const MACRO_IDS[NUM_MACROS] = { "intensity", "tempo", "colour", "bright", "form", "size", "direction", "spin", "trails",
    "warp", "kaleido", "palette", "rgb", "mirror", "preset", "sens",
    "q_strobe", "q_zoom", "q_shake", "q_glitch", "q_stutter", "q_echo", "q_fade" };
const int HOST_ORDER[NUM_MACROS] = { M_INTENSITY, M_TEMPO, M_COLOR, M_SIZE, M_FORM, M_SPIN, M_TRAILS, M_WARP,
    M_STROBE, M_ZOOM, M_SHAKE, M_GLITCH, M_STUTTER, M_KALEIDO, M_ECHO, M_FADE,
    M_BRIGHT, M_DIRECTION, M_PALETTE, M_RGB, M_MIRROR, M_PRESET, M_SENS };

float macroDefault (int m)
{
    switch (m)
    {
        case M_COLOR: case M_WARP: case M_KALEIDO: case M_PALETTE: case M_RGB: case M_MIRROR: case M_PRESET: return 0.0f;
        case M_STROBE: case M_ZOOM: case M_SHAKE: case M_GLITCH: case M_STUTTER: case M_ECHO: case M_FADE: return 0.0f;
        default: return 0.5f;
    }
}

std::string macroText (int m, float v)
{
    char b[64];
    auto bi = [&] (float x) { snprintf (b, sizeof b, "%+d", (int) std::lround (x * 100)); return std::string (b); };
    switch (m)
    {
        case M_INTENSITY: case M_TEMPO: case M_BRIGHT: snprintf (b, sizeof b, "%d %%", (int) std::lround (v * 200)); return b;
        case M_COLOR: snprintf (b, sizeof b, "%+d", (int) std::lround (v * 360)); return std::string (b) + "\xc2\xb0";
        case M_FORM: case M_SIZE: case M_DIRECTION: case M_SPIN: case M_TRAILS: return bi (v * 2 - 1);
        case M_WARP: case M_RGB: case M_SENS: snprintf (b, sizeof b, "%d %%", (int) std::lround (v * 100)); return b;
        case M_KALEIDO: { int k = (int) std::lround (v * 12); if (k < 2) return "PRESET"; snprintf (b, sizeof b, "%d", k); return b; }
        case M_PALETTE: { int k = (int) std::lround (v * 12); return k <= 0 ? "PRESET" : std::string (CM_NAMES[(k - 1) % CM_COUNT]); }
        case M_MIRROR: { static const char* M[] = { "PRESET", "LEFT", "TOP", "QUAD" }; return M[(int) std::lround (v * 3) & 3]; }
        case M_STROBE: case M_ZOOM: case M_SHAKE: case M_GLITCH: case M_STUTTER: case M_ECHO: case M_FADE:
            if (v < 0.005f) return "OFF";
            snprintf (b, sizeof b, "%d %%", (int) std::lround (v * 100)); return b;
        default: return "";
    }
}

int numCategories() { return NCATS + 2; }
const char* categoryName (int i)
{
    if (i <= 0) return "INIT";
    if (i <= NCATS) return CAT_NAMES[i - 1];
    return "USER";
}

void initPreset (preset_t* p)
{
    preset_default (p);
    preset_parse (p, "name=INIT\ndecay=0.86\nzoom=1.01\nhue_drift=0.1\nvignette=0.4\npunch=0.3\nflash_src=kick\n"
                     "L1.type=wavering\nL1.src=level\nL1.target=glow\nL1.color=neon\nL1.count=1\nL1.size=0.7\nL1.thick=0.35\n"
                     "L1.react=0.7\nL1.bright=0.9\nL1.trails=1\n");
    snprintf (p->name, sizeof p->name, "INIT");
    p->cat = 0;
}

std::string presetText (const preset_t& p)
{
    std::vector<char> b (16384);
    int n = preset_write (&p, b.data(), (int) b.size());
    return std::string (b.data(), (size_t) (n > 0 ? n : 0));
}

bool presetFromText (preset_t& p, const std::string& s)
{
    preset_t q;
    preset_default (&q);
    if (preset_parse (&q, s.c_str()) <= 0) return false;
    p = q;
    return true;
}
} // namespace jv
