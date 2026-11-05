/* JF VIZ Desktop (JJ DA PLUG): the visual engine. MIT. */
#include "VizEngine.h"
#include "Clip.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace jv
{
static constexpr float PI = 3.14159265358979f, TAU = 6.28318530717959f;

/* ------------------------------------------------------------------ workers */
Workers::Workers (int threads)
{
    for (int i = 0; i < threads; i++) th.emplace_back ([this] { loop(); });
}
Workers::~Workers()
{
    { std::lock_guard<std::mutex> g (mx); quit = true; }
    cv.notify_all();
    for (auto& t : th) t.join();
}
void Workers::loop()
{
    uint64_t seen = 0;
    for (;;)
    {
        const std::function<void (int)>* fn;
        int n;
        {
            std::unique_lock<std::mutex> g (mx);
            cv.wait (g, [&] { return quit || gen != seen; });
            if (quit) return;
            seen = gen;
            fn = job;
            n = jobs;
            busy++;
        }
        for (int i; (i = next.fetch_add (1)) < n;) (*fn) (i);
        {
            std::lock_guard<std::mutex> g (mx);
            if (--busy == 0) done.notify_all();
        }
    }
}
void Workers::run (int n, const std::function<void (int)>& fn)
{
    if (th.empty() || n <= 1) { for (int i = 0; i < n; i++) fn (i); return; }
    {
        std::lock_guard<std::mutex> g (mx);
        job = &fn;
        jobs = n;
        next = 0;
        gen++;
    }
    cv.notify_all();
    for (int i; (i = next.fetch_add (1)) < n;) fn (i);
    std::unique_lock<std::mutex> g (mx);
    done.wait (g, [&] { return busy == 0 && next.load() >= n; });
    job = nullptr;
}

/* ------------------------------------------------------------------ logo */
static std::mutex logoMx;
static std::shared_ptr<const Mask> logoMask;
void setLogoMask (std::shared_ptr<const Mask> m) { std::lock_guard<std::mutex> g (logoMx); logoMask = std::move (m); }
static std::shared_ptr<const Mask> getLogo() { std::lock_guard<std::mutex> g (logoMx); return logoMask; }

/* ------------------------------------------------------------------ palettes */
struct C { float r, g, b; };
static const uint32_t PAL_STOPS[NUM_PALETTES][6] = {
    { 0xff2bd2, 0x7a2bff, 0x00e5ff, 0x2bff88, 0xfff12b, 0xff2b6a },   // NEON
    { 0x200000, 0xb81400, 0xff5a00, 0xffb000, 0xfff2a0, 0xff3000 },   // FIRE
    { 0x0a1a6b, 0x1e64ff, 0x5ad7ff, 0xe8fbff, 0x7ab8ff, 0x2a2aff },   // ICE
    { 0x39ff14, 0xd4ff00, 0x00ffa2, 0xff00d4, 0x8f00ff, 0x00ff3c },   // ACID
    { 0xff3c6e, 0xff8a3d, 0xffd23d, 0xb04dff, 0x4d2bff, 0xff3cae },   // SUNSET
    { 0xff71ce, 0x01cdfe, 0x05ffa1, 0xb967ff, 0xfffb96, 0xff71ce },   // VAPOR
    { 0x6b4a10, 0xd59b2c, 0xffd36e, 0xfff3c4, 0xc58a24, 0x8a6018 },   // GOLD (JF)
    { 0x001a00, 0x00ff41, 0x008f11, 0xb6ffb6, 0x00c832, 0x003b00 },   // MATRIX
    { 0xff0000, 0xffff00, 0x00ff00, 0x00ffff, 0x0000ff, 0xff00ff },   // RAINBOW
    { 0x202020, 0x8a8a8a, 0xffffff, 0xb0b0b0, 0x505050, 0xf0f0f0 },   // MONO
    { 0x3a0000, 0xff0018, 0x8a0010, 0xff5060, 0x200000, 0xd00020 },   // BLOOD
    { 0x002b5c, 0x0083b0, 0x00d4c8, 0x9effe9, 0x0060a0, 0x00ffd0 },   // OCEAN
    { 0xff9ff3, 0xfeca57, 0x48dbfb, 0x1dd1a1, 0xff6b6b, 0x5f27cd },   // CANDY
    { 0xb6ff00, 0x00ff90, 0x2a003b, 0xc800ff, 0xeaff00, 0x00ffd5 } }; // TOXIC
static const C* palTable (int p)
{
    struct T { C c[NUM_PALETTES][256]; T() {
        for (int k = 0; k < NUM_PALETTES; k++)
            for (int i = 0; i < 256; i++)
            {
                float f = i / 256.0f * 6.0f;
                int a = (int) f, b = (a + 1) % 6;
                float u = f - a;
                u = u * u * (3 - 2 * u);
                uint32_t A = PAL_STOPS[k][a], B = PAL_STOPS[k][b];
                auto ch = [&] (int s) { return ((((A >> s) & 255) * (1 - u)) + (((B >> s) & 255) * u)) / 255.0f; };
                C cc { ch (16), ch (8), ch (0) };
                /* a layer colour is never near black (the darkest stops would hide the shape) */
                float mx = std::max (cc.r, std::max (cc.g, cc.b));
                if (mx < 0.6f) { float k2 = mx > 0.01f ? 0.6f / mx : 0.0f; cc = mx > 0.01f ? C { cc.r * k2, cc.g * k2, cc.b * k2 } : C { 0.6f, 0.6f, 0.6f }; }
                c[k][i] = cc;
            }
    } };
    static const T t;
    return t.c[((p % NUM_PALETTES) + NUM_PALETTES) % NUM_PALETTES];
}
static C palColour (int p, float h)
{
    h -= std::floor (h);
    return palTable (p)[(int) (h * 255.999f)];
}

/* ------------------------------------------------------------------ drawing in one band */
static inline uint32_t addRGB (uint32_t p, int r, int g, int b)
{
    r += (int) ((p >> 16) & 255); g += (int) ((p >> 8) & 255); b += (int) (p & 255);
    return 0xff000000u | ((uint32_t) std::min (r, 255) << 16) | ((uint32_t) std::min (g, 255) << 8) | (uint32_t) std::min (b, 255);
}

struct Draw
{
    Engine& e;
    uint32_t* buf;
    int W, H, y0, y1;
    std::vector<uint8_t>& mask;   // coverage, W x (y1 - y0)
    int dx0, dy0, dx1, dy1;       // dirty part of the mask
    float S, cx, cy;              // pixels per unit, centre

    Draw (Engine& en, uint32_t* b, int w, int h, int a, int z, std::vector<uint8_t>& m)
        : e (en), buf (b), W (w), H (h), y0 (a), y1 (z), mask (m)
    {
        if ((int) mask.size() < W * (y1 - y0)) mask.assign ((size_t) (W * (y1 - y0)), 0);
        S = H * 0.5f; cx = W * 0.5f; cy = H * 0.5f;
        dx0 = W; dy0 = y1; dx1 = -1; dy1 = -1;
    }
    float px (float u) const { return cx + u * S; }
    float py (float v) const { return cy - v * S; }
    inline void cover (int x, int y, int a)
    {
        uint8_t& m = mask[(size_t) ((y - y0) * W + x)];
        if (a > m) m = (uint8_t) a;
    }
    void dirty (int a, int b, int c, int d)
    {
        dx0 = std::min (dx0, a); dy0 = std::min (dy0, b); dx1 = std::max (dx1, c); dy1 = std::max (dy1, d);
    }
    /* a line with a bright core (half width w) and a soft glow (g), in pixels */
    void line (float x0, float yA, float x1, float yB, float w, float g)
    {
        float r = w + g;
        int bx0 = std::max (0, (int) std::floor (std::min (x0, x1) - r)), bx1 = std::min (W - 1, (int) std::ceil (std::max (x0, x1) + r));
        int by0 = std::max (y0, (int) std::floor (std::min (yA, yB) - r)), by1 = std::min (y1 - 1, (int) std::ceil (std::max (yA, yB) + r));
        if (bx0 > bx1 || by0 > by1) return;
        float ddx = x1 - x0, ddy = yB - yA, L2 = ddx * ddx + ddy * ddy;
        float inv = L2 > 1e-6f ? 1.0f / L2 : 0.0f, ig = 1.0f / std::max (g, 0.3f), r2 = r * r, w2 = w * w;
        bool steep = std::fabs (ddy) > std::fabs (ddx);
        for (int y = by0; y <= by1; y++)
        {
            int xa = bx0, xb = bx1;
            if (! steep && std::fabs (ddy) > 0.01f && L2 > 1e-6f)
            {   /* only the x range near the line on this row */
                float ty = ((float) y - yA) / ddy, xm = x0 + ddx * ty;
                float span = r * std::sqrt (L2) / std::fabs (ddy) + 1;
                xa = std::max (xa, (int) (xm - span)); xb = std::min (xb, (int) (xm + span));
            }
            else if (steep && L2 > 1e-6f)
            {
                float tt = ((float) y - yA) / ddy, xm = x0 + ddx * tt;
                float span = r * std::sqrt (L2) / std::fabs (ddy) + 1;
                xa = std::max (xa, (int) (xm - span)); xb = std::min (xb, (int) (xm + span));
            }
            for (int x = xa; x <= xb; x++)
            {
                float qx = (float) x - x0, qy = (float) y - yA;
                float tt = std::clamp ((qx * ddx + qy * ddy) * inv, 0.0f, 1.0f);
                float ex = qx - tt * ddx, ey = qy - tt * ddy, d2 = ex * ex + ey * ey;
                if (d2 >= r2) continue;
                int a;
                if (d2 <= w2) a = 255;
                else { float k = 1.0f - (std::sqrt (d2) - w) * ig; a = (int) (k * k * 200.0f); }
                cover (x, y, a);
            }
        }
        dirty (bx0, by0, bx1, by1);
    }
    void poly (const std::vector<float>& pts, bool closed, float w, float g)   // x0 y0 x1 y1 ... in pixels
    {
        size_t n = pts.size() / 2;
        if (n < 2) return;
        for (size_t i = 0; i + 1 < n; i++) line (pts[2 * i], pts[2 * i + 1], pts[2 * i + 2], pts[2 * i + 3], w, g);
        if (closed) line (pts[2 * n - 2], pts[2 * n - 1], pts[0], pts[1], w, g);
    }
    void ring (float x, float y, float R, float w, float g)
    {
        float ro = R + w + g, ri = std::max (0.0f, R - w - g);
        int by0 = std::max (y0, (int) std::floor (y - ro)), by1 = std::min (y1 - 1, (int) std::ceil (y + ro));
        if (by0 > by1) return;
        float ig = 1.0f / std::max (g, 0.3f);
        int mnx = W, mxx = -1;
        for (int yy = by0; yy <= by1; yy++)
        {
            float dy = (float) yy - y, h2 = ro * ro - dy * dy;
            if (h2 <= 0) continue;
            float hx = std::sqrt (h2);
            int xa = std::max (0, (int) (x - hx)), xb = std::min (W - 1, (int) (x + hx) + 1);
            float hi2 = ri * ri - dy * dy;
            int ia = xb + 1, ib = xb;
            if (hi2 > 0) { float hix = std::sqrt (hi2); ia = (int) (x - hix) + 1; ib = (int) (x + hix) - 1; }
            for (int xx = xa; xx <= xb; xx++)
            {
                if (xx >= ia && xx <= ib) { xx = ib; continue; }
                float dx = (float) xx - x, d = std::fabs (std::sqrt (dx * dx + dy * dy) - R);
                int a;
                if (d <= w) a = 255;
                else if (d < w + g) { float k = 1.0f - (d - w) * ig; a = (int) (k * k * 200.0f); }
                else continue;
                cover (xx, yy, a);
            }
            mnx = std::min (mnx, xa); mxx = std::max (mxx, xb);
        }
        if (mxx >= 0) dirty (mnx, by0, mxx, by1);
    }
    void orb (float x, float y, float R, float hard)   // hard 0 (soft glow) .. 1 (solid disc)
    {
        if (R < 0.5f) R = 0.5f;
        int by0 = std::max (y0, (int) std::floor (y - R)), by1 = std::min (y1 - 1, (int) std::ceil (y + R));
        int bx0 = std::max (0, (int) std::floor (x - R)), bx1 = std::min (W - 1, (int) std::ceil (x + R));
        if (by0 > by1 || bx0 > bx1) return;
        float iR = 1.0f / R, edge = 0.55f + hard * 0.4f;
        for (int yy = by0; yy <= by1; yy++)
            for (int xx = bx0; xx <= bx1; xx++)
            {
                float dx = (float) xx - x, dy = (float) yy - y, d = std::sqrt (dx * dx + dy * dy) * iR;
                if (d >= 1) continue;
                float k = d < edge ? 1.0f : 1.0f - (d - edge) / (1.0f - edge);
                if (hard < 0.5f) k *= (1.0f - d) * (1.0f - d) * (1 - hard * 2) + hard * 2;
                cover (xx, yy, (int) (k * 255));
            }
        dirty (bx0, by0, bx1, by1);
    }
    /* the mask onto the picture in one colour, then clear the mask */
    void flush (C c, float inten)
    {
        if (dx1 < dx0 || dy1 < dy0) return;
        int r = (int) (c.r * inten * 256), g = (int) (c.g * inten * 256), b = (int) (c.b * inten * 256);
        r = std::min (r, 512); g = std::min (g, 512); b = std::min (b, 512);
        for (int y = dy0; y <= dy1; y++)
        {
            uint8_t* m = &mask[(size_t) ((y - y0) * W)];
            uint32_t* p = buf + (size_t) y * W;
            for (int x = dx0; x <= dx1; x++)
            {
                int a = m[x];
                if (! a) continue;
                m[x] = 0;
                p[x] = addRGB (p[x], (r * a) >> 8, (g * a) >> 8, (b * a) >> 8);
            }
        }
        dx0 = W; dy0 = y1; dx1 = -1; dy1 = -1;
    }
};

/* ------------------------------------------------------------------ engine */
Engine::Engine (int threads)
{
    if (threads < 0) threads = std::clamp ((int) std::thread::hardware_concurrency() - 1, 0, 7);
    pool = std::make_unique<Workers> (threads);
    for (int i = 0; i < NUM_MACROS; i++) mac[i] = macroDefault (i);
    setSize (640, 400);
    computeEff();
}
Engine::~Engine() = default;

float Engine::rnd()
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (rng >> 8) * (1.0f / 16777216.0f);
}

