/* JF VIZ Desktop (JJ DA PLUG): audio into the MPC engine's analysis. MIT. */
#include "Analyzer.h"
#include <cmath>
#include <cstring>

namespace jv
{
Analyzer::Analyzer()
{
    buf.resize ((size_t) fifo.getTotalSize() * 2);
    tmp.resize (8192 * 2);
    an_init (&an);
}

void Analyzer::prepare (double hostRate)
{
    step = (hostRate > 1000 ? hostRate : 44100.0) / 44100.0;
    reset();
}

void Analyzer::reset()
{
    float s = an.sens;
    an_init (&an);
    an.sens = s;
    rd = an_reader_t {};
    fifo.reset();
    phase = 0; prevL = prevR = 0;
}

void Analyzer::push (const float* l, const float* r, int n)
{
    if (! r) r = l;
    /* linear resampling to 44.1 kHz, in chunks */
    int16_t out[512 * 2];
    int k = 0;
    auto flush = [&] {
        if (k == 0) return;
        const auto sc = fifo.write (k);
        if (sc.blockSize1 > 0) memcpy (&buf[(size_t) sc.startIndex1 * 2], out, (size_t) sc.blockSize1 * 4);
        if (sc.blockSize2 > 0) memcpy (&buf[(size_t) sc.startIndex2 * 2], out + sc.blockSize1 * 2, (size_t) sc.blockSize2 * 4);
        k = 0;
    };
    auto q = [] (float x) { if (! std::isfinite (x)) x = 0; x = x < -1 ? -1 : x > 1 ? 1 : x; return (int16_t) std::lround (x * 32767.0f); };
    for (int i = 0; i < n; i++)
    {
        float cl = l[i], cr = r[i];
        while (phase < 1.0)
        {
            float a = (float) phase;
            out[k * 2] = q (prevL + (cl - prevL) * a);
            out[k * 2 + 1] = q (prevR + (cr - prevR) * a);
            if (++k == 512) flush();
            phase += step;
        }
        phase -= 1.0;
        prevL = cl; prevR = cr;
    }
    flush();
}

void Analyzer::setTransport (double ppq, double bpm, bool playing)
{
    tPpq.store (ppq, std::memory_order_relaxed);
    tBpm.store (bpm, std::memory_order_relaxed);
    tPlaying.store (playing ? 1 : 0, std::memory_order_relaxed);
}

void Analyzer::pull()
{
    int ready = fifo.getNumReady();
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (ready == 0)
    {
        if (now - lastAudio > 0.5) { int16_t z[256] = {}; an_process (&an, z, 128); }   /* no audio: let it decay */
        return;
    }
    lastAudio = now;
    int pl = tPlaying.load (std::memory_order_relaxed);
    if (pl >= 0 && (pl != lastPlaying || pl == 1))
    {
        an_transport (&an, tPpq.load (std::memory_order_relaxed), tBpm.load (std::memory_order_relaxed), pl);
        lastPlaying = pl;
    }
    while (ready > 0)
    {
        int n = juce::jmin (ready, (int) tmp.size() / 2);
        const auto sc = fifo.read (n);
        if (sc.blockSize1 > 0) memcpy (tmp.data(), &buf[(size_t) sc.startIndex1 * 2], (size_t) sc.blockSize1 * 4);
        if (sc.blockSize2 > 0) memcpy (tmp.data() + sc.blockSize1 * 2, &buf[(size_t) sc.startIndex2 * 2], (size_t) sc.blockSize2 * 4);
        an_process (&an, tmp.data(), n);
        ready -= n;
    }
}

void Analyzer::read (viz_in_t& in, float dt)
{
    memset (&in, 0, sizeof in);
    an_read (&an, &rd, &in, dt);
    lastLevel = in.level;
}
} // namespace jv
