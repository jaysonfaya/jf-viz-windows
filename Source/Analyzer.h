/* JF VIZ Desktop (JJ DA PLUG): feeds the MPC engine's audio analysis (analysis.c: 44.1 kHz int16 stereo).
 * The audio thread converts the host's audio (any rate) to 44.1 kHz int16 and pushes it into a lock-free FIFO; the render
 * thread pulls it into the analysis and reads one snapshot per frame. The export does both on one thread (deterministic). */
#pragma once
#include "VizTypes.h"
#include <juce_core/juce_core.h>
#include <atomic>
#include <vector>

namespace jv
{
class Analyzer
{
public:
    Analyzer();
    void prepare (double hostRate);
    /* audio thread: never blocks; drops audio if nobody pulls */
    void push (const float* left, const float* right, int n);
    void setTransport (double ppq, double bpm, bool playing);   // audio thread (host play head)
    /* render thread */
    void pull();                                   // everything pushed so far into the analysis
    void read (viz_in_t& in, float dt);            // the frame's snapshot
    void setSensitivity (float s) { an.sens = s; }
    void reset();
    float level() const { return lastLevel; }
private:
    analysis_t an;
    an_reader_t rd {};
    juce::AbstractFifo fifo { 1 << 17 };
    std::vector<int16_t> buf;   // stereo frames
    double step = 1, phase = 0;
    float prevL = 0, prevR = 0;
    std::atomic<double> tPpq { 0 }, tBpm { 0 };
    std::atomic<int> tPlaying { -1 };
    int lastPlaying = -2;
    double lastAudio = 0;
    float lastLevel = 0;
    std::vector<int16_t> tmp;
};
} // namespace jv