void Engine::setSize (int w, int h)
{
    w = std::clamp (w, 16, 4096); h = std::clamp (h, 16, 4096);
    if (w == W && h == H) return;
    std::vector<uint32_t> nf ((size_t) (w * h), 0xff000000u);
    if (W > 0 && ! fb.empty())
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) nf[(size_t) (y * w + x)] = fb[(size_t) ((y * H / h) * W + x * W / w)];
    W = w; H = h;
    fb = nf;
    cur.assign (fb.size(), 0xff000000u);
    out = fb;
    polR.clear(); polA.clear();
}

void Engine::clear()
{
    std::fill (fb.begin(), fb.end(), 0xff000000u);
    std::fill (cur.begin(), cur.end(), 0xff000000u);
    std::fill (out.begin(), out.end(), 0xff000000u);
    for (auto& l : ls) { l.parts.clear(); l.stars.clear(); }
}

void Engine::setPreset (const Preset& p)
{
    pre = p;
    for (auto& l : ls) l = LayerState();
    curSlice = -1;
    computeEff();
}

void Engine::setMacros (const float m[NUM_MACROS])
{
    for (int i = 0; i < NUM_MACROS; i++) mac[i] = std::clamp (m[i], 0.0f, 1.0f);
}

void Engine::padPulse (float vel) { padP = std::max (padP, 0.4f + 0.6f * vel); }
void Engine::triggerFx (int fx, float vel)
{
    if (fx < 0 || fx >= NUM_PADS) return;
    fxP[fx] = 0.5f + 0.5f * vel;
    if (fx == 12) hueJump += 1.0f / 3;
    padPulse (vel);
}

