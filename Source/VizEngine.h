/* JF VIZ Desktop (JJ DA PLUG): the visual engine. Renders on the CPU into a 32-bit ARGB picture:
 *   1. feedback: the last picture is zoomed, turned, warped and faded (MilkDrop-style trails),
 *   2. the preset's layers are drawn on top (additive light),
 *   3. post effects (kaleidoscope, mirror, RGB split, strobe, scanlines ...) make the picture that is shown.
 * Every step runs in horizontal bands on several threads; drawing is clipped per band, so the bands never touch.
 * Not thread safe by itself: one thread calls step() and render() (the owner locks around edits). MIT. */
#pragma once
#include "VizTypes.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace jv
{
class ClipData;

/* a few worker threads for parallel-for over bands; the calling thread works too */
class Workers
{
public:
    explicit Workers (int threads);
    ~Workers();
    void run (int jobs, const std::function<void (int)>& fn);
    int size() const { return (int) th.size() + 1; }
private:
    std::vector<std::thread> th;
    std::mutex mx;
    std::condition_variable cv, done;
    const std::function<void (int)>* job = nullptr;
    int jobs = 0, busy = 0;
    std::atomic<int> next { 0 };
    uint64_t gen = 0;
    bool quit = false;
    void loop();
};

/* the JF logo as an alpha mask (shared by every engine) */
struct Mask
{
    int w = 0, h = 0;
    std::vector<uint8_t> a;
};
void setLogoMask (std::shared_ptr<const Mask>);

class Engine
{
public:
    explicit Engine (int threads = -1);
    ~Engine();

    void setSize (int w, int h);          // keeps the picture (scaled)
    int width() const { return W; }
    int height() const { return H; }

    void setPreset (const Preset& p);
    const Preset& preset() const { return pre; }
    Preset& edit() { return pre; }        // change the preset in place (same thread / under the owner's lock)
    void setMacros (const float m[NUM_MACROS]);
    float macro (int i) const { return mac[i]; }

    /* advance the time by dt seconds with what the music is doing, then draw the picture */
    void step (float dt, const Features& f);
    void render();
    const uint32_t* pixels() const { return out.data(); }   // ARGB, width() x height()

    /* pads */
    void padPulse (float vel);            // the PADS source
    void triggerFx (int fx, float vel);   // PADFX_NAMES (15 = random preset is done by the owner)
    void setClip (std::shared_ptr<const ClipData> c);
    std::shared_ptr<const ClipData> clip() const { return clipData; }
    void clipJump (int slice);            // play from this slice (loops it)
    void clipNextSlice();
    int clipSlice() const { return curSlice; }
    double clipPos() const { return clipHead; }

    void setHold (bool h) { hold = h; }
    void setBlack (bool b) { black = b; }
    bool isHold() const { return hold; }
    bool isBlack() const { return black; }
    void clear();
    void seed (uint32_t s) { rng = s ? s : 1; }

    float renderMs() const { return lastMs; }
    float spectrum (int i) const { return spec[i & 63]; }
    float pulse (int src) const;          // the current value of a reaction source, 0..1
    float time() const { return (float) t; }
    float sensitivity() const;            // beat sensitivity after the macro (for the analyser)

private:
    struct Particle { float x, y, vx, vy, life, hue, size; };
    struct Star { float x, y, z; };
    struct LayerState
    {
        double angle = 0, hue = 0, phase = 0, wob = 0;
        float react = 0, last = 0;
        std::vector<Particle> parts;
        std::vector<Star> stars;
        uint32_t seenHits = 0;
    };
    struct Eff   // the preset after the macros and pad FX
    {
        Fx fx;
        Layer layers[NUM_LAYERS];
        int palette = 0;
        float intensity = 1, bright = 1, sizeMul = 1, formAdd = 0, hueShift = 0, spinAdd = 0;
        float flash = 0, blackout = 0;
        bool invertNow = false;
    };

    int W = 0, H = 0;
    std::vector<uint32_t> fb, cur, out;
    std::vector<float> polR, polA;   // per pixel polar coordinates (kaleidoscope)
    std::unique_ptr<Workers> pool;
    Preset pre;
    float mac[NUM_MACROS];
    Eff e;
    LayerState ls[NUM_LAYERS];
    double t = 0;
    float dtLast = 1.0f / 60;
    float kickP = 0, snareP = 0, hatP = 0, beatP = 0, padP = 0;
    uint32_t lastKicks = 0, lastSnares = 0, lastHats = 0;
    bool firstStep = true;
    Features feat;
    float spec[64] = {}, specMax = 0.05f;
    float fxP[NUM_PADS] = {};
    float hueJump = 0;
    double kAngle = 0, shakeX = 0, shakeY = 0;
    bool hold = false, black = false;
    uint32_t rng = 0x2468ace1u;
    float lastMs = 0;

    std::shared_ptr<const ClipData> clipData;
    double clipHead = 0;
    int curSlice = -1, decodedFrame = -1, clipW = 0, clipH = 0;
    std::vector<uint32_t> clipPx;

    float rnd();   // 0..1
    void computeEff();
    void stepLayers (float dt);
    void stepClip (float dt);
    void warpBand (int y0, int y1, float decay);
    void drawBand (int y0, int y1);
    void postBand (int y0, int y1);
    void drawLayer (int i, int y0, int y1);
    void buildPolar();
    friend struct Draw;
};
} // namespace jv
