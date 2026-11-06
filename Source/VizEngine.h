/* JF VIZ Desktop (JJ DA PLUG): the MPC version's engine on the desktop. Owns a renderer (render.c) and a visual state
 * (vstate.c: preset, macros, pads, clip player) and turns one frame of analysis into one picture. One thread uses it
 * (the owner locks around edits). MIT. */
#pragma once
#include "VizTypes.h"
#include <memory>
#include <vector>

namespace jv
{
class ClipData;
void setLogoMask (const uint8_t* alpha, int w, int h);   // once; the data must live forever

class Engine
{
public:
    explicit Engine (int threads = -1);
    ~Engine();
    void setSize (int w, int h);            // keeps the picture
    int width() const { return W; }
    int height() const { return H; }

    vstate_t& state() { return vs; }        // preset (vs.p), clip settings, pad mode ...
    const vstate_t& state() const { return vs; }
    preset_t& preset() { return vs.p; }
    void setPreset (const preset_t& p);
    void setMacros (const float m[NUM_MACROS]);   // 0..1 host values
    float sensitivity() const { return sens; }

    /* one frame: dt seconds, the analysis snapshot (pad fields are filled here) */
    void frame (float dt, viz_in_t in);
    const uint32_t* pixels() const { return out.data(); }   // ARGB, width() x height()
    float renderMs() const { return lastMs; }

    void pad (int pad, float vel);          // vel 0 = release
    void setClip (std::shared_ptr<const ClipData> c);
    std::shared_ptr<const ClipData> clip() const { return clipData; }
    void setChop (int mode);                // 0 scenes, 1 16 equal, 2 8 equal, 3 4 equal
    void setHold (bool h) { vs.pf.freeze = h ? 1 : 0; }
    void setBlack (bool b) { vs.pf.blackout = b ? 1 : 0; }
    bool hold() const { return vs.pf.freeze || vs.freeze_t; }
    bool black() const { return vs.pf.blackout || vs.black_t; }
    void reset();
    void seed (uint32_t s);
    int playingSlice() const { return vs.playing ? vs.slice : -1; }
    const viz_in_t& lastIn() const { return in0; }

private:
    renderer_t* rn = nullptr;
    vstate_t vs;
    int W = 0, H = 0, threads = 2;
    std::vector<uint32_t> out;
    float lastMs = 0, sens = 0.5f;
    std::shared_ptr<const ClipData> clipData;
    std::vector<uint8_t> clipRgb;
    std::vector<uint32_t> tmpPx;
    int decoded = -1, cw = 0, ch = 0;
    int lastPadHits = 0;
    viz_in_t in0 {};
};
} // namespace jv
