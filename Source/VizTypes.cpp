/* JF VIZ Desktop (JJ DA PLUG): names and the preset file format (JSON). MIT. */
#include "VizTypes.h"
#include <juce_core/juce_core.h>
#include <algorithm>

namespace jv
{
const char* const SHAPE_NAMES[NUM_SHAPES] = { "OFF", "RINGS", "ORB", "POLYGON", "STAR", "TUNNEL", "SPIRAL", "WAVE", "CIRCLE WAVE",
    "SPECTRUM", "RADIAL SPECTRUM", "PARTICLES", "STARFIELD", "LASERS", "RETRO GRID", "3D CUBE", "BLOBS", "FLOWER", "LISSAJOUS",
    "JF LOGO", "VIDEO CLIP", "RAYS", "PLASMA", "LED DOTS" };
const char* const SOURCE_NAMES[NUM_SOURCES] = { "NONE", "LEVEL", "KICK", "SNARE", "HATS", "BASS", "MIDS", "HIGHS", "BEAT", "PADS" };
const char* const TARGET_NAMES[NUM_TARGETS] = { "SIZE", "GLOW", "SPIN", "MOVE", "COLOUR", "COUNT" };
const char* const PALETTE_NAMES[NUM_PALETTES] = { "NEON", "FIRE", "ICE", "ACID", "SUNSET", "VAPOR", "JF GOLD", "MATRIX", "RAINBOW",
    "MONO", "BLOOD", "OCEAN", "CANDY", "TOXIC" };
const char* const MACRO_NAMES[NUM_MACROS] = { "INTENSITY", "TEMPO", "COLOUR", "BRIGHTNESS", "FORM", "SIZE", "DIRECTION", "SPIN",
    "TRAILS", "WARP", "KALEIDO", "PALETTE", "RGB SPLIT", "MIRROR", "PRESET", "BEAT SENS" };
const char* const MACRO_IDS[NUM_MACROS] = { "intensity", "tempo", "colour", "bright", "form", "size", "direction", "spin", "trails",
    "warp", "kaleido", "palette", "rgb", "mirror", "preset", "sens" };
const char* const PADMODE_NAMES[NUM_PADMODES] = { "CLIP SLICES", "SCENE SEQ", "PRESETS", "FX" };
const char* const PADFX_NAMES[NUM_PADS] = { "FLASH", "STROBE", "INVERT", "ZOOM PUNCH", "SHAKE", "KALEIDO", "MIRROR", "RGB SPLIT",
    "PIXEL", "BLACKOUT", "FREEZE", "REVERSE", "HUE JUMP", "TRAILS", "WARP BURST", "RANDOM" };
const char* const CATEGORIES[] = { "INIT", "TUNNEL", "LIQUID", "GEOMETRY", "PARTICLE", "WAVES", "RETRO", "PSYCHO", "CLIP", "JF", nullptr };

float macroDefault (int m) { return m == M_PRESET ? 0.0f : 0.5f; }

static juce::var layerVar (const Layer& l)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("shape", SHAPE_NAMES[std::clamp (l.shape, 0, NUM_SHAPES - 1)]);
    o->setProperty ("src", SOURCE_NAMES[std::clamp (l.src, 0, NUM_SOURCES - 1)]);
    o->setProperty ("amt", l.amt); o->setProperty ("targets", l.targets);
    o->setProperty ("size", l.size); o->setProperty ("x", l.x); o->setProperty ("y", l.y);
    o->setProperty ("spin", l.spin); o->setProperty ("count", l.count); o->setProperty ("thick", l.thick);
    o->setProperty ("form", l.form); o->setProperty ("hue", l.hue); o->setProperty ("hueSpeed", l.hueSpeed);
    o->setProperty ("bright", l.bright); o->setProperty ("sym", l.sym);
    return juce::var (o);
}
template <size_t N> static int nameIndex (const juce::var& v, const char* const (&names)[N], int def)
{
    if (v.isInt() || v.isDouble()) return std::clamp ((int) v, 0, (int) N - 1);
    auto s = v.toString().toUpperCase();
    for (size_t i = 0; i < N; i++) if (s == names[i]) return (int) i;
    return def;
}
static float num (const juce::var& o, const char* k, float d, float lo, float hi)
{
    auto v = o[k];
    if (v.isVoid()) return d;
    float f = (float) (double) v;
    return std::isfinite (f) ? std::clamp (f, lo, hi) : d;
}

