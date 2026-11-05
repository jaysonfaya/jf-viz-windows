/* JF VIZ Desktop (JJ DA PLUG): the analyser. MIT. */
#include "Analyzer.h"
#include <algorithm>
#include <cmath>

namespace jv
{
void Analyzer::Biquad::lp (double s, double f, double q)
{
    double w0 = 2 * 3.14159265358979 * f / s, c = std::cos (w0), al = std::sin (w0) / (2 * q), a0 = 1 + al;
    b0 = (float) ((1 - c) / 2 / a0); b1 = (float) ((1 - c) / a0); b2 = b0;
    a1 = (float) (-2 * c / a0); a2 = (float) ((1 - al) / a0);
}
void Analyzer::Biquad::hp (double s, double f, double q)
{
    double w0 = 2 * 3.14159265358979 * f / s, c = std::cos (w0), al = std::sin (w0) / (2 * q), a0 = 1 + al;
    b0 = (float) ((1 + c) / 2 / a0); b1 = (float) (-(1 + c) / a0); b2 = b0;
    a1 = (float) (-2 * c / a0); a2 = (float) ((1 - al) / a0);
}

void Analyzer::prepare (double sampleRate)
{
    sr = sampleRate > 1000 ? sampleRate : 48000;
    lowA.lp (sr, 130, 0.707); lowB.lp (sr, 130, 0.707);
    midH.hp (sr, 250, 0.707); midL.lp (sr, 2500, 0.707);
    hiA.hp (sr, 6500, 0.707);
    hop = std::max (16, (int) (sr / 750));   // ~1.3 ms
    reset();
}

void Analyzer::reset()
{
    for (auto* f : { &lowA, &lowB, &midH, &midL, &hiA }) f->z1 = f->z2 = 0;
    bass = mid = high = all = Band();
    hopN = pubN = 0;
    std::fill (std::begin (ring), std::end (ring), 0.0f);
    peakAgc = 0.05f;
}

void Analyzer::process (const float* l, const float* r, int n)
{
    for (int i = 0; i < n; i++)
    {
        float m = r ? 0.5f * (l[i] + r[i]) : l[i];
        if (! std::isfinite (m)) m = 0;
        float lo = lowB.run (lowA.run (m));
        float md = midL.run (midH.run (m));
        float hi = hiA.run (m);
        bass.acc += lo * lo; mid.acc += md * md; high.acc += hi * hi; all.acc += m * m;
        ring[ringPos] = m;
        ringPos = (ringPos + 1) & 511;
        peakAgc = std::max (peakAgc * 0.99999f, std::fabs (m));
        if (++hopN >= hop) { endHop(); hopN = 0; }
    }
}

bool Analyzer::onset (Band& b, float thr, int refr, float floor)
{
    bool hit = b.env > b.slow * thr && b.env > b.agc * floor && b.env > b.prev * 1.02f && b.since > refr && b.env > 1e-5f;
    if (hit) b.since = 0;
    return hit;
}

void Analyzer::endHop()
{
    const float hopSec = hop / (float) sr;
    const float rel = std::exp (-hopSec / 0.06f), slowK = std::exp (-hopSec / 0.45f), agcK = std::exp (-hopSec / 5.0f);
    for (Band* b : { &bass, &mid, &high, &all })
    {
        float e = std::sqrt (b->acc / hop);
        b->acc = 0;
        b->prev = b->env;
        b->env = e > b->env ? e : b->env * rel + e * (1 - rel);
        b->slow = b->slow * slowK + b->env * (1 - slowK);
        b->agc = std::max (b->agc * agcK, b->env);
        b->agc = std::max (b->agc, 1e-4f);
        b->since++;
    }
    float s = sens.load (std::memory_order_relaxed);
    float thr = 1.12f + (1.0f - s) * 0.8f;
    int hopsPerSec = (int) (sr / hop);
    if (onset (bass, thr + 0.08f, hopsPerSec * 110 / 1000, 0.25f)) w.kicks++;
    if (onset (mid, thr + 0.25f, hopsPerSec * 140 / 1000, 0.45f)) w.snares++;
    if (onset (high, thr + 0.05f, hopsPerSec * 60 / 1000, 0.18f)) w.hats++;
    if (++pubN >= 4) { pubN = 0; publish(); }
}

void Analyzer::publish()
{
    w.level = std::min (1.0f, all.env / all.agc);
    w.bass = std::min (1.0f, bass.env / bass.agc);
    w.mid = std::min (1.0f, mid.env / mid.agc);
    w.high = std::min (1.0f, high.env / high.agc);
    float inv = 1.0f / std::max (peakAgc, 0.02f);
    for (int i = 0; i < 512; i++) w.wave[i] = std::clamp (ring[(ringPos + i) & 511] * inv, -1.0f, 1.0f);
    slots[wIdx] = w;
    wIdx = midIdx.exchange (wIdx | 4, std::memory_order_acq_rel) & 3;
}

const Features& Analyzer::snapshot()
{
    if (midIdx.load (std::memory_order_acquire) & 4) rIdx = midIdx.exchange (rIdx, std::memory_order_acq_rel) & 3;
    return slots[rIdx];
}
} // namespace jv
