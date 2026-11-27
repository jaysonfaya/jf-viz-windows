/* JF VIZ Desktop (JJ DA PLUG): the MPC engine on the desktop. MIT. */
#include "VizEngine.h"
#include "Clip.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

/* ---- what vstate.c needs of a clip: a jv::ClipData behind the C pointer */
extern "C" int clip_frames (const clip_t* c)
{
    return c ? reinterpret_cast<const jv::ClipData*> (c)->frames() : 0;
}

extern "C" int clip_slices (const clip_t* c, int mode, int start[NSLICE], int end[NSLICE])
{
    if (! c) return 0;
    auto* d = reinterpret_cast<const jv::ClipData*> (c);
    int n = d->frames();
    if (n <= 0) return 0;
    std::vector<int> st;
    if (mode == 0 && ! d->sceneCuts.empty())
    {
        st.push_back (0);
        for (int k : d->sceneCuts) if (k > 0 && k < n && (int) st.size() < NSLICE) st.push_back (k);   /* strongest cuts first */
        std::sort (st.begin(), st.end());
        st.erase (std::unique (st.begin(), st.end()), st.end());
    }
    else
    {
        int parts = mode == 2 ? 8 : mode == 3 ? 4 : 16;
        parts = std::min (parts, n);
        for (int i = 0; i < parts; i++) st.push_back ((int) ((int64_t) n * i / parts));
    }
    int m = std::min ((int) st.size(), NSLICE);
    for (int i = 0; i < NSLICE; i++)   /* all 16 pads, like the MPC: fewer slices repeat (pad 5 = slice 1 with 4 slices) */
    {
        int k = i % m;
        start[i] = st[(size_t) k]; end[i] = k + 1 < m ? st[(size_t) k + 1] : n;
        if (end[i] <= start[i]) end[i] = start[i] + 1;
    }
    return m;
}