std::string Preset::toJson() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "JFVIZ1");
    o->setProperty ("name", juce::String::fromUTF8 (name.c_str()));
    o->setProperty ("category", juce::String::fromUTF8 (category.c_str()));
    o->setProperty ("palette", PALETTE_NAMES[std::clamp (palette, 0, NUM_PALETTES - 1)]);
    juce::Array<juce::var> ls;
    for (auto& l : layers) ls.add (layerVar (l));
    o->setProperty ("layers", ls);
    auto* f = new juce::DynamicObject();
    f->setProperty ("decay", fx.decay); f->setProperty ("zoom", fx.zoom); f->setProperty ("rot", fx.rot);
    f->setProperty ("warp", fx.warp); f->setProperty ("warpSpeed", fx.warpSpeed); f->setProperty ("swirl", fx.swirl);
    f->setProperty ("dx", fx.dx); f->setProperty ("dy", fx.dy); f->setProperty ("beatZoom", fx.beatZoom);
    f->setProperty ("kaleido", fx.kaleido); f->setProperty ("kaleidoSpin", fx.kaleidoSpin); f->setProperty ("mirror", fx.mirror);
    f->setProperty ("rgbSplit", fx.rgbSplit); f->setProperty ("strobe", fx.strobe); f->setProperty ("invert", fx.invert);
    f->setProperty ("punch", fx.punch); f->setProperty ("shake", fx.shake); f->setProperty ("pixel", fx.pixel);
    f->setProperty ("scan", fx.scan); f->setProperty ("sens", fx.sens);
    o->setProperty ("fx", juce::var (f));
    return juce::JSON::toString (juce::var (o), true).toStdString();
}

bool Preset::fromJson (const std::string& s)
{
    auto v = juce::JSON::parse (juce::String::fromUTF8 (s.c_str()));
    if (! v.isObject() || v["format"].toString() != "JFVIZ1") return false;
    Preset p;
    p.name = v["name"].toString().substring (0, 40).toStdString();
    p.category = v["category"].toString().substring (0, 20).toStdString();
    p.palette = nameIndex (v["palette"], PALETTE_NAMES, 0);
    if (auto* arr = v["layers"].getArray())
        for (int i = 0; i < std::min (arr->size(), NUM_LAYERS); i++)
        {
            auto o = arr->getReference (i);
            Layer& l = p.layers[i];
            l.shape = nameIndex (o["shape"], SHAPE_NAMES, SH_OFF);
            l.src = nameIndex (o["src"], SOURCE_NAMES, SRC_KICK);
            l.amt = num (o, "amt", l.amt, 0, 1);
            l.targets = (int) num (o, "targets", (float) l.targets, 0, 63);
            l.size = num (o, "size", l.size, 0, 1); l.x = num (o, "x", 0, -1, 1); l.y = num (o, "y", 0, -1, 1);
            l.spin = num (o, "spin", 0, -1, 1); l.count = (int) num (o, "count", (float) l.count, 1, 64);
            l.thick = num (o, "thick", l.thick, 0, 1); l.form = num (o, "form", l.form, 0, 1);
            l.hue = num (o, "hue", 0, 0, 1); l.hueSpeed = num (o, "hueSpeed", l.hueSpeed, -1, 1);
            l.bright = num (o, "bright", l.bright, 0, 1); l.sym = (int) num (o, "sym", 1, 1, 8);
        }
    auto f = v["fx"];
    Fx& x = p.fx;
    x.decay = num (f, "decay", x.decay, 0.4f, 0.995f); x.zoom = num (f, "zoom", x.zoom, -1, 1); x.rot = num (f, "rot", x.rot, -1, 1);
    x.warp = num (f, "warp", x.warp, 0, 1.5f); x.warpSpeed = num (f, "warpSpeed", x.warpSpeed, 0, 1); x.swirl = num (f, "swirl", 0, -1, 1);
    x.dx = num (f, "dx", 0, -1, 1); x.dy = num (f, "dy", 0, -1, 1); x.beatZoom = num (f, "beatZoom", x.beatZoom, 0, 1);
    x.kaleido = (int) num (f, "kaleido", 0, 0, 16); x.kaleidoSpin = num (f, "kaleidoSpin", 0, -1, 1); x.mirror = (int) num (f, "mirror", 0, 0, 3);
    x.rgbSplit = num (f, "rgbSplit", 0, 0, 1); x.strobe = num (f, "strobe", 0, 0, 1); x.invert = (int) num (f, "invert", 0, 0, 1);
    x.punch = num (f, "punch", x.punch, 0, 1); x.shake = num (f, "shake", 0, 0, 1); x.pixel = num (f, "pixel", 0, 0, 1);
    x.scan = num (f, "scan", 0, 0, 1); x.sens = num (f, "sens", 0.5f, 0, 1);
    if (x.kaleido == 1) x.kaleido = 2;
    *this = p;
    return true;
}
} // namespace jv
