/* JF VIZ Desktop (JJ DA PLUG): the shared names. The visual itself is the MPC version's engine (Source/mpc, C):
 * render.h (renderer, preset_t, field tables), vstate.h (pads, clip player, macros), analysis.h (audio). MIT. */
#pragma once
#include <string>

extern "C" {
#include "mpc/render.h"
#include "mpc/vstate.h"
#include "mpc/analysis.h"
}

namespace jv
{
constexpr int NUM_MACROS = 23;
constexpr int NUM_PADS = 16;

/* the host parameters = the MPC version's Q-Link macros (1.4: + the 7 Q-Link effects; new ones only ever appended,
 * takes store them by this index) */
enum Macro
{
    M_INTENSITY, M_TEMPO, M_COLOR, M_BRIGHT, M_FORM, M_SIZE, M_DIRECTION, M_SPIN, M_TRAILS, M_WARP, M_KALEIDO, M_PALETTE,
    M_RGB, M_MIRROR, M_PRESET, M_SENS,
    M_STROBE, M_ZOOM, M_SHAKE, M_GLITCH, M_STUTTER, M_ECHO, M_FADE
};
/* the order the host sees them (= the MPC's Q-Links): 1-8 macros, 9-16 effects, then the rest */
extern const int HOST_ORDER[NUM_MACROS];
constexpr int NUM_QLINKS = 16;
extern const char* const MACRO_NAMES[NUM_MACROS];
extern const char* const MACRO_IDS[NUM_MACROS];
float macroDefault (int m);
std::string macroText (int m, float v);   // what a macro value means ("KALEIDO 6", "+25", "PRESET")

/* browser categories: INIT, the engine's 9 (CAT_NAMES), USER */
int numCategories();
const char* categoryName (int i);

/* the INIT preset (one calm scope ring) */
void initPreset (preset_t* p);
std::string presetText (const preset_t& p);           // the MPC text format (key=value lines)
bool presetFromText (preset_t& p, const std::string&); // false if nothing was read
} // namespace jv
