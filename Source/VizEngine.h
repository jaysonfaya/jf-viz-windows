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
    /* clips: up to 16 banks; every pad plays its own bank from a start to an end frame (vstate pclip/st/en) */
    void setClip (std::shared_ptr<const ClipData> c);   // one clip, chopped onto all 16 pads (clears the other banks)
    std::shared_ptr<const ClipData> clip() const;      // the clip of pad 1 (or the first bank in use)
    void setBank (int b, std::shared_ptr<const ClipData> c);   // nullptr clears the bank (and its pads)
    std::shared_ptr<const ClipData> bank (int b) const { return b >= 0 && b < NSLICE ? banks[b] : nullptr; }
    void assign (int pad, int b, int st, int en) { vs_assign (&vs, pad, b, st, en); }   // b < 0 clears the pad
    void setChop (int mode);                // chops the clip of pad 1 onto all pads: 0 scenes, 1 16 equal, 2 8, 3 4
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
    std::shared_ptr<const ClipData> banks[NSLICE];
    std::vector<uint8_t> clipRgb;
    std::vector<uint32_t> tmpPx;
    int decoded = -1, decodedBank = -1, cw = 0, ch = 0;
    const ClipData* decodedPtr = nullptr;
    int lastPadHits = 0;
    viz_in_t in0 {};
};
} // namespace jv