void Engine::setClip (std::shared_ptr<const ClipData> c)
{
    clipData = std::move (c);
    clipHead = 0; curSlice = -1; decodedFrame = -1;
}
void Engine::clipJump (int s)
{
    if (! clipData || clipData->slices().empty()) return;
    curSlice = std::clamp (s, 0, (int) clipData->slices().size() - 1);
    clipHead = clipData->slices()[(size_t) curSlice];
}
void Engine::clipNextSlice()
{
    if (! clipData || clipData->slices().empty()) return;
    clipJump ((curSlice + 1) % (int) clipData->slices().size());
}

float Engine::pulse (int src) const
{
    switch (src)
    {
        case SRC_LEVEL: return feat.level;
        case SRC_KICK: return kickP;
        case SRC_SNARE: return snareP;
        case SRC_HATS: return hatP;
        case SRC_BASS: return feat.bass;
        case SRC_MID: return feat.mid;
        case SRC_HIGH: return feat.high;
        case SRC_BEAT: return beatP;
        case SRC_PADS: return padP;
        default: return 0;
    }
}

void Engine::computeEff()
{
    Eff n;
    n.fx = pre.fx;
    for (int i = 0; i < NUM_LAYERS; i++) n.layers[i] = pre.layers[i];
    n.palette = pre.palette;
    n.intensity = mac[M_INTENSITY] * 2;
    n.hueShift = mac[M_COLOR] - 0.5f;
    n.bright = 0.2f + mac[M_BRIGHT] * 1.6f;
    n.formAdd = mac[M_FORM] - 0.5f;
    n.sizeMul = std::pow (2.0f, (mac[M_SIZE] - 0.5f) * 2);
    n.fx.zoom += (mac[M_DIRECTION] - 0.5f) * 1.6f;
    n.spinAdd = (mac[M_SPIN] - 0.5f) * 2;
    n.fx.rot += n.spinAdd * 0.5f;
    n.fx.decay = std::clamp (n.fx.decay + (mac[M_TRAILS] - 0.5f) * 0.3f, 0.4f, 0.995f);
    n.fx.warp = std::clamp (n.fx.warp + (mac[M_WARP] - 0.5f) * 2.0f, 0.0f, 1.5f);
    float k = mac[M_KALEIDO];
    if (k < 0.42f) n.fx.kaleido = 0;
    else if (k > 0.58f) n.fx.kaleido = 2 + (int) std::lround ((k - 0.58f) / 0.42f * 10);
    float pm = mac[M_PALETTE];
    if (std::fabs (pm - 0.5f) > 0.04f) n.palette = pre.palette + (int) std::lround ((pm - 0.5f) * 2 * (NUM_PALETTES - 1));
    n.fx.rgbSplit = std::clamp (n.fx.rgbSplit + (mac[M_RGB] - 0.5f) * 2, 0.0f, 1.0f);
    float mm = mac[M_MIRROR];
    if (mm < 0.4f) n.fx.mirror = 0;
    else if (mm > 0.6f) n.fx.mirror = mm < 0.73f ? 1 : (mm < 0.86f ? 2 : 3);
    n.fx.sens = std::clamp (n.fx.sens + (mac[M_SENS] - 0.5f), 0.0f, 1.0f);
    /* pad FX on top */
    n.flash = fxP[0];
    if (fxP[1] > 0.01f) n.flash = std::max (n.flash, std::fmod ((float) t * 15.0f, 1.0f) < 0.5f ? fxP[1] : 0.0f);
    n.invertNow = (pre.fx.invert && snareP > 0.55f) || fxP[2] > 0.15f;
    n.fx.zoom += fxP[3] * 3.0f;
    n.fx.shake = std::min (1.0f, n.fx.shake + fxP[4]);
    if (fxP[5] > 0.1f && n.fx.kaleido == 0) n.fx.kaleido = 6;
    if (fxP[6] > 0.1f) n.fx.mirror = 3;
    n.fx.rgbSplit = std::min (1.0f, n.fx.rgbSplit + fxP[7]);
    n.fx.pixel = std::min (1.0f, n.fx.pixel + fxP[8] * 0.7f);
    n.blackout = fxP[9];
    if (fxP[10] > 0.05f) n.fx.decay = 0.995f;
    if (fxP[11] > 0.05f) { n.fx.rot = -n.fx.rot * 2 - 0.3f * fxP[11]; n.spinAdd -= 2 * fxP[11]; }
    if (fxP[13] > 0.05f) n.fx.decay = std::max (n.fx.decay, 0.985f);
    n.fx.warp = std::min (1.5f, n.fx.warp + fxP[14] * 1.5f);
    e = n;
}

float Engine::sensitivity() const { return e.fx.sens; }

/* ------------------------------------------------------------------ time */
static void fft512 (const float* in, float* mag)   // magnitude of the first 256 bins
{
    static const int N = 512;
    float re[N], im[N];
    for (int i = 0; i < N; i++)
    {
        float w = 0.5f - 0.5f * std::cos (TAU * i / (N - 1));
        int j = 0;
        for (int b = 0, k = i; b < 9; b++, k >>= 1) j = (j << 1) | (k & 1);
        re[j] = in[i] * w; im[j] = 0;
    }
    for (int len = 2; len <= N; len <<= 1)
    {
        float ang = -TAU / len;
        float wr = std::cos (ang), wi = std::sin (ang);
        for (int i = 0; i < N; i += len)
        {
            float cr = 1, ci = 0;
            for (int k = 0; k < len / 2; k++)
            {
                int a = i + k, b = a + len / 2;
                float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr; im[b] = im[a] - ti;
                re[a] += tr; im[a] += ti;
                float nr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr; cr = nr;
            }
        }
    }
    for (int i = 0; i < N / 2; i++) mag[i] = std::sqrt (re[i] * re[i] + im[i] * im[i]);
}

