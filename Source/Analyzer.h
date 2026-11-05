/* JF VIZ Desktop (JJ DA PLUG): listens to the audio. Three bands (bass, mid, high), auto-levelled, and hits: kick (bass),
 * snare (mid), hats (high). process() runs on the audio thread and never blocks or allocates; snapshot() can be called
 * from any one other thread (a triple buffer in between). Also used offline for the export. MIT. */
#pragma once
#include "VizTypes.h"
#include <atomic>

namespace jv
{
class Analyzer
{
public:
    void prepare (double sampleRate);
    void process (const float* left, const float* right, int n);   // right may be nullptr
    void setSensitivity (float s) { sens.store (s, std::memory_order_relaxed); }
    const Features& snapshot();   // the newest one; valid until the next call
    void reset();

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void lp (double sr, double f, double q);
        void hp (double sr, double f, double q);
        inline float run (float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    struct Band
    {
        float acc = 0, env = 0, prev = 0, slow = 0, agc = 1e-4f;
        int since = 100000;
    };
    double sr = 48000;
    Biquad lowA, lowB, midH, midL, hiA;
    Band bass, mid, high, all;
    int hopN = 0, hop = 64, pubN = 0;
    float ring[512] = {};
    int ringPos = 0;
    float peakAgc = 0.05f;
    Features w;
    Features slots[3];
    std::atomic<int> midIdx { 1 };
    int wIdx = 0, rIdx = 2;
    std::atomic<float> sens { 0.5f };
    void endHop();
    bool onset (Band& b, float thr, int refrHops, float floor);
    void publish();
};
} // namespace jv
