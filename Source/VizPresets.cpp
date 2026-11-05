/* JF VIZ Desktop (JJ DA PLUG): the factory presets (INIT + 66 in 9 categories). MIT. */
#include "VizTypes.h"

namespace jv
{
namespace
{
struct LB   // layer builder
{
    Layer l;
    LB (int shape, int src = SRC_KICK) { l.shape = shape; l.src = src; }
    LB& size (float v) { l.size = v; return *this; }
    LB& count (int v) { l.count = v; return *this; }
    LB& form (float v) { l.form = v; return *this; }
    LB& thick (float v) { l.thick = v; return *this; }
    LB& spin (float v) { l.spin = v; return *this; }
    LB& hue (float v, float speed) { l.hue = v; l.hueSpeed = speed; return *this; }
    LB& bright (float v) { l.bright = v; return *this; }
    LB& react (float amt, int targets) { l.amt = amt; l.targets = targets; return *this; }
    LB& sym (int v) { l.sym = v; return *this; }
    LB& at (float x, float y) { l.x = x; l.y = y; return *this; }
    operator Layer() const { return l; }
};
struct PB   // preset builder
{
    Preset p;
    int n = 0;
    PB (const char* name, const char* cat, int pal) { p.name = name; p.category = cat; p.palette = pal; }
    PB& add (const Layer& l) { if (n < NUM_LAYERS) p.layers[n++] = l; return *this; }
    PB& trails (float decay, float zoom, float rot = 0) { p.fx.decay = decay; p.fx.zoom = zoom; p.fx.rot = rot; return *this; }
    PB& warp (float w, float speed = 0.4f, float swirl = 0) { p.fx.warp = w; p.fx.warpSpeed = speed; p.fx.swirl = swirl; return *this; }
    PB& drift (float dx, float dy) { p.fx.dx = dx; p.fx.dy = dy; return *this; }
    PB& beat (float beatZoom, float punch, float strobe = 0) { p.fx.beatZoom = beatZoom; p.fx.punch = punch; p.fx.strobe = strobe; return *this; }
    PB& kaleido (int seg, float spin = 0) { p.fx.kaleido = seg; p.fx.kaleidoSpin = spin; return *this; }
    PB& mirror (int m) { p.fx.mirror = m; return *this; }
    PB& look (float rgb, float scan = 0, float pixel = 0, float shake = 0) { p.fx.rgbSplit = rgb; p.fx.scan = scan; p.fx.pixel = pixel; p.fx.shake = shake; return *this; }
    PB& invert() { p.fx.invert = 1; return *this; }
    operator Preset() const { return p; }
};
constexpr int SG = TG_SIZE | TG_GLOW;
}

std::vector<Preset> factoryPresets()
{
    std::vector<Preset> v;
    /* INIT: one calm scope ring, gentle trails */
    v.push_back (PB ("INIT", "INIT", 0).add (LB (SH_CIRCLEWAVE, SRC_LEVEL).size (0.38f).thick (0.3f).hue (0.1f, 0.08f).react (0.5f, SG))
                     .trails (0.86f, 0.15f).warp (0.15f).beat (0.25f, 0.2f));

    /* ---------------- TUNNEL */
    v.push_back (PB ("NEON TUNNEL", "TUNNEL", 0).add (LB (SH_TUNNEL).size (0.5f).count (14).form (0.0f).thick (0.35f).hue (0, 0.2f).react (0.7f, SG | TG_COLOR))
                     .trails (0.82f, 0.45f).warp (0.1f).beat (0.6f, 0.35f));
    v.push_back (PB ("HEX WARP DRIVE", "TUNNEL", 5).add (LB (SH_TUNNEL).size (0.55f).count (16).form (0.6f).spin (0.15f).thick (0.3f).hue (0.2f, 0.15f).react (0.7f, SG | TG_SPIN))
                     .trails (0.86f, 0.5f, 0.12f).warp (0.2f).beat (0.5f, 0.3f));
    v.push_back (PB ("GOLD VORTEX", "TUNNEL", 6).add (LB (SH_TUNNEL).size (0.5f).count (12).form (0.0f).thick (0.25f).hue (0.1f, 0.05f).react (0.6f, SG))
                     .add (LB (SH_SPIRAL, SRC_BASS).size (0.45f).count (4).form (0.4f).spin (0.3f).thick (0.25f).hue (0.5f, 0.05f).bright (0.5f).react (0.6f, SG | TG_SPIN))
                     .trails (0.9f, 0.4f, 0.0f).warp (0.1f, 0.4f, 0.4f).beat (0.4f, 0.3f));
    v.push_back (PB ("ICE CORRIDOR", "TUNNEL", 2).add (LB (SH_TUNNEL, SRC_SNARE).size (0.5f).count (10).form (0.43f).thick (0.4f).hue (0.3f, 0.1f).react (0.8f, SG))
                     .add (LB (SH_STARFIELD, SRC_HATS).count (20).form (0.5f).thick (0.2f).hue (0.6f, 0.05f).bright (0.6f).react (0.5f, TG_SIZE))
                     .trails (0.8f, 0.3f).warp (0.05f).beat (0.4f, 0.2f));
    v.push_back (PB ("KICK HYPERSPACE", "TUNNEL", 0).add (LB (SH_STARFIELD).count (45).form (0.6f).thick (0.4f).hue (0, 0.1f).react (1.0f, TG_SIZE | TG_GLOW))
                     .add (LB (SH_TUNNEL).size (0.45f).count (8).form (0.0f).thick (0.15f).hue (0.5f, 0.2f).bright (0.4f).react (0.6f, SG))
                     .trails (0.78f, 0.6f).warp (0.0f).beat (0.8f, 0.4f));
    v.push_back (PB ("SQUARE DIVE", "TUNNEL", 12).add (LB (SH_TUNNEL).size (0.5f).count (12).form (0.35f).spin (-0.1f).thick (0.45f).hue (0.0f, 0.3f).react (0.7f, SG | TG_COLOR))
                     .trails (0.84f, 0.55f, -0.1f).beat (0.6f, 0.4f).look (0.2f));
    v.push_back (PB ("FIRE WORMHOLE", "TUNNEL", 1).add (LB (SH_TUNNEL, SRC_BASS).size (0.5f).count (18).form (0.0f).thick (0.3f).hue (0.2f, 0.1f).react (0.7f, SG))
                     .add (LB (SH_ORB, SRC_KICK).size (0.15f).form (0.2f).hue (0.6f, 0.0f).bright (0.7f).react (0.9f, SG))
                     .trails (0.9f, 0.45f, 0.05f).warp (0.25f, 0.5f, 0.6f).beat (0.5f, 0.35f));
    v.push_back (PB ("INFINITE STAIRS", "TUNNEL", 4).add (LB (SH_POLYGON).size (0.5f).count (10).form (0.2f).spin (0.12f).thick (0.3f).hue (0.0f, 0.15f).react (0.7f, SG | TG_SPIN))
                     .trails (0.93f, 0.35f, 0.18f).warp (0.05f).beat (0.4f, 0.25f));

    /* ---------------- LIQUID */
    v.push_back (PB ("LAVA LAMP", "LIQUID", 1).add (LB (SH_BLOBS, SRC_BASS).size (0.45f).count (6).form (0.6f).thick (0.5f).hue (0.1f, 0.05f).react (0.7f, SG | TG_POS))
                     .trails (0.94f, 0.02f).warp (0.6f, 0.2f).beat (0.15f, 0.2f));
    v.push_back (PB ("INK DROP", "LIQUID", 9).add (LB (SH_ORB, SRC_KICK).size (0.2f).form (0.5f).hue (0.5f, 0.0f).react (1.0f, SG | TG_POS))
                     .add (LB (SH_RING, SRC_SNARE).size (0.35f).count (2).thick (0.2f).hue (0.9f, 0.0f).bright (0.6f).react (0.8f, SG))
                     .trails (0.96f, -0.15f).warp (0.9f, 0.3f, 0.3f).beat (0.1f, 0.1f));
    v.push_back (PB ("OCEAN FLOOR", "LIQUID", 11).add (LB (SH_PLASMA, SRC_LEVEL).form (0.2f).hue (0.0f, 0.05f).bright (0.5f).react (0.5f, TG_GLOW))
                     .add (LB (SH_WAVE, SRC_LEVEL).size (0.25f).count (3).form (0.8f).thick (0.25f).hue (0.5f, 0.1f).bright (0.7f).react (0.6f, SG))
                     .trails (0.9f, 0.05f).warp (0.7f, 0.25f).beat (0.15f, 0.2f));
    v.push_back (PB ("MERCURY", "LIQUID", 9).add (LB (SH_BLOBS, SRC_KICK).size (0.4f).count (9).form (0.9f).thick (0.35f).hue (0.0f, 0.02f).react (0.8f, SG | TG_POS))
                     .trails (0.9f, 0.0f).warp (0.8f, 0.3f, 0.2f).beat (0.2f, 0.3f));
    v.push_back (PB ("ACID RAIN", "LIQUID", 3).add (LB (SH_PARTICLES, SRC_HATS).size (0.4f).count (10).form (0.3f).thick (0.9f).hue (0.0f, 0.2f).react (0.7f, SG))
                     .add (LB (SH_WAVE, SRC_LEVEL).size (0.2f).count (1).thick (0.3f).hue (0.5f, 0.1f).react (0.6f, SG))
                     .trails (0.92f, 0.0f).warp (0.5f, 0.6f).drift (0, -0.5f).beat (0.1f, 0.25f));
    v.push_back (PB ("NEON SYRUP", "LIQUID", 0).add (LB (SH_CIRCLEWAVE, SRC_LEVEL).size (0.3f).form (0.8f).thick (0.4f).hue (0.0f, 0.25f).react (0.6f, SG | TG_COLOR))
                     .trails (0.95f, -0.1f, 0.05f).warp (1.0f, 0.3f, 0.5f).beat (0.2f, 0.2f));
    v.push_back (PB ("DREAM POOL", "LIQUID", 5).add (LB (SH_RING, SRC_KICK).size (0.4f).count (3).thick (0.25f).hue (0.0f, 0.1f).react (0.8f, SG))
                     .add (LB (SH_ORB, SRC_BASS).size (0.12f).form (0.1f).hue (0.4f, 0.1f).bright (0.5f).react (0.7f, SG).sym (3).at (0.4f, 0))
                     .trails (0.95f, 0.0f).warp (0.7f, 0.2f, -0.3f).beat (0.1f, 0.2f));

    /* ---------------- GEOMETRY */
    v.push_back (PB ("SACRED STAR", "GEOMETRY", 6).add (LB (SH_STAR).size (0.45f).count (3).form (0.3f).spin (0.08f).thick (0.3f).hue (0.0f, 0.05f).react (0.6f, SG | TG_SPIN))
                     .add (LB (SH_RING, SRC_SNARE).size (0.55f).count (1).thick (0.2f).hue (0.5f, 0.05f).bright (0.5f).react (0.6f, SG))
                     .trails (0.85f, 0.08f).warp (0.05f).beat (0.3f, 0.3f));
    v.push_back (PB ("CUBE BOUNCE", "GEOMETRY", 0).add (LB (SH_CUBE).size (0.5f).count (2).form (0.6f).spin (0.2f).thick (0.35f).hue (0.0f, 0.15f).react (0.8f, SG | TG_SPIN | TG_POS))
                     .trails (0.8f, 0.1f).warp (0.05f).beat (0.4f, 0.35f));
    v.push_back (PB ("POLYGON PULSE", "GEOMETRY", 12).add (LB (SH_POLYGON).size (0.4f).count (5).form (0.4f).spin (0.05f).thick (0.4f).hue (0.0f, 0.2f).react (0.8f, SG))
                     .add (LB (SH_POLYGON, SRC_SNARE).size (0.25f).count (2).form (0.0f).spin (-0.15f).thick (0.3f).hue (0.5f, 0.2f).bright (0.6f).react (0.8f, SG))
                     .trails (0.75f, 0.2f).beat (0.5f, 0.4f));
    v.push_back (PB ("LISSAJOUS LAB", "GEOMETRY", 2).add (LB (SH_LISSAJOUS, SRC_LEVEL).size (0.5f).count (3).form (0.4f).spin (0.1f).thick (0.25f).hue (0.0f, 0.1f).react (0.6f, SG | TG_SPIN))
                     .trails (0.9f, 0.0f, 0.03f).warp (0.05f).beat (0.15f, 0.3f));
    v.push_back (PB ("FLOWER OF LIFE", "GEOMETRY", 4).add (LB (SH_FLOWER, SRC_BASS).size (0.45f).count (6).form (0.3f).spin (0.05f).thick (0.3f).hue (0.0f, 0.1f).react (0.6f, SG))
                     .add (LB (SH_RING, SRC_KICK).size (0.2f).count (1).thick (0.2f).hue (0.3f, 0.1f).bright (0.6f).react (0.8f, SG).sym (6).at (0.18f, 0))
                     .trails (0.88f, 0.05f, 0.02f).beat (0.25f, 0.3f));
    v.push_back (PB ("KALEIDO CUBE", "GEOMETRY", 8).add (LB (SH_CUBE).size (0.35f).count (3).form (0.5f).spin (0.25f).thick (0.3f).hue (0.0f, 0.2f).react (0.7f, SG | TG_SPIN).at (0.05f, 0.32f))
                     .trails (0.85f, 0.15f).kaleido (6, 0.2f).beat (0.4f, 0.3f));
    v.push_back (PB ("TRIANGLE TRAP", "GEOMETRY", 10).add (LB (SH_POLYGON).size (0.5f).count (8).form (0.0f).spin (0.3f).thick (0.35f).hue (0.0f, 0.05f).react (0.8f, SG | TG_SPIN))
                     .trails (0.86f, 0.3f, -0.15f).beat (0.6f, 0.4f).invert());
    v.push_back (PB ("RADIAL EQ", "GEOMETRY", 0).add (LB (SH_RADIALBARS, SRC_LEVEL).size (0.35f).count (36).spin (0.05f).thick (0.4f).hue (0.0f, 0.1f).react (0.6f, TG_SIZE))
                     .add (LB (SH_ORB, SRC_KICK).size (0.15f).form (0.3f).hue (0.5f, 0.1f).react (0.8f, SG))
                     .trails (0.78f, 0.1f).beat (0.3f, 0.3f));

    /* ---------------- PARTICLE */
    v.push_back (PB ("FIREWORK KICKS", "PARTICLE", 8).add (LB (SH_PARTICLES).size (0.4f).count (14).form (0.7f).thick (0.7f).hue (0.0f, 0.3f).react (0.8f, SG))
                     .trails (0.9f, 0.0f).warp (0.05f).drift (0, 0.15f).beat (0.1f, 0.3f));
    v.push_back (PB ("SNARE SPARKS", "PARTICLE", 1).add (LB (SH_PARTICLES, SRC_SNARE).size (0.25f).count (18).form (0.9f).thick (0.3f).hue (0.1f, 0.1f).react (0.9f, SG))
                     .add (LB (SH_ORB, SRC_KICK).size (0.1f).form (0.2f).hue (0.3f, 0.0f).bright (0.6f).react (0.9f, SG))
                     .trails (0.86f, 0.05f).beat (0.2f, 0.3f));
    v.push_back (PB ("STARFIELD 808", "PARTICLE", 2).add (LB (SH_STARFIELD, SRC_BASS).count (40).form (0.4f).thick (0.5f).hue (0.0f, 0.05f).react (0.9f, TG_SIZE))
                     .trails (0.7f, 0.3f).beat (0.5f, 0.3f));
    v.push_back (PB ("HATS RAIN", "PARTICLE", 11).add (LB (SH_PARTICLES, SRC_HATS).size (0.6f).count (8).form (0.2f).thick (1.0f).hue (0.0f, 0.1f).react (0.8f, SG).at (0, 0.8f))
                     .trails (0.88f, 0.0f).drift (0, -0.3f).beat (0.1f, 0.2f));
    v.push_back (PB ("GALAXY DUST", "PARTICLE", 5).add (LB (SH_PARTICLES, SRC_LEVEL).size (0.8f).count (12).form (0.3f).thick (0.5f).hue (0.0f, 0.1f).react (0.8f, SG))
                     .add (LB (SH_SPIRAL, SRC_BASS).size (0.4f).count (2).form (0.3f).spin (0.15f).thick (0.2f).hue (0.5f, 0.1f).bright (0.4f).react (0.5f, SG))
                     .trails (0.94f, 0.05f, 0.15f).warp (0.1f, 0.3f, 0.5f).beat (0.15f, 0.2f));
    v.push_back (PB ("CONFETTI PADS", "PARTICLE", 12).add (LB (SH_PARTICLES, SRC_PADS).size (0.5f).count (24).form (0.8f).thick (0.8f).hue (0.0f, 0.5f).react (1.0f, SG))
                     .add (LB (SH_PARTICLES, SRC_KICK).size (0.3f).count (6).form (0.5f).thick (0.6f).hue (0.5f, 0.3f).bright (0.6f).react (0.8f, SG))
                     .trails (0.88f, 0.0f).beat (0.15f, 0.3f));
    v.push_back (PB ("EMBER RISE", "PARTICLE", 1).add (LB (SH_PARTICLES, SRC_BASS).size (0.7f).count (10).form (0.2f).thick (0.1f).hue (0.0f, 0.05f).react (0.8f, SG).at (0, -0.9f))
                     .trails (0.93f, 0.02f).warp (0.3f, 0.4f).drift (0, 0.4f).beat (0.1f, 0.2f));

    /* ---------------- WAVES */
    v.push_back (PB ("SCOPE CLASSIC", "WAVES", 7).add (LB (SH_WAVE, SRC_LEVEL).size (0.35f).count (1).form (0.75f).thick (0.35f).hue (0.0f, 0.05f).react (0.6f, SG))
                     .trails (0.8f, 0.0f).beat (0.1f, 0.2f).look (0, 0.4f));
    v.push_back (PB ("CIRCLE SCOPE", "WAVES", 0).add (LB (SH_CIRCLEWAVE, SRC_LEVEL).size (0.35f).form (0.7f).spin (0.05f).thick (0.35f).hue (0.0f, 0.15f).react (0.6f, SG | TG_COLOR))
                     .trails (0.88f, 0.25f, 0.05f).warp (0.1f).beat (0.4f, 0.3f));
    v.push_back (PB ("SPECTRUM WALL", "WAVES", 4).add (LB (SH_BARS, SRC_LEVEL).size (0.5f).count (24).form (0.0f).thick (0.5f).hue (0.0f, 0.1f).react (0.5f, TG_GLOW))
                     .trails (0.7f, 0.0f).drift (0, 0.4f).beat (0.1f, 0.25f));
    v.push_back (PB ("DOUBLE HELIX", "WAVES", 5).add (LB (SH_WAVE, SRC_LEVEL).size (0.3f).count (2).form (0.8f).thick (0.3f).hue (0.0f, 0.15f).react (0.6f, SG))
                     .add (LB (SH_WAVE, SRC_BASS).size (0.3f).count (1).form (0.8f).spin (0.25f).thick (0.25f).hue (0.5f, 0.15f).bright (0.6f).react (0.6f, SG | TG_SPIN))
                     .trails (0.86f, 0.1f).mirror (2).beat (0.2f, 0.25f));
    v.push_back (PB ("BASS RIPPLE", "WAVES", 11).add (LB (SH_RING, SRC_KICK).size (0.3f).count (4).thick (0.3f).hue (0.0f, 0.1f).react (0.9f, SG))
                     .add (LB (SH_CIRCLEWAVE, SRC_BASS).size (0.2f).form (1.0f).thick (0.25f).hue (0.4f, 0.1f).bright (0.6f).react (0.7f, SG))
                     .trails (0.9f, -0.35f).warp (0.15f).beat (0.0f, 0.3f));
    v.push_back (PB ("LED WALL", "WAVES", 8).add (LB (SH_DOTS, SRC_LEVEL).count (28).form (0.2f).hue (0.0f, 0.1f).react (0.6f, TG_GLOW))
                     .trails (0.6f, 0.0f).beat (0.0f, 0.25f));
    v.push_back (PB ("SINE CITY", "WAVES", 2).add (LB (SH_WAVE, SRC_LEVEL).size (0.2f).count (6).form (0.9f).thick (0.2f).hue (0.0f, 0.08f).react (0.5f, SG))
                     .trails (0.84f, 0.0f).drift (0, 0.5f).mirror (1).beat (0.1f, 0.2f));
    v.push_back (PB ("RADIAL BARS NEON", "WAVES", 0).add (LB (SH_RADIALBARS, SRC_LEVEL).size (0.4f).count (48).spin (0.1f).thick (0.3f).hue (0.0f, 0.2f).react (0.6f, TG_SIZE | TG_COLOR))
                     .trails (0.86f, 0.3f, 0.06f).beat (0.4f, 0.3f));

    /* ---------------- RETRO */
    v.push_back (PB ("SYNTHWAVE GRID", "RETRO", 4).add (LB (SH_GRID, SRC_KICK).count (14).form (0.5f).thick (0.25f).hue (0.75f, 0.0f).bright (0.7f).react (0.5f, TG_GLOW).at (0, -0.05f))
                     .add (LB (SH_ORB, SRC_BASS).size (0.32f).form (0.95f).hue (0.15f, 0.0f).bright (0.8f).react (0.4f, SG).at (0, 0.3f))
                     .trails (0.55f, 0.0f).beat (0.0f, 0.25f).look (0.15f, 0.35f));
    v.push_back (PB ("ARCADE LASERS", "RETRO", 5).add (LB (SH_LASERS).count (8).form (0.5f).spin (0.1f).thick (0.3f).hue (0.0f, 0.3f).react (0.8f, SG | TG_SPIN).at (0, -0.9f))
                     .trails (0.8f, 0.05f).beat (0.2f, 0.3f).look (0.1f, 0.3f));
    v.push_back (PB ("VHS DREAM", "RETRO", 5).add (LB (SH_RING, SRC_KICK).size (0.4f).count (3).thick (0.4f).hue (0.0f, 0.1f).react (0.8f, SG))
                     .add (LB (SH_WAVE, SRC_LEVEL).size (0.25f).count (1).thick (0.3f).hue (0.5f, 0.1f).react (0.5f, SG))
                     .trails (0.86f, 0.12f).warp (0.2f).beat (0.3f, 0.3f).look (0.6f, 0.6f, 0.0f, 0.1f));
    v.push_back (PB ("OUTRUN SUN", "RETRO", 4).add (LB (SH_ORB, SRC_KICK).size (0.4f).form (0.95f).hue (0.1f, 0.0f).react (0.4f, SG).at (0, 0.15f))
                     .add (LB (SH_GRID, SRC_BASS).count (18).form (0.8f).thick (0.3f).hue (0.8f, 0.0f).react (0.5f, TG_GLOW).at (0, -0.2f))
                     .add (LB (SH_STARFIELD, SRC_HATS).count (10).form (0.2f).thick (0.2f).hue (0.5f, 0.0f).bright (0.4f).react (0.4f, TG_SIZE))
                     .trails (0.5f, 0.0f).beat (0.0f, 0.2f).look (0.2f, 0.45f));
    v.push_back (PB ("8-BIT", "RETRO", 8).add (LB (SH_BARS, SRC_LEVEL).size (0.5f).count (16).form (1.0f).thick (0.8f).hue (0.0f, 0.1f).react (0.5f, TG_GLOW))
                     .add (LB (SH_POLYGON, SRC_KICK).size (0.25f).count (1).form (0.2f).spin (0.2f).thick (0.6f).hue (0.5f, 0.2f).react (0.8f, SG))
                     .trails (0.7f, 0.1f).beat (0.3f, 0.3f).look (0.0f, 0.0f, 0.55f));
    v.push_back (PB ("VAPOR RINGS", "RETRO", 5).add (LB (SH_RING, SRC_SNARE).size (0.45f).count (5).thick (0.25f).hue (0.0f, 0.05f).react (0.7f, SG))
                     .add (LB (SH_POLYGON, SRC_KICK).size (0.2f).count (1).form (0.4f).spin (0.1f).thick (0.4f).hue (0.5f, 0.1f).react (0.7f, SG).sym (4).at (0.5f, 0))
                     .trails (0.9f, 0.1f, 0.05f).beat (0.3f, 0.25f).look (0.3f, 0.3f));
    v.push_back (PB ("CODE RAIN", "RETRO", 7).add (LB (SH_PARTICLES, SRC_HATS).size (0.7f).count (12).form (0.1f).thick (1.0f).hue (0.2f, 0.0f).react (0.8f, SG).at (0, 1.0f))
                     .add (LB (SH_WAVE, SRC_LEVEL).size (0.15f).count (1).thick (0.2f).hue (0.0f, 0.0f).bright (0.5f).react (0.5f, SG))
                     .trails (0.9f, 0.0f).drift (0, -0.7f).beat (0.0f, 0.2f).look (0.0f, 0.3f));

    /* ---------------- PSYCHO */
    v.push_back (PB ("MELTING MIND", "PSYCHO", 3).add (LB (SH_PLASMA, SRC_LEVEL).form (0.4f).hue (0.0f, 0.2f).bright (0.4f).react (0.6f, TG_GLOW | TG_COLOR))
                     .add (LB (SH_CIRCLEWAVE, SRC_KICK).size (0.3f).form (0.8f).thick (0.4f).hue (0.5f, 0.2f).react (0.8f, SG))
                     .trails (0.92f, 0.05f, 0.05f).warp (1.2f, 0.4f, 0.4f).beat (0.3f, 0.3f));
    v.push_back (PB ("THIRD EYE", "PSYCHO", 12).add (LB (SH_FLOWER, SRC_BASS).size (0.4f).count (8).form (0.6f).spin (0.1f).thick (0.3f).hue (0.0f, 0.25f).react (0.7f, SG | TG_COLOR))
                     .add (LB (SH_ORB, SRC_KICK).size (0.12f).form (0.6f).hue (0.5f, 0.0f).react (0.9f, SG))
                     .trails (0.9f, 0.2f, 0.08f).kaleido (8, 0.15f).beat (0.4f, 0.3f));
    v.push_back (PB ("ACID KALEIDO", "PSYCHO", 3).add (LB (SH_BLOBS, SRC_BASS).size (0.4f).count (5).form (0.3f).thick (0.3f).hue (0.0f, 0.3f).react (0.7f, SG | TG_POS).at (0.05f, 0.3f))
                     .add (LB (SH_LASERS, SRC_SNARE).count (4).form (0.8f).spin (0.2f).thick (0.2f).hue (0.5f, 0.3f).bright (0.6f).react (0.8f, SG))
                     .add (LB (SH_CIRCLEWAVE, SRC_LEVEL).size (0.3f).form (0.9f).thick (0.4f).hue (0.25f, 0.3f).react (0.7f, SG))
                     .trails (0.9f, 0.15f).warp (0.4f).kaleido (10, -0.2f).beat (0.4f, 0.3f));
    v.push_back (PB ("MIRROR MAZE", "PSYCHO", 0).add (LB (SH_POLYGON).size (0.3f).count (4).form (0.35f).spin (0.2f).thick (0.4f).hue (0.0f, 0.2f).react (0.8f, SG | TG_POS).at (0.4f, 0.3f))
                     .add (LB (SH_SPIRAL, SRC_BASS).size (0.3f).count (3).form (0.5f).spin (-0.2f).thick (0.2f).hue (0.5f, 0.2f).bright (0.6f).react (0.6f, SG).at (-0.3f, -0.3f))
                     .trails (0.88f, 0.25f, 0.1f).mirror (3).beat (0.4f, 0.3f));
    v.push_back (PB ("STROBE TEMPLE", "PSYCHO", 9).add (LB (SH_RAYS).size (0.4f).count (12).form (0.3f).spin (0.05f).hue (0.0f, 0.0f).bright (0.6f).react (0.8f, SG | TG_SPIN))
                     .add (LB (SH_STAR, SRC_SNARE).size (0.3f).count (2).form (0.4f).thick (0.4f).hue (0.0f, 0.0f).react (0.9f, SG))
                     .trails (0.75f, 0.3f).beat (0.6f, 0.4f, 0.6f).invert());
    v.push_back (PB ("HYPNO SPIRAL", "PSYCHO", 9).add (LB (SH_SPIRAL, SRC_LEVEL).size (0.55f).count (2).form (0.7f).spin (0.5f).thick (0.6f).hue (0.0f, 0.0f).react (0.5f, SG | TG_SPIN))
                     .trails (0.82f, 0.2f, 0.2f).beat (0.4f, 0.3f));
    v.push_back (PB ("FRACTAL BLOOM", "PSYCHO", 8).add (LB (SH_STAR, SRC_KICK).size (0.25f).count (2).form (0.6f).spin (0.15f).thick (0.3f).hue (0.0f, 0.3f).react (0.8f, SG | TG_COLOR).sym (5).at (0.35f, 0))
                     .trails (0.94f, 0.3f, 0.12f).warp (0.1f, 0.4f, 0.3f).kaleido (5, 0.1f).beat (0.3f, 0.3f));
    v.push_back (PB ("TOXIC SWIRL", "PSYCHO", 13).add (LB (SH_BLOBS, SRC_LEVEL).size (0.35f).count (7).form (0.2f).thick (0.25f).hue (0.0f, 0.2f).react (0.7f, SG))
                     .add (LB (SH_RING, SRC_KICK).size (0.4f).count (2).thick (0.3f).hue (0.5f, 0.1f).react (0.8f, SG))
                     .trails (0.95f, 0.1f).warp (0.6f, 0.5f, 0.9f).beat (0.3f, 0.3f).look (0.3f));

    /* ---------------- CLIP (load a clip in the CLIPS tab) */
    v.push_back (PB ("CLIP CLEAN", "CLIP", 9).add (LB (SH_CLIP, SRC_NONE).size (0.4f).form (1.0f).bright (1.0f).react (0.0f, 0))
                     .trails (0.5f, 0.0f).warp (0.0f).beat (0.0f, 0.15f));
    v.push_back (PB ("CLIP TRAILS", "CLIP", 0).add (LB (SH_CLIP, SRC_KICK).size (0.35f).form (1.0f).bright (0.55f).react (0.6f, TG_SIZE))
                     .trails (0.9f, 0.3f).warp (0.1f).beat (0.5f, 0.3f));
    v.push_back (PB ("CLIP KALEIDO", "CLIP", 0).add (LB (SH_CLIP, SRC_KICK).size (0.4f).form (1.0f).bright (0.8f).react (0.4f, TG_SIZE))
                     .trails (0.7f, 0.1f).kaleido (6, 0.2f).beat (0.3f, 0.3f));
    v.push_back (PB ("CLIP VHS", "CLIP", 5).add (LB (SH_CLIP, SRC_NONE).size (0.4f).form (1.0f).bright (0.9f).react (0.0f, 0))
                     .add (LB (SH_WAVE, SRC_LEVEL).size (0.15f).count (1).thick (0.2f).hue (0.0f, 0.1f).bright (0.5f).react (0.5f, SG).at (0, -0.7f))
                     .trails (0.6f, 0.0f).beat (0.1f, 0.25f).look (0.7f, 0.6f, 0.0f, 0.15f));
    v.push_back (PB ("CLIP BEAT ZOOM", "CLIP", 0).add (LB (SH_CLIP, SRC_KICK).size (0.4f).form (1.0f).bright (1.0f).react (0.9f, TG_SIZE))
                     .trails (0.6f, 0.0f).beat (0.6f, 0.4f, 0.2f).look (0.2f, 0.0f, 0.0f, 0.4f));
    v.push_back (PB ("CLIP + SCOPE", "CLIP", 0).add (LB (SH_CLIP, SRC_NONE).size (0.4f).form (1.0f).bright (0.7f).react (0.0f, 0))
                     .add (LB (SH_CIRCLEWAVE, SRC_LEVEL).size (0.3f).form (0.7f).thick (0.35f).hue (0.0f, 0.2f).react (0.6f, SG))
                     .trails (0.7f, 0.05f).beat (0.2f, 0.3f));

    /* ---------------- JF */
    v.push_back (PB ("JF GOLD PULSE", "JF", 6).add (LB (SH_LOGO).size (0.38f).hue (0.4f, 0.0f).bright (0.9f).react (0.7f, SG))
                     .add (LB (SH_RING, SRC_KICK).size (0.48f).count (2).thick (0.25f).hue (0.2f, 0.05f).bright (0.6f).react (0.8f, SG))
                     .trails (0.86f, 0.25f).beat (0.4f, 0.3f));
    v.push_back (PB ("JF TUNNEL", "JF", 6).add (LB (SH_TUNNEL, SRC_KICK).size (0.5f).count (12).form (0.0f).thick (0.25f).hue (0.1f, 0.05f).bright (0.6f).react (0.7f, SG))
                     .add (LB (SH_LOGO, SRC_BASS).size (0.3f).hue (0.45f, 0.0f).react (0.5f, SG))
                     .trails (0.84f, 0.5f).beat (0.6f, 0.3f));
    v.push_back (PB ("JF KALEIDO", "JF", 6).add (LB (SH_LOGO, SRC_KICK).size (0.25f).spin (0.2f).hue (0.4f, 0.1f).react (0.7f, SG | TG_SPIN).at (0.04f, 0.34f))
                     .trails (0.88f, 0.15f, 0.05f).kaleido (8, 0.15f).beat (0.3f, 0.3f));
    v.push_back (PB ("JF LASERS", "JF", 0).add (LB (SH_LASERS, SRC_SNARE).count (10).form (0.6f).spin (0.15f).thick (0.25f).hue (0.0f, 0.3f).bright (0.7f).react (0.8f, SG | TG_SPIN))
                     .add (LB (SH_LOGO, SRC_KICK).size (0.35f).hue (0.0f, 0.2f).react (0.7f, SG))
                     .trails (0.8f, 0.1f).beat (0.3f, 0.3f).look (0.2f));
    v.push_back (PB ("JF STARFIELD", "JF", 6).add (LB (SH_STARFIELD, SRC_BASS).count (35).form (0.5f).thick (0.35f).hue (0.0f, 0.02f).react (0.9f, TG_SIZE))
                     .add (LB (SH_LOGO, SRC_KICK).size (0.32f).hue (0.45f, 0.0f).react (0.6f, SG))
                     .trails (0.72f, 0.35f).beat (0.5f, 0.3f));
    v.push_back (PB ("JF SPIN", "JF", 5).add (LB (SH_LOGO, SRC_LEVEL).size (0.35f).spin (0.6f).hue (0.0f, 0.2f).react (0.5f, SG))
                     .trails (0.93f, 0.05f).warp (0.2f, 0.3f, 0.3f).beat (0.3f, 0.3f));
    v.push_back (PB ("JF NEON", "JF", 0).add (LB (SH_LOGO, SRC_KICK).size (0.36f).hue (0.0f, 0.3f).react (0.8f, SG | TG_COLOR))
                     .add (LB (SH_CIRCLEWAVE, SRC_LEVEL).size (0.5f).form (0.5f).thick (0.3f).hue (0.5f, 0.3f).bright (0.6f).react (0.6f, SG))
                     .trails (0.85f, 0.2f).warp (0.1f).beat (0.4f, 0.35f).look (0.25f));
    return v;
}
} // namespace jv