void Engine::step (float dt, const Features& f)
{
    if (hold) return;
    dt = std::clamp (dt, 0.0f, 0.1f);
    dtLast = dt;
    feat = f;
    float tempo = std::pow (2.0f, (mac[M_TEMPO] - 0.5f) * 3.0f);
    t += dt * tempo;
    float dec = std::exp (-dt / 0.13f), decS = std::exp (-dt / 0.09f);
    kickP *= dec; snareP *= decS; hatP *= std::exp (-dt / 0.06f); beatP *= dec; padP *= std::exp (-dt / 0.16f);
    if (firstStep) { lastKicks = f.kicks; lastSnares = f.snares; lastHats = f.hats; firstStep = false; }
    if (f.kicks != lastKicks) { kickP = 1; beatP = 1; }
    if (f.snares != lastSnares) { snareP = 1; beatP = std::max (beatP, 0.8f); }
    if (f.hats != lastHats) hatP = 1;
    lastKicks = f.kicks; lastSnares = f.snares; lastHats = f.hats;
    for (auto& p : fxP) p *= std::exp (-dt / 0.35f);

    /* spectrum: 64 log bands, auto-levelled */
    float mag[256];
    fft512 (f.wave, mag);
    float mx = 0;
    for (int b = 0; b < 64; b++)
    {
        int lo = (int) (1.5f * std::pow (170.0f, b / 64.0f)), hi = std::max (lo + 1, (int) (1.5f * std::pow (170.0f, (b + 1) / 64.0f)));
        hi = std::min (hi, 256);
        float s = 0;
        for (int k = lo; k < hi; k++) s = std::max (s, mag[k]);
        s *= 1.0f + b * 0.04f;   // tilt: highs are quieter
        mx = std::max (mx, s);
        float v = s / std::max (specMax, 1e-4f);
        v = std::min (1.0f, v);
        spec[b] = v > spec[b] ? v : spec[b] * std::exp (-dt / 0.12f) + v * (1 - std::exp (-dt / 0.12f));
    }
    specMax = std::max (mx, specMax * std::exp (-dt / 3.0f));
    specMax = std::max (specMax, 0.02f);

    computeEff();
    stepLayers (dt * tempo);
    stepClip (dt * tempo);

    kAngle += e.fx.kaleidoSpin * dt * tempo * 0.6;
    float sh = e.fx.shake * (0.3f + kickP);
    shakeX = (rnd() - 0.5f) * sh * H * 0.05f;
    shakeY = (rnd() - 0.5f) * sh * H * 0.05f;
}

void Engine::stepLayers (float dt)
{
    for (int i = 0; i < NUM_LAYERS; i++)
    {
        const Layer& L = e.layers[i];
        LayerState& s = ls[i];
        if (L.shape == SH_OFF) continue;
        float v = std::clamp (pulse (L.src) * L.amt * e.intensity, 0.0f, 1.5f);
        s.last = s.react;
        s.react = v;
        float spin = L.spin + e.spinAdd * 0.5f;
        s.angle += spin * TAU * 0.25 * dt + ((L.targets & TG_SPIN) ? v * spin * 0.08 + v * 0.02 : 0.0);
        s.hue += L.hueSpeed * dt * 0.25;
        s.phase += dt * (0.25 + 0.4 * L.form) * (1 + ((L.targets & TG_SIZE) ? v : 0.0f));
        s.wob += dt;
        /* hits of the layer's source (for bursts) */
        uint32_t hits = L.src == SRC_KICK ? feat.kicks : L.src == SRC_SNARE ? feat.snares : L.src == SRC_HATS ? feat.hats
                      : L.src == SRC_BEAT ? feat.kicks + feat.snares : 0;
        bool burst = (L.src == SRC_PADS) ? (padP > 0.95f) : (hits != s.seenHits);
        s.seenHits = hits;
        if (L.shape == SH_PARTICLES)
        {
            int cnt = std::clamp (L.count, 1, 64);
            float emit = burst ? cnt * 4.0f : 0.0f;
            if (L.src == SRC_LEVEL || L.src == SRC_BASS || L.src == SRC_MID || L.src == SRC_HIGH || L.src == SRC_NONE)
                emit += (L.src == SRC_NONE ? 0.5f : v) * cnt * 30 * dt;
            int n = (int) emit + (rnd() < emit - (int) emit ? 1 : 0);
            float sp = 0.4f + L.form * 1.6f;
            for (int k = 0; k < n && s.parts.size() < 900; k++)
            {
                float a = rnd() * TAU, vel = sp * (0.3f + rnd()) * (1 + v);
                s.parts.push_back ({ L.x * W / (float) H, L.y, std::cos (a) * vel, std::sin (a) * vel, 1.0f, rnd() * 0.25f, 0.5f + rnd() });
            }
            float life = 0.6f + L.size * 2.5f;
            for (auto& p : s.parts)
            {
                p.x += p.vx * dt; p.y += p.vy * dt;
                p.vy -= 0.15f * dt * (L.thick - 0.5f) * 4;   // thick > 0.5: they fall
                p.vx *= std::exp (-dt * 0.6f); p.vy *= std::exp (-dt * 0.6f);
                p.life -= dt / life;
            }
            s.parts.erase (std::remove_if (s.parts.begin(), s.parts.end(), [] (const Particle& p) { return p.life <= 0; }), s.parts.end());
        }
        else if (L.shape == SH_STARFIELD)
        {
            size_t n = (size_t) std::clamp (L.count * 10, 20, 640);
            while (s.stars.size() < n) s.stars.push_back ({ (rnd() - 0.5f) * 4, (rnd() - 0.5f) * 4, 0.1f + rnd() * 2.9f });
            s.stars.resize (n);
            float speed = (0.3f + L.form * 2.0f) * (1 + (((L.targets & TG_SIZE) || (L.targets & TG_COUNT)) ? v * 3 : v));
            for (auto& st : s.stars)
            {
                st.z -= speed * dt;
                if (st.z < 0.05f) { st.x = (rnd() - 0.5f) * 4; st.y = (rnd() - 0.5f) * 4; st.z = 3.0f; }
            }
        }
    }
}

void Engine::stepClip (float dt)
{
    if (! clipData || clipData->frames() <= 0) return;
    int n = clipData->frames();
    clipHead += dt * clipData->fps();
    if (curSlice >= 0 && curSlice < (int) clipData->slices().size())
    {
        int a = clipData->slices()[(size_t) curSlice];
        int b = curSlice + 1 < (int) clipData->slices().size() ? clipData->slices()[(size_t) curSlice + 1] : n;
        if (b <= a) b = a + 1;
        if (clipHead >= b) clipHead = a + std::fmod (clipHead - a, (double) (b - a));
    }
    else if (clipHead >= n) clipHead = std::fmod (clipHead, (double) n);
    int fr = std::clamp ((int) clipHead, 0, n - 1);
    if (fr != decodedFrame)
    {
        bool used = false;
        for (auto& L : e.layers) used |= L.shape == SH_CLIP;
        if (used && clipData->decode (fr, clipPx, clipW, clipH)) decodedFrame = fr;
    }
}

/* ------------------------------------------------------------------ render */
static inline uint32_t lerpPx (uint32_t a, uint32_t b, uint32_t f)   // f 0..256
{
    uint32_t rb = (((a & 0xff00ffu) * (256 - f) + (b & 0xff00ffu) * f) >> 8) & 0xff00ffu;
    uint32_t g = ((((a >> 8) & 0xff00ffu) * (256 - f) + ((b >> 8) & 0xff00ffu) * f)) & 0xff00ff00u;
    return rb | g;
}
static inline uint32_t scalePx (uint32_t a, uint32_t f)   // f 0..256
{
    uint32_t rb = (((a & 0xff00ffu) * f) >> 8) & 0xff00ffu;
    uint32_t g = (((a >> 8) & 0xff00ffu) * f) & 0xff00ff00u;
    return 0xff000000u | rb | (g & 0x0000ff00u);
}