namespace jv
{
void setLogoMask (const uint8_t* a, int w, int h) { rn_set_logo (a, w, h); }

Engine::Engine (int th)
{
    threads = th < 0 ? std::clamp ((int) std::thread::hardware_concurrency() - 1, 1, 8) : std::max (1, th);
    vs_init (&vs);
    initPreset (&vs.p);
    setSize (640, 400);
}

Engine::~Engine()
{
    if (rn) rn_destroy (rn);
}

void Engine::setSize (int w, int h)
{
    w = std::clamp (w, 16, 4096); h = std::clamp (h, 16, 4096);
    if (rn && w == W && h == H) return;
    if (! rn) rn = rn_create (w, h, threads);
    else rn_resize (rn, w, h);
    W = w; H = h;
    out.assign ((size_t) (w * h), 0xff000000u);
}

void Engine::reset() { if (rn) rn_reset (rn); }
void Engine::seed (uint32_t s) { if (rn) rn_seed (rn, s); }

void Engine::setPreset (const preset_t& p) { vs.p = p; }

void Engine::setMacros (const float m[NUM_MACROS])
{
    auto c = [&] (int i) { return std::clamp (m[i], 0.0f, 1.0f); };
    vs.pf.intensity = c (M_INTENSITY) * 2;
    vs.pf.speed = c (M_TEMPO) * 2;
    vs.pf.hue = c (M_COLOR);
    vs.pf.bright = c (M_BRIGHT) * 2;
    vs.m_form = c (M_FORM) * 2 - 1;
    vs.m_size = c (M_SIZE) * 2 - 1;
    vs.m_dir = c (M_DIRECTION) * 2 - 1;
    vs.m_spin = c (M_SPIN) * 2 - 1;
    vs.m_trails = c (M_TRAILS) * 2 - 1;
    vs.m_warp = c (M_WARP);
    vs.m_kal = (int) std::lround (c (M_KALEIDO) * 12);
    vs.m_pal = (int) std::lround (c (M_PALETTE) * 12);
    vs.m_split = c (M_RGB);
    vs.m_mirror = (int) std::lround (c (M_MIRROR) * 3);
    vs.q_strobe = c (M_STROBE); vs.q_zoom = c (M_ZOOM); vs.q_shake = c (M_SHAKE); vs.q_glitch = c (M_GLITCH);
    vs.q_stutter = c (M_STUTTER); vs.q_echo = c (M_ECHO); vs.q_fade = c (M_FADE);
    sens = c (M_SENS);
}

void Engine::pad (int p, float vel) { vs_pad (&vs, p, vel); }

static void bankName (char* out, size_t n, const jv::ClipData* c)
{
    snprintf (out, n, "%s", c ? c->name.substring (0, 60).toRawUTF8() : "");
}

void Engine::setBank (int b, std::shared_ptr<const ClipData> c)
{
    if (b < 0 || b >= NSLICE) return;
    if (c && c->frames() <= 0) c = nullptr;
    banks[b] = std::move (c);
    char nm[64];
    bankName (nm, sizeof nm, banks[b].get());
    vs_bank (&vs, b, nm, banks[b] ? banks[b]->frames() : 0);
    decoded = -1;
}

std::shared_ptr<const ClipData> Engine::clip() const
{
    if (vs.pclip[0] >= 0 && vs.pclip[0] < NSLICE && banks[vs.pclip[0]]) return banks[vs.pclip[0]];
    for (auto& b : banks) if (b) return b;
    return nullptr;
}

void Engine::setClip (std::shared_ptr<const ClipData> c)
{
    vs_clear_pads (&vs);
    for (auto& b : banks) b = nullptr;
    decoded = -1;
    if (! c || c->frames() <= 0) return;
    setBank (0, c);
    vs_fill (&vs, 0, reinterpret_cast<clip_t*> (const_cast<ClipData*> (banks[0].get())));
}

void Engine::setChop (int mode)
{
    vs.chop = mode & 3;
    int b = vs.pclip[0] >= 0 && vs.pclip[0] < NSLICE && banks[vs.pclip[0]] ? vs.pclip[0] : -1;
    for (int i = 0; b < 0 && i < NSLICE; i++) if (banks[i]) b = i;
    if (b >= 0) vs_fill (&vs, b, reinterpret_cast<clip_t*> (const_cast<ClipData*> (banks[b].get())));
}

void Engine::frame (float dt, viz_in_t in)
{
    auto t0 = std::chrono::steady_clock::now();
    dt = std::clamp (dt, 0.0f, 0.1f);
    vs_tick (&vs, dt);
    in.pad = vs.pad_env;
    in.pad_hit = vs.pad_hits != lastPadHits;
    in.pad_idx = vs.pad_idx;
    in.pad_vel = vs.pad_vel;
    lastPadHits = vs.pad_hits;
    in0 = in;
    clipframe_t cf {};
    int bk = -1;
    int fi = vs_frame (&vs, &bk);
    const ClipData* cd = fi >= 0 && bk >= 0 && bk < NSLICE ? banks[bk].get() : nullptr;
    if (cd)
    {
        if (cd != decodedPtr) decoded = -1;
        if ((fi != decoded || bk != decodedBank) && cd->decode (fi, tmpPx, cw, ch))
        {
            clipRgb.resize ((size_t) (cw * ch * 3));
            for (size_t i = 0; i < tmpPx.size(); i++)
            {
                uint32_t q = tmpPx[i];
                clipRgb[i * 3] = (uint8_t) (q >> 16); clipRgb[i * 3 + 1] = (uint8_t) (q >> 8); clipRgb[i * 3 + 2] = (uint8_t) q;
            }
            decoded = fi; decodedBank = bk; decodedPtr = cd;
        }
        if (decoded >= 0) { cf.rgb = clipRgb.data(); cf.w = cw; cf.h = ch; cf.alpha = 1; }
    }
    preset_t pe;
    perf_t pfe;
    vs_effective (&vs, &pe, &pfe, cf.rgb != nullptr);
    rn_frame (rn, &pe, &pfe, &in, cf.rgb ? &cf : nullptr, dt, out.data(), W);
    for (auto& p : out) p |= 0xff000000u;
    lastMs = std::chrono::duration<float, std::milli> (std::chrono::steady_clock::now() - t0).count();
}
} // namespace jv
