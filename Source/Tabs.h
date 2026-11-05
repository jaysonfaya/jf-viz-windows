/* JF VIZ Desktop (JJ DA PLUG): the tabs. VIZ, PRESETS, EDIT, FX, CLIPS, PADS, REC, INFO. MIT. */
#pragma once
#include "Ui.h"

namespace jv
{
constexpr int NUM_TABS = 8;
extern const char* const TAB_NAMES[NUM_TABS];
std::unique_ptr<Tab> makeTab (int i, Ctx& ctx);
} // namespace jv