void Engine::render()
{
    auto t0 = std::chrono::steady_clock::now();
    if (! hold)
    {
        float decay = std::pow (e.fx.decay, dtLast * 60.0f);
        int bands = std::max (1, std::min (H / 8, pool->size() * 3));
        pool->run (bands, [&] (int b) {
            int a = H * b / bands, z = H * (b + 1) / bands;
            warpBand (a, z, decay);
            for (int i = 0; i < NUM_LAYERS; i++) if (e.layers[i].shape != SH_OFF) drawLayer (i, a, z);
        });
        if (e.fx.kaleido > 0 && polR.size() != (size_t) (W * H)) buildPolar();
        pool->run (bands, [&] (int b) { postBand (H * b / bands, H * (b + 1) / bands); });
        std::swap (fb, cur);   // this frame (before the post effects) feeds the next
    }
    lastMs = std::chrono::duration<float, std::milli> (std::chrono::steady_clock::now() - t0).count();
}

void Engine::warpBand (int y0, int y1, float decay)
{
    /* where every pixel comes from: computed on a grid of 8 x 8 pixel cells, interpolated in between */
    const int G = 8;
    const int gw = W / G + 2;
    const float S = H * 0.5f, cx = W * 0.5f, cy = H * 0.5f, k60 = dtLast * 60.0f;
    const Fx& fx = e.fx;
    float zoom = 1.0f - (fx.zoom * 0.018f + fx.beatZoom * kickP * 0.05f) * k60;
    float rot = fx.rot * 0.02f * k60, sw = fx.swirl * 0.06f * k60, wp = fx.warp * 0.010f * k60;
    float tt = (float) t * (0.5f + fx.warpSpeed * 2.5f);
    float ddx = -fx.dx * 0.008f * k60 * S, ddy = fx.dy * 0.008f * k60 * S;
    uint32_t dec = (uint32_t) std::clamp ((int) (decay * 256.0f), 0, 256);
    int gy0 = y0 / G, gy1 = (y1 - 1) / G + 1;
    std::vector<int> gx ((size_t) (gw * (gy1 - gy0 + 1))), gyv (gx.size());
    for (int j = gy0; j <= gy1; j++)
        for (int i = 0; i < gw; i++)
        {
            float u = (i * G - cx) / S, v = (j * G - cy) / S;
            float r = std::sqrt (u * u + v * v);
            float a = rot + sw * std::max (0.0f, 1.0f - r * 0.7f);
            float ca = std::cos (a), sa = std::sin (a);
            float su = (u * ca - v * sa) * zoom, sv = (u * sa + v * ca) * zoom;
            su += wp * (std::sin (v * 3.1f + tt * 1.3f) + 0.5f * std::sin (v * 7.3f - tt * 2.1f + u * 2.0f));
            sv += wp * (std::cos (u * 2.7f + tt * 1.1f) + 0.5f * std::cos (u * 6.1f + tt * 1.7f - v * 2.0f));
            size_t k = (size_t) ((j - gy0) * gw + i);
            gx[k] = (int) ((cx + su * S + ddx) * 65536.0f);
            gyv[k] = (int) ((cy + sv * S + ddy) * 65536.0f);
        }
    const uint32_t* src = fb.data();
    for (int y = y0; y < y1; y++)
    {
        int j = y / G - gy0, fyv = ((y % G) << 8) / G;
        uint32_t* o = cur.data() + (size_t) y * W;
        for (int i = 0; i * G < W; i++)
        {
            size_t k = (size_t) (j * gw + i);
            int ax = gx[k] + (int) (((int64_t) (gx[k + gw] - gx[k]) * fyv) >> 8);
            int ay = gyv[k] + (int) (((int64_t) (gyv[k + gw] - gyv[k]) * fyv) >> 8);
            int bx = gx[k + 1] + (int) (((int64_t) (gx[k + 1 + gw] - gx[k + 1]) * fyv) >> 8);
            int by = gyv[k + 1] + (int) (((int64_t) (gyv[k + 1 + gw] - gyv[k + 1]) * fyv) >> 8);
            int stx = (bx - ax) / G, sty = (by - ay) / G;
            int sx = ax, sy = ay;
            int xe = std::min (W, (i + 1) * G);
            for (int x = i * G; x < xe; x++, sx += stx, sy += sty)
            {
                int ix = sx >> 16, iy = sy >> 16;
                if (ix < 0 || iy < 0 || ix >= W - 1 || iy >= H - 1) { o[x] = 0xff000000u; continue; }
                uint32_t fxw = (uint32_t) ((sx >> 8) & 255), fyw = (uint32_t) ((sy >> 8) & 255);
                const uint32_t* p = src + (size_t) iy * W + ix;
                uint32_t top = lerpPx (p[0], p[1], fxw), bot = lerpPx (p[W], p[W + 1], fxw);
                o[x] = scalePx (lerpPx (top, bot, fyw), dec);
            }
        }
    }
}

void Engine::buildPolar()
{
    polR.assign ((size_t) (W * H), 0); polA.assign ((size_t) (W * H), 0);
    float cx = W * 0.5f, cy = H * 0.5f;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            float dx = x - cx, dy = y - cy;
            polR[(size_t) (y * W + x)] = std::sqrt (dx * dx + dy * dy);
            polA[(size_t) (y * W + x)] = std::atan2 (dy, dx);
        }
}

void Engine::postBand (int y0, int y1)
{
    const Fx& fx = e.fx;
    const bool remap = fx.kaleido > 0 || fx.mirror || fx.pixel > 0.01f || std::fabs (shakeX) + std::fabs (shakeY) > 0.5 || fx.rgbSplit > 0.01f;
    float bright = e.bright * (1.0f + fx.punch * kickP * 0.6f) * (1.0f - e.blackout);
    if (black) bright = 0;
    int gain = (int) (bright * 256);
    int flash = (int) (std::min (1.0f, fx.strobe * beatP * 0.8f + e.flash) * 255);
    bool inv = e.invertNow;
    int scan = (int) (fx.scan * 150);
    int block = 1 + (int) (fx.pixel * fx.pixel * 24);
    int rgbOff = (int) (fx.rgbSplit * H * 0.025f * (0.4f + beatP));
    int seg = fx.kaleido;
    float segA = seg > 0 ? TAU / seg : 1, ka = (float) kAngle;
    int shx = (int) shakeX, shy = (int) shakeY;
    const uint32_t* src = cur.data();
    for (int y = y0; y < y1; y++)
    {
        uint32_t* o = out.data() + (size_t) y * W;
        for (int x = 0; x < W; x++)
        {
            uint32_t c;
            if (! remap) c = src[(size_t) y * W + x];
            else
            {
                int sx = x, sy = y;
                if (block > 1) { sx = (sx / block) * block + block / 2; sy = (sy / block) * block + block / 2; }
                if (fx.mirror & 1) { if (sx >= W / 2) sx = W - 1 - sx; }
                if (fx.mirror & 2) { if (sy >= H / 2) sy = H - 1 - sy; }
                if (seg > 0)
                {
                    size_t pi = (size_t) (std::clamp (sy, 0, H - 1) * W + std::clamp (sx, 0, W - 1));
                    float a = polA[pi] - ka, r = polR[pi];
                    a = std::fmod (a, segA);
                    if (a < 0) a += segA;
                    if (a > segA * 0.5f) a = segA - a;
                    a += ka - PI * 0.5f - segA * 0.25f;   /* the wedge that is mirrored sits around the top */
                    sx = (int) (W * 0.5f + std::cos (a) * r);
                    sy = (int) (H * 0.5f + std::sin (a) * r);
                }
                sx += shx; sy += shy;
                auto at = [&] (int xx, int yy) -> uint32_t {
                    if (xx < 0 || yy < 0 || xx >= W || yy >= H) return 0xff000000u;
                    return src[(size_t) yy * W + xx];
                };
                if (rgbOff > 0)
                    c = 0xff000000u | (at (sx + rgbOff, sy) & 0xff0000u) | (at (sx, sy) & 0x00ff00u) | (at (sx - rgbOff, sy) & 0x0000ffu);
                else c = at (sx, sy);
            }
            int r = (int) ((c >> 16) & 255), g = (int) ((c >> 8) & 255), b = (int) (c & 255);
            r = (r * gain) >> 8; g = (g * gain) >> 8; b = (b * gain) >> 8;
            if (flash) { r += (flash * (255 - std::min (r, 255))) >> 8; g += (flash * (255 - std::min (g, 255))) >> 8; b += (flash * (255 - std::min (b, 255))) >> 8; }
            r = std::min (r, 255); g = std::min (g, 255); b = std::min (b, 255);
            if (inv) { r = 255 - r; g = 255 - g; b = 255 - b; }
            if (scan && (y % 3) == 0) { r = r * (256 - scan) >> 8; g = g * (256 - scan) >> 8; b = b * (256 - scan) >> 8; }
            o[x] = black ? 0xff000000u : 0xff000000u | ((uint32_t) r << 16) | ((uint32_t) g << 8) | (uint32_t) b;
        }
    }
}

/* ------------------------------------------------------------------ layers */
void Engine::drawLayer (int li, int y0, int y1)
{
    static thread_local std::vector<uint8_t> mask;
    Draw d (*this, cur.data(), W, H, y0, y1, mask);
    const Layer& L = e.layers[li];
    const LayerState& s = ls[li];
    const float v = s.react;
    const float aspect = (float) W / H;
    float size = L.size * e.sizeMul * (1.0f + ((L.targets & TG_SIZE) ? v * 0.6f : 0.0f));
    float form = std::clamp (L.form + e.formAdd, 0.0f, 1.0f);
    float inten = L.bright * ((L.targets & TG_GLOW) ? 0.45f + 1.1f * v : 1.0f);
    float hue = L.hue + (float) s.hue + e.hueShift + hueJump + ((L.targets & TG_COLOR) ? v * 0.35f : 0.0f);
    int count = std::clamp (L.count + ((L.targets & TG_COUNT) ? (int) (v * L.count) : 0), 1, 96);
    float w = std::max (0.7f, L.thick * H * 0.007f), g = w * 1.5f + H * 0.006f;
    float bx = L.x * aspect, by = L.y;
    if (L.targets & TG_POS)
    {
        bx += std::sin ((float) s.wob * 2.3f) * v * 0.25f;
        by += std::cos ((float) s.wob * 1.7f) * v * 0.25f;
    }
    int sym = std::clamp (L.sym, 1, 8);
    const int pal = e.palette;
    std::vector<float> pts;
    pts.reserve (1100);

    for (int k = 0; k < sym; k++)
    {
        float sa = TAU * k / sym;
        float cx = bx * std::cos (sa) - by * std::sin (sa), cy = bx * std::sin (sa) + by * std::cos (sa);
        float A = (float) s.angle + sa;
        float hk = hue + (sym > 1 ? k * 0.08f : 0.0f);
        C col = palColour (pal, hk);
        float X = d.px (cx), Y = d.py (cy), R = size * d.S;
        auto polyN = [&] (float x, float y, float r, int n, float a, float inner) {
            pts.clear();
            int m = inner > 0 ? n * 2 : n;
            for (int q = 0; q < m; q++)
            {
                float rr = (inner > 0 && (q & 1)) ? r * inner : r;
                float an = a + TAU * q / m;
                pts.push_back (x + std::cos (an) * rr); pts.push_back (y + std::sin (an) * rr);
            }
            d.poly (pts, true, w, g);
        };
        switch (L.shape)
        {
            case SH_RING:
                for (int q = 0; q < std::min (count, 12); q++) d.ring (X, Y, R * (q + 1) / std::min (count, 12), w, g);
                d.flush (col, inten);
                break;
            case SH_ORB:
                d.orb (X, Y, R, form);
                d.flush (col, inten);
                break;
            case SH_POLYGON:
            {
                int n = 3 + (int) (form * 5.99f);
                for (int q = 0; q < std::min (count, 12); q++) polyN (X, Y, R * (1.0f - q * 0.8f / std::min (count, 12)), n, A + q * 0.15f, 0);
                d.flush (col, inten);
                break;
            }
            case SH_STAR:
            {
                int n = 4 + (int) (form * 6.99f);
                for (int q = 0; q < std::min (count, 8); q++) polyN (X, Y, R * (1.0f - q * 0.12f), n, A - q * 0.2f, 0.42f);
                d.flush (col, inten);
                break;
            }
            case SH_TUNNEL:
            {
                int n = form < 0.15f ? 0 : 3 + (int) ((form - 0.15f) / 0.85f * 5.99f);
                int rings = std::clamp (count, 3, 40);
                for (int q = 0; q < rings; q++)
                {
                    float f = (float) std::fmod (q / (float) rings + s.phase * 0.5, 1.0);
                    float rr = R * 2.6f * f * f;
                    if (rr < 1) continue;
                    float fade = std::min (1.0f, f * 3.0f);
                    if (n == 0) d.ring (X, Y, rr, w * (0.4f + f), g);
                    else polyN (X, Y, rr, n, A + f * 2.0f, 0);
                    d.flush (palColour (pal, hk + f * 0.5f), inten * fade);
                }
                break;
            }
            case SH_SPIRAL:
            {
                int arms = std::clamp (count, 1, 8);
                float twist = 2 + form * 18;
                for (int q = 0; q < arms; q++)
                {
                    pts.clear();
                    for (int p = 0; p <= 160; p++)
                    {
                        float f = p / 160.0f, an = A + TAU * q / arms + f * twist;
                        pts.push_back (X + std::cos (an) * R * f * 1.6f); pts.push_back (Y + std::sin (an) * R * f * 1.6f);
                    }
                    d.poly (pts, false, w, g);
                }
                d.flush (col, inten);
                break;
            }
            case SH_WAVE:
            {
                int lines = std::clamp (count, 1, 8);
                for (int q = 0; q < lines; q++)
                {
                    pts.clear();
                    float off = (q - (lines - 1) * 0.5f) * 0.18f;
                    float ca = std::cos (A), sn = std::sin (A);
                    for (int p = 0; p < 256; p++)
                    {
                        float u = (p / 255.0f - 0.5f) * 2 * aspect * (0.6f + form * 0.6f);
                        float vv = feat.wave[p * 2] * size * 2.2f + off;
                        float rx = u * ca - vv * sn, ry = u * sn + vv * ca;
                        pts.push_back (d.px (cx + rx)); pts.push_back (d.py (cy + ry));
                    }
                    d.poly (pts, false, w, g);
                    d.flush (palColour (pal, hk + q * 0.1f), inten);
                }
                break;
            }
            case SH_CIRCLEWAVE:
            {
                pts.clear();
                for (int p = 0; p < 256; p++)
                {
                    float an = A + TAU * p / 256;
                    float rr = R * (1.0f + feat.wave[p * 2] * (0.3f + form * 1.2f));
                    pts.push_back (X + std::cos (an) * rr); pts.push_back (Y + std::sin (an) * rr);
                }
                d.poly (pts, true, w, g);
                d.flush (col, inten);
                break;
            }
            case SH_BARS:
            {
                int n = std::clamp (count * 2, 8, 64);
                bool mid = form > 0.5f;
                float span = 2 * aspect * 0.9f, bw = span / n;
                for (int q = 0; q < n; q++)
                {
                    float sv = spec[q * 64 / n];
                    float hgt = sv * size * 2.5f;
                    float u = cx - span * 0.5f + bw * (q + 0.5f);
                    float base = mid ? cy : cy - 0.9f;
                    float x0 = d.px (u);
                    float wpx = std::max (1.0f, bw * d.S * 0.32f);
                    if (mid) d.line (x0, d.py (base - hgt * 0.5f), x0, d.py (base + hgt * 0.5f), wpx, g * 0.6f);
                    else d.line (x0, d.py (base), x0, d.py (base + hgt), wpx, g * 0.6f);
                    d.flush (palColour (pal, hk + q / (float) n * 0.5f), inten * (0.5f + sv));
                }
                break;
            }
            case SH_RADIALBARS:
            {
                int n = std::clamp (count * 2, 8, 96);
                for (int q = 0; q < n; q++)
                {
                    float sv = spec[q * 64 / n];
                    float an = A + TAU * q / n, r0 = R * 0.6f, r1 = r0 + R * (0.1f + sv * 1.3f);
                    d.line (X + std::cos (an) * r0, Y + std::sin (an) * r0, X + std::cos (an) * r1, Y + std::sin (an) * r1, w * 1.2f, g * 0.7f);
                }
                d.flush (col, inten);
                break;
            }
            case SH_PARTICLES:
                if (k > 0) break;   // particles live in screen space
                for (auto& p : s.parts)
                {
                    float rr = std::max (1.0f, (0.004f + L.thick * 0.012f) * H * p.size * (0.5f + p.life));
                    d.orb (d.px (p.x), d.py (p.y), rr * 2.0f, 0.2f);
                    d.flush (palColour (pal, hk + p.hue), inten * std::min (1.0f, p.life * 1.6f));
                }
                break;
            case SH_STARFIELD:
                if (k > 0) break;
                for (auto& st : s.stars)
                {
                    float iz = 1.0f / st.z;
                    float sx = d.px (bx + st.x * iz * 0.5f), sy = d.py (by + st.y * iz * 0.5f);
                    float iz2 = 1.0f / (st.z + 0.06f + v * 0.08f);
                    float tx = d.px (bx + st.x * iz2 * 0.5f), ty = d.py (by + st.y * iz2 * 0.5f);
                    float bri = std::min (1.0f, (3.0f - st.z) * 0.5f);
                    d.line (tx, ty, sx, sy, std::max (0.6f, w * 0.5f * iz), g * 0.3f);
                    d.flush (palColour (pal, hk + st.x * 0.05f), inten * bri);
                }
                break;
            case SH_LASERS:
            {
                int n = std::clamp (count, 1, 24);
                for (int q = 0; q < n; q++)
                {
                    float an = A + TAU * q / n + std::sin ((float) s.wob * (0.5f + form) + q) * form;
                    float len = (1.5f + size * 3) * d.S;
                    d.line (X, Y, X + std::cos (an) * len, Y + std::sin (an) * len, w * 0.8f, g * 1.2f);
                    d.flush (palColour (pal, hk + q / (float) n * 0.3f), inten);
                }
                break;
            }
            case SH_GRID:
            {
                if (k > 0) break;
                float hor = d.py (by + 0.0f);
                int lines = std::clamp (count, 4, 30);
                float scroll = (float) std::fmod (s.phase * (1 + form * 3), 1.0);
                for (int q = 0; q < lines; q++)
                {
                    float f = (q + scroll) / lines;
                    float yy = hor + (H - hor) * f * f;
                    if (yy > H) continue;
                    d.line (0, yy, (float) W, yy, w * (0.4f + f), g * 0.5f);
                }
                int vl = lines + 4;
                for (int q = -vl; q <= vl; q++)
                {
                    float xb = d.cx + q * (W / (float) vl) * 1.6f;
                    d.line (d.cx + (xb - d.cx) * 0.02f, hor, xb, (float) H, w * 0.6f, g * 0.5f);
                }
                d.flush (col, inten);
                break;
            }
            case SH_CUBE:
            {
                static const float V[8][3] = { {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1} };
                static const int E[12][2] = { {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7} };
                int cubes = std::clamp (count, 1, 4);
                for (int c2 = 0; c2 < cubes; c2++)
                {
                    float a1 = A + c2 * 0.4f, a2 = A * 0.7f + (float) s.wob * 0.2f * form + c2;
                    float P[8][2];
                    float sc = R * 0.55f * (1.0f - c2 * 0.2f);
                    for (int q = 0; q < 8; q++)
                    {
                        float x = V[q][0], y = V[q][1], z = V[q][2];
                        float x2 = x * std::cos (a1) - z * std::sin (a1), z2 = x * std::sin (a1) + z * std::cos (a1);
                        float y2 = y * std::cos (a2) - z2 * std::sin (a2), z3 = y * std::sin (a2) + z2 * std::cos (a2);
                        float pz = 1.0f / (3.2f + z3);
                        P[q][0] = X + x2 * sc * pz * 3.2f; P[q][1] = Y + y2 * sc * pz * 3.2f;
                    }
                    for (auto& ed : E) d.line (P[ed[0]][0], P[ed[0]][1], P[ed[1]][0], P[ed[1]][1], w, g);
                    d.flush (palColour (pal, hk + c2 * 0.15f), inten);
                }
                break;
            }
            case SH_BLOBS:
            {
                int n = std::clamp (count, 1, 16);
                for (int q = 0; q < n; q++)
                {
                    float ph = (float) s.phase * (0.7f + q * 0.13f) + q * 1.7f;
                    float ox = std::sin (ph * 1.3f + q) * R * 1.2f, oy = std::cos (ph * 0.9f + q * 2.1f) * R * 0.9f;
                    float rr = R * (0.18f + L.thick * 0.4f) * (1 + v * 0.5f);
                    d.orb (X + ox, Y + oy, rr, form * 0.6f);
                    d.flush (palColour (pal, hk + q * 0.07f), inten * 0.8f);
                }
                break;
            }
            case SH_FLOWER:
            {
                int petals = std::clamp (count, 2, 16);
                pts.clear();
                for (int p = 0; p <= 400; p++)
                {
                    float th = TAU * p / 400;
                    float rr = R * (0.35f + 0.65f * std::fabs (std::cos (petals * 0.5f * th))) * (1 + form * 0.3f * std::sin (th * 3 + (float) s.phase));
                    pts.push_back (X + std::cos (th + A) * rr); pts.push_back (Y + std::sin (th + A) * rr);
                }
                d.poly (pts, true, w, g);
                d.flush (col, inten);
                break;
            }
            case SH_LISSAJOUS:
            {
                int a = 1 + count % 7, b = 2 + (int) (form * 5);
                pts.clear();
                for (int p = 0; p <= 500; p++)
                {
                    float th = TAU * p / 500;
                    pts.push_back (X + std::sin (a * th + A) * R * 1.3f); pts.push_back (Y + std::sin (b * th) * R);
                }
                d.poly (pts, true, w, g);
                d.flush (col, inten);
                break;
            }
            case SH_RAYS:
            {
                int n = std::clamp (count, 2, 32);
                for (int q = 0; q < n; q++)
                {
                    float an = A + TAU * q / n, len = (0.8f + size * 3) * d.S;
                    d.line (X, Y, X + std::cos (an) * len, Y + std::sin (an) * len, w * (2 + form * 6), g * 3);
                }
                d.flush (col, inten * 0.6f);
                break;
            }
            case SH_DOTS:
            {
                if (k > 0) break;
                int n = std::clamp (count, 4, 40), m = std::max (2, n * H / W);
                float stepx = W / (float) n, stepy = H / (float) m;
                for (int yy = 0; yy < m; yy++)
                {
                    float cyy = (yy + 0.5f) * stepy;
                    if (cyy + stepy < y0 || cyy - stepy > y1) continue;
                    for (int xx = 0; xx < n; xx++)
                    {
                        int bnd = (std::abs (xx - n / 2) * 2 * 63) / n;
                        float sv = spec[std::clamp (bnd, 0, 63)];
                        float level = (m - yy) / (float) m;   // 1 at the bottom row
                        if (form > 0.5f) level = 1.0f - std::fabs ((yy + 0.5f) / m - 0.5f) * 2;   // from the middle
                        float lit = level <= sv * 1.05f ? 1.0f : 0.07f;
                        d.orb ((xx + 0.5f) * stepx, cyy, std::min (stepx, stepy) * 0.42f, 0.7f);
                        d.flush (palColour (pal, hk + (1 - level) * 0.35f), inten * lit);
                    }
                }
                break;
            }
            case SH_LOGO:
            {
                auto lg = getLogo();
                if (! lg || lg->w == 0) break;
                float hpx = R * 2, wpx = hpx * lg->w / lg->h;
                float ca = std::cos (A * 0.3f), sn = std::sin (A * 0.3f);
                float rad = std::sqrt (hpx * hpx + wpx * wpx) * 0.5f;
                int ya = std::max (y0, (int) (Y - rad)), yb = std::min (y1 - 1, (int) (Y + rad));
                int xa = std::max (0, (int) (X - rad)), xb = std::min (W - 1, (int) (X + rad));
                float sx = lg->w / wpx, sy = lg->h / hpx;
                C c2 = palColour (pal, hk);
                float li = std::clamp (inten * 1.4f, 0.95f, 1.6f);   /* the logo always shows clearly; the beat makes it shine */
                int r = (int) (c2.r * li * 255), gg = (int) (c2.g * li * 255), b = (int) (c2.b * li * 255);
                for (int yy = ya; yy <= yb; yy++)
                    for (int xx = xa; xx <= xb; xx++)
                    {
                        float dx = xx - X, dy = yy - Y;
                        float u = (dx * ca + dy * sn) * sx + lg->w * 0.5f, vv = (-dx * sn + dy * ca) * sy + lg->h * 0.5f;
                        int iu = (int) u, iv = (int) vv;
                        if (iu < 0 || iv < 0 || iu >= lg->w || iv >= lg->h) continue;
                        int a = lg->a[(size_t) (iv * lg->w + iu)];
                        if (! a) continue;
                        uint32_t& p = cur[(size_t) (yy * W + xx)];   /* max, not add: the trails must not burn the gold to white */
                        int nr = std::min (255, r * a >> 8), ng = std::min (255, gg * a >> 8), nb = std::min (255, b * a >> 8);
                        p = 0xff000000u | ((uint32_t) std::max (nr, (int) ((p >> 16) & 255)) << 16) | ((uint32_t) std::max (ng, (int) ((p >> 8) & 255)) << 8) | (uint32_t) std::max (nb, (int) (p & 255));
                    }
                break;
            }
            case SH_CLIP:
            {
                if (k > 0 || clipPx.empty() || clipW <= 0) break;
                /* fills the screen height * size, keeps the clip's shape; mix = bright, form = add (0) .. cover (1) */
                float hpx = H * std::min (2.0f, size * 2.5f), wpx = hpx * clipW / clipH;
                float x0 = X - wpx * 0.5f, yA = Y - hpx * 0.5f;
                int ya = std::max (y0, (int) yA), yb = std::min (y1 - 1, (int) (yA + hpx));
                int xa = std::max (0, (int) x0), xb = std::min (W - 1, (int) (x0 + wpx));
                int mix = (int) (std::min (1.0f, inten) * 256);
                bool cover = form > 0.5f;
                float su = clipW / wpx, sv = clipH / hpx;
                for (int yy = ya; yy <= yb; yy++)
                {
                    int iv = std::clamp ((int) ((yy - yA) * sv), 0, clipH - 1);
                    const uint32_t* row = clipPx.data() + (size_t) iv * clipW;
                    uint32_t* o = cur.data() + (size_t) yy * W;
                    for (int xx = xa; xx <= xb; xx++)
                    {
                        uint32_t c = row[std::clamp ((int) ((xx - x0) * su), 0, clipW - 1)];
                        if (cover) o[xx] = 0xff000000u | lerpPx (o[xx], c, (uint32_t) mix);
                        else { uint32_t s2 = scalePx (c, (uint32_t) mix); o[xx] = addRGB (o[xx], (int) ((s2 >> 16) & 255), (int) ((s2 >> 8) & 255), (int) (s2 & 255)); }
                    }
                }
                break;
            }
            case SH_PLASMA:
            {
                if (k > 0) break;
                float tt = (float) s.phase * 2;
                float sc = (2 + form * 8) / H;
                int mix = (int) (std::min (1.0f, inten * 0.5f) * 256);
                const C* tb = palTable (pal);
                /* computed on 2 x 2 pixel blocks (it is soft anyway) */
                for (int yy = y0 & ~1; yy < y1; yy += 2)
                {
                    float fy = yy * sc;
                    for (int xx = 0; xx < W; xx += 2)
                    {
                        float fx = xx * sc;
                        float val = std::sin (fx + tt) + std::sin (fy * 1.3f - tt * 0.7f) + std::sin ((fx + fy) * 0.7f + tt * 1.3f)
                                  + std::sin (std::sqrt (fx * fx + fy * fy) * 0.8f - tt);
                        float hh = val * 0.125f + 0.5f + hk;
                        hh -= std::floor (hh);
                        const C& c2 = tb[(int) (hh * 255.99f)];
                        uint32_t pc = 0xff000000u | ((uint32_t) (c2.r * 255) << 16) | ((uint32_t) (c2.g * 255) << 8) | (uint32_t) (c2.b * 255);
                        for (int dy = 0; dy < 2; dy++)
                        {
                            int ry = yy + dy;
                            if (ry < y0 || ry >= y1) continue;
                            uint32_t* o = cur.data() + (size_t) ry * W;
                            o[xx] = 0xff000000u | lerpPx (o[xx], pc, (uint32_t) mix);
                            if (xx + 1 < W) o[xx + 1] = 0xff000000u | lerpPx (o[xx + 1], pc, (uint32_t) mix);
                        }
                    }
                }
                break;
            }
            default: break;
        }
    }
}
} // namespace jv
