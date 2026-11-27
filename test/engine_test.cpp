/* JF VIZ Desktop: engine, presets, analyser, clips, REC/EXPORT and the Core without a host.
 *   jv_engine_test                 all checks (writes into $TMPDIR/jv_test)
 *   jv_engine_test sheet <png>     one picture per preset (contact sheet)
 *   jv_engine_test demo <mp4> [w h] a demo video of the presets with a beat (needs ffmpeg in JFVIZ_FFMPEG or PATH) */
#include "VizCore.h"
#include "Log.h"
#include <cmath>
#include <cstdio>

using namespace jv;
static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (! (c)) { fails++; printf ("FAIL %d  ", __LINE__); printf (__VA_ARGS__); printf ("\n"); } } while (0)

/* a 92 bpm beat: kick on 1 and 3 (+ an off-beat kick), snare on 2 and 4, eighth hats, a bass line and a chord */
static void makeBeat (std::vector<float>& L, std::vector<float>& R, double sr, double secs)
{
    size_t n = (size_t) (sr * secs);
    L.assign (n, 0); R.assign (n, 0);
    double beat = 60.0 / 92.0;
    uint32_t rng = 1;
    auto noise = [&] { rng = rng * 1664525u + 1013904223u; return ((rng >> 9) & 0xffff) / 32768.0f - 1.0f; };
    for (size_t i = 0; i < n; i++)
    {
        double t = i / sr, b = std::fmod (t, beat * 4);
        float s = 0;
        auto kick = [&] (double at) { double d = b - at; if (d >= 0 && d < 0.35) s += (float) (std::sin (2 * M_PI * (50 + 120 * std::exp (-d * 30)) * d) * std::exp (-d * 9) * 0.9); };
        kick (0); kick (beat * 2); kick (beat * 2.5);
        for (double at : { beat, beat * 3 }) { double d = b - at; if (d >= 0 && d < 0.25) s += noise() * (float) std::exp (-d * 18) * 0.5f + (float) (std::sin (2 * M_PI * 190 * d) * std::exp (-d * 25) * 0.3); }
        double h = std::fmod (b, beat / 2);
        if (h < 0.05) { static float hp = 0; float nz = noise(); s += (nz - hp) * (float) std::exp (-h * 90) * 0.18f; hp = nz; }
        s += (float) (std::sin (2 * M_PI * 55 * t) * 0.12 * (0.6 + 0.4 * std::sin (t * 2)));
        s += (float) ((std::sin (2 * M_PI * 220 * t) + std::sin (2 * M_PI * 277 * t) + std::sin (2 * M_PI * 330 * t)) * 0.03);
        L[i] = s; R[i] = s * 0.95f;
    }
}

static juce::Image toImage (const Engine& e)
{
    juce::Image img (juce::Image::ARGB, e.width(), e.height(), false);
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < e.height(); y++) memcpy (bd.getLinePointer (y), e.pixels() + (size_t) y * e.width(), (size_t) e.width() * 4);
    return img;
}
static void savePng (const juce::Image& img, const juce::File& f)
{
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
}
static double brightness (const Engine& e)
{
    double s = 0;
    size_t n = (size_t) (e.width() * e.height());
    for (size_t i = 0; i < n; i += 7) { uint32_t c = e.pixels()[i]; s += ((c >> 16) & 255) + ((c >> 8) & 255) + (c & 255); }
    return s / (n / 7.0) / 3.0;
}
static std::vector<preset_t> allPresets()
{
    std::vector<preset_t> v (1);
    initPreset (&v[0]);
    for (int i = 0; i < preset_factory_count(); i++) { preset_t p; preset_factory (i, &p); v.push_back (p); }
    return v;
}
static juce::String catOf (const preset_t& p, size_t i) { return i == 0 ? juce::String ("INIT") : juce::String (CAT_NAMES[p.cat]); }

/* one frame of audio through the analyser into the engine */
static void feed (Engine& e, Analyzer& an, const float* l, const float* r, int n, float dt)
{
    an.push (l, r, n);
    an.pull();
    an.setSensitivity (e.sensitivity());
    viz_in_t in;
    an.read (in, dt);
    e.frame (dt, in);
}
static int hitsK = 0, hitsS = 0, hitsH = 0;
static void runPreset (Engine& e, Analyzer& an, const preset_t& p, const std::vector<float>& L, const std::vector<float>& R, double sr, double from, double secs, int fps)
{
    e.setPreset (p);
    e.reset();
    an.reset();
    size_t pos = (size_t) (from * sr);
    int frames = (int) (secs * fps);
    for (int f = 0; f < frames; f++)
    {
        size_t n = (size_t) (sr / fps);
        if (pos + n > L.size()) pos = 0;
        feed (e, an, L.data() + pos, R.data() + pos, (int) n, 1.0f / fps);
        hitsK += e.lastIn().kick_hit; hitsS += e.lastIn().snare_hit; hitsH += e.lastIn().hat_hit;
        pos += n;
    }
}

static void makeSheet (const juce::File& out, std::shared_ptr<const ClipData> clip)
{
    std::vector<float> L, R;
    makeBeat (L, R, 48000, 12);
    auto ps = allPresets();
    Engine e;
    e.setSize (384, 240);
    if (clip) { e.setClip (clip); e.state().pad_mode = PM_CLIP; e.state().cl_mode = CLM_LOOP; e.pad (0, 1); }
    Analyzer an;
    an.prepare (48000);
    int cols = 8, rows = ((int) ps.size() + cols - 1) / cols;
    juce::Image sheet (juce::Image::RGB, cols * 384, rows * 262, true);
    juce::Graphics g (sheet);
    g.fillAll (juce::Colours::black);
    for (size_t i = 0; i < ps.size(); i++)
    {
        runPreset (e, an, ps[i], L, R, 48000, 0, 2.1, 60);
        int x = (int) (i % cols) * 384, y = (int) (i / cols) * 262;
        g.drawImageAt (toImage (e), x, y);
        g.setColour (juce::Colours::white);
        g.setFont (14.0f);
        g.drawText (juce::String (i) + " " + ps[i].name + " (" + catOf (ps[i], i) + ")", x + 4, y + 242, 376, 18, juce::Justification::left);
    }
    savePng (sheet, out);
    printf ("sheet: %s\n", out.getFullPathName().toRawUTF8());
}

static int makeDemo (const juce::File& out, int W, int H, std::shared_ptr<const ClipData>)
{
    auto ff = findFfmpeg();
    if (! ff.existsAsFile()) { printf ("no ffmpeg\n"); return 1; }
    const double sr = 48000, secsPer = 3.0;
    std::vector<int> pick = { 1, 2, 4, 6, 8, 11, 15, 17, 23, 25, 31, 38, 40, 45, 47, 50, 60, 61, 66 };
    auto ps = allPresets();
    double total = secsPer * pick.size();
    std::vector<float> L, R;
    makeBeat (L, R, sr, total);
    auto tmp = out.getSiblingFile ("demo_tmp");
    tmp.deleteRecursively(); tmp.createDirectory();
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (tmp.getChildFile ("a.wav").createOutputStream().release());
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (16));
        const float* ch[2] = { L.data(), R.data() };
        w->writeFromFloatArrays (ch, 2, (int) L.size());
    }
    Engine e;
    e.setSize (W, H);
    Analyzer an;
    an.prepare (sr);
    juce::FileOutputStream mj (tmp.getChildFile ("v.mjpg"));
    juce::JPEGImageFormat jpg;
    jpg.setQuality (0.92f);
    const int fps = 30;
    size_t pos = 0;
    int frames = (int) (total * fps);
    for (int f = 0; f < frames; f++)
    {
        int seg = (int) (f / (secsPer * fps));
        if (f % (int) (secsPer * fps) == 0) e.setPreset (ps[(size_t) pick[(size_t) seg]]);
        size_t n = (size_t) (sr / fps);
        feed (e, an, L.data() + pos, R.data() + pos, (int) n, 1.0f / fps);
        pos += n;
        auto img = toImage (e);
        juce::Graphics g (img);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.setFont (juce::FontOptions ((float) H / 22, juce::Font::bold));
        g.drawText (juce::String (ps[(size_t) pick[(size_t) seg]].name), 16, H - H / 12, W, H / 16, juce::Justification::left);
        juce::MemoryOutputStream ms;
        jpg.writeImageToStream (img.convertedToFormat (juce::Image::RGB), ms);
        mj.write (ms.getData(), ms.getDataSize());
    }
    mj.flush();
    juce::ChildProcess cp;
    cp.start (juce::StringArray { ff.getFullPathName(), "-y", "-loglevel", "error", "-framerate", juce::String (fps), "-f", "mjpeg", "-i", tmp.getChildFile ("v.mjpg").getFullPathName(),
                                  "-i", tmp.getChildFile ("a.wav").getFullPathName(), "-c:v", "libx264", "-crf", "20", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-shortest",
                                  "-movflags", "+faststart", out.getFullPathName() });
    printf ("%s", cp.readAllProcessOutput().toRawUTF8());
    tmp.deleteRecursively();
    printf ("demo: %s (%lld bytes)\n", out.getFullPathName().toRawUTF8(), (long long) out.getSize());
    return 0;
}

static juce::File makeTestVideo (const juce::File& dir, bool avi)
{
    auto ff = findFfmpeg();
    if (! ff.existsAsFile()) return {};
    auto f = dir.getChildFile (avi ? "bitripper.avi" : "cartoon.mp4");
    /* three coloured scenes with a moving box, 6 s, with a tone */
    juce::StringArray a { ff.getFullPathName(), "-y", "-loglevel", "error",
        "-f", "lavfi", "-i", "color=c=red:s=320x240:d=2,format=yuv420p",
        "-f", "lavfi", "-i", "color=c=blue:s=320x240:d=2,format=yuv420p",
        "-f", "lavfi", "-i", "testsrc=s=320x240:d=2,format=yuv420p",
        "-f", "lavfi", "-i", "sine=f=440:d=6",
        "-filter_complex", "[0][1][2]concat=n=3:v=1:a=0[v]", "-map", "[v]", "-map", "3:a", "-r", "25" };
    if (avi) a.addArray ({ "-c:v", "mjpeg", "-q:v", "5", "-c:a", "pcm_s16le", f.getFullPathName() });
    else a.addArray ({ "-c:v", "libx264", "-c:a", "aac", f.getFullPathName() });
    juce::ChildProcess cp;
    cp.start (a);
    printf ("%s", cp.readAllProcessOutput().toRawUTF8());
    return f.existsAsFile() ? f : juce::File();
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("jv_test");
    if (argc < 2 || juce::String (argv[1]) == "all") { root.deleteRecursively(); }
    root.createDirectory();
    setenv ("JFVIZ_DATA", root.getChildFile ("data").getFullPathName().toRawUTF8(), 1);   // never the real Documents

    /* ---- the logo for the engine (the Core does this; here without a Core) */
    {
        std::atomic<float>* none[NUM_MACROS] = {};
        Core c (none, {});   // loads the logo mask
    }
    std::shared_ptr<const ClipData> demoClip;
    if (argc >= 3 && juce::String (argv[1]) == "seq")
    {   /* presets a..b in one engine, brightness of each */
        std::vector<float> L1, R1;
        makeBeat (L1, R1, 48000, 4);
        Engine e; e.setSize (640, 400);
        Analyzer an; an.prepare (48000);
        auto ps = allPresets();
        for (int i = atoi (argv[2]); i <= atoi (argv[3]); i++) { runPreset (e, an, ps[(size_t) i], L1, R1, 48000, 0, 1.5, 60); printf ("%d %s %.2f\n", i, ps[(size_t) i].name, brightness (e)); }
        return 0;
    }
    if (argc >= 3 && juce::String (argv[1]) == "long")
    {   /* one preset for a long time: brightness every 2 s */
        std::vector<float> L1, R1;
        makeBeat (L1, R1, 48000, 10);
        Engine e; e.setSize (640, 400);
        Analyzer an; an.prepare (48000);
        e.setPreset (allPresets()[(size_t) atoi (argv[2])]);
        size_t pos = 0;
        for (int f = 0; f < 60 * 120; f++)
        {
            if (pos + 800 > L1.size()) pos = 0;
            feed (e, an, L1.data() + pos, R1.data() + pos, 800, 1 / 60.0f);
            pos += 800;
            if (f % 120 == 0) printf ("%ds %.1f  ", f / 60, brightness (e));
        }
        printf ("\n");
        return 0;
    }
    if (argc >= 4 && juce::String (argv[1]) == "one")
    {   /* one preset, 960x600, 2 s into the beat */
        std::vector<float> L1, R1;
        makeBeat (L1, R1, 48000, 4);
        Engine e; e.setSize (960, 600);
        Analyzer an; an.prepare (48000);
        runPreset (e, an, allPresets()[(size_t) atoi (argv[2])], L1, R1, 48000, 0, argc >= 5 ? atof (argv[4]) : 2.0, 60);
        savePng (toImage (e), juce::File (argv[3]));
        return 0;
    }
    if (argc >= 3 && (juce::String (argv[1]) == "sheet" || juce::String (argv[1]) == "demo"))
    {
        if (argc >= 6) demoClip = ClipData::open (juce::File (argv[5]));
        if (juce::String (argv[1]) == "sheet") { makeSheet (juce::File (argv[2]), demoClip); return 0; }
        return makeDemo (juce::File (argv[2]), argc >= 5 ? atoi (argv[3]) : 1280, argc >= 5 ? atoi (argv[4]) : 720, demoClip);
    }

    const double sr = 48000;
    std::vector<float> L, R;
    makeBeat (L, R, sr, 10);

    /* ---- analyser: the beat has 3 kicks and 2 snares per bar (2.6 s) */
    auto ps = allPresets();
    {
        Engine e;
        e.setSize (160, 100);
        Analyzer an;
        an.prepare (sr);
        hitsK = hitsS = hitsH = 0;
        runPreset (e, an, ps[0], L, R, sr, 0, 9.9, 60);
        double bars = 9.9 / (4 * 60.0 / 92.0);
        printf ("analyser: %d kicks, %d snares, %d hats in %.1f bars\n", hitsK, hitsS, hitsH, bars);
        /* the MPC detection as it is (it also hears the bass swells of this test beat): plausible counts only */
        CHECK (hitsK >= (int) (bars * 3 * 0.6) && hitsK <= (int) (9.9 / 0.115), "kicks %d", hitsK);
        CHECK (hitsS >= (int) (bars * 2 * 0.4) && hitsS <= (int) (9.9 / 0.1), "snares %d", hitsS);
        CHECK (hitsH >= (int) (bars * 2), "hats %d", hitsH);
        /* silence: no hits, NaN input survives */
        std::vector<float> z (L.size(), 0.0f);
        hitsK = hitsS = hitsH = 0;
        runPreset (e, an, ps[0], z, z, sr, 0, 2, 60);
        CHECK (hitsK == 0 && hitsS == 0, "silence hits %d %d", hitsK, hitsS);
        std::vector<float> bad (4096, std::nanf (""));
        an.push (bad.data(), nullptr, (int) bad.size());
        an.pull();
        viz_in_t in;
        an.read (in, 1 / 60.0f);
        CHECK (std::isfinite (in.level) && std::isfinite (in.wave[10]), "NaN input");
        /* other host rates give the same hits */
        for (double r2 : { 44100.0, 96000.0 })
        {
            std::vector<float> L2, R2;
            makeBeat (L2, R2, r2, 6);
            Analyzer a2; a2.prepare (r2);
            hitsK = 0;
            runPreset (e, a2, ps[0], L2, R2, r2, 0, 5.9, 60);
            printf ("analyser at %.0f Hz: %d kicks\n", r2, hitsK);
            CHECK (hitsK >= 4 && hitsK <= 52, "kicks at %.0f: %d", r2, hitsK);
        }
    }

    /* ---- presets: INIT + the MPC's 66, the text format */
    printf ("presets: %d\n", (int) ps.size());
    CHECK (ps.size() == 67, "presets %d", (int) ps.size());
    CHECK (juce::String (ps[0].name) == "INIT" && juce::String (ps[1].name) == "JF TUNNEL", "first INIT, then JF TUNNEL");
    for (auto& p : ps)
    {
        preset_t q;
        CHECK (presetFromText (q, presetText (p)), "text %s", p.name);
        CHECK (presetText (q) == presetText (p), "round trip %s", p.name);
    }
    {
        preset_t q;
        CHECK (! presetFromText (q, "nothing here"), "foreign text rejected");
        CHECK (presetFromText (q, "zoom=7\nL1.type=tunnel\nL1.size=99\n") && q.zoom <= 1.12f && q.L[0].type == LT_TUNNEL && q.L[0].size <= 3, "clamped values");
        CHECK (preset_field_count (0) > 25 && preset_field_count (1) > 15, "field tables %d %d", preset_field_count (0), preset_field_count (1));
        int t; float lo, hi; const char* const* nm; int nn;
        bool all = true;
        for (int k = 0; k < 2; k++)
            for (int i = 0; i < preset_field_count (k); i++)
                all &= preset_field_info (k, i, &t, &lo, &hi, &nm, &nn) != nullptr && hi >= lo;
        CHECK (all, "field infos");
        preset_t r = ps[5];
        preset_set_field (&r, "L2.size", "1.5");
        CHECK (std::abs (preset_get_num (&r, "L2.size") - 1.5f) < 1e-5f && preset_get_num (&r, "edge") == (float) r.edge, "get/set field");
    }

    /* ---- every preset renders something, in time, and reacts to the beat */
    {
        Engine e;
        e.setSize (640, 400);
        Analyzer an;
        an.prepare (sr);
        double worst = 0;
        std::string worstName;
        for (size_t i = 0; i < ps.size(); i++)
        {
            auto& p = ps[i];
            if (catOf (p, i) == "CLIP") continue;   // needs a clip
            runPreset (e, an, p, L, R, sr, 0, 1.5, 60);
            double b = brightness (e);
            for (int f = 0; f < 240 && b <= 1.0; f++)   /* some presets turn dark for a moment (JF KALEIDO's wedge): look a bit longer */
            {
                feed (e, an, L.data() + 96000 + (size_t) f * 800, R.data() + 96000 + (size_t) f * 800, 800, 1 / 60.0f);
                b = std::max (b, brightness (e));
            }
            CHECK (b > 1.0, "preset %s is black (%.2f)", p.name, b);
            CHECK (b < 250, "preset %s is white (%.2f)", p.name, b);
            if (e.renderMs() > worst) { worst = e.renderMs(); worstName = p.name; }
        }
        printf ("render 640x400: slowest %.2f ms (%s), %d threads\n", worst, worstName.c_str(), (int) std::thread::hardware_concurrency());
        std::vector<float> z (L.size(), 0.0f);
        runPreset (e, an, ps[1], z, z, sr, 0, 1.5, 60);
        double quiet = brightness (e);
        runPreset (e, an, ps[1], L, R, sr, 0, 1.5, 60);
        double loud = brightness (e);
        printf ("JF TUNNEL: silent %.1f, beat %.1f\n", quiet, loud);
        CHECK (loud > quiet, "reacts to the beat");
        /* all layer types, odd sizes, macros to the ends, all pad FX, hold/black */
        for (int sz : { 17, 333, 1280 })
        {
            e.setSize (sz, sz * 10 / 16 + 1);
            preset_t p = ps[0];
            for (int t = 1; t < LT_COUNT; t++)
            {
                layer_default (&p.L[0], t); layer_default (&p.L[1], (t + 7) % LT_COUNT);
                p.kaleido = t % 3 ? 6 : 0; p.mirror = t % 4; p.rgb_split = 0.5f; p.pixelate = t % 5 ? 0 : 0.6f; p.edge = t % ED_COUNT;
                runPreset (e, an, p, L, R, sr, 1, 0.1, 60);
            }
        }
        float mins[NUM_MACROS], maxs[NUM_MACROS];
        for (int i = 0; i < NUM_MACROS; i++) { mins[i] = 0; maxs[i] = 1; }
        e.setSize (320, 200);
        e.setMacros (mins); runPreset (e, an, ps[5], L, R, sr, 0, 0.3, 60);
        e.setMacros (maxs); runPreset (e, an, ps[5], L, R, sr, 0, 0.3, 60);
        float defs[NUM_MACROS];
        for (int i = 0; i < NUM_MACROS; i++) defs[i] = macroDefault (i);
        e.setMacros (defs);
        e.state().pad_mode = PM_FX;
        for (int fx = 0; fx < 14; fx++) { e.pad (fx, 1); runPreset (e, an, ps[8], L, R, sr, 0, 0.05, 60); }
        e.setBlack (true); runPreset (e, an, ps[3], L, R, sr, 0, 0.2, 60);
        CHECK (brightness (e) < 0.5, "BLACK is black (%.2f)", brightness (e));
        e.setBlack (false);
        e.pad (15, 1);   /* FX pad 16 = blackout toggle */
        CHECK (e.black(), "pad 16 blackout");
        e.pad (15, 1);
        CHECK (! e.black(), "pad 16 again: back");
    }

    /* ---- clips: import with ffmpeg (scene cuts), and an MJPEG AVI without ffmpeg */
    auto ff = findFfmpeg();
    printf ("ffmpeg: %s\n", ff.existsAsFile() ? ff.getFullPathName().toRawUTF8() : "(none, clip checks with ffmpeg skipped)");
    juce::File clipCache;
    if (ff.existsAsFile())
    {
        clipsDir().createDirectory();
        auto mp4 = makeTestVideo (clipsDir(), false);
        CHECK (mp4.existsAsFile(), "test video");
        juce::String err;
        std::atomic<float> prog { 0 };
        bool ok = ClipLibrary::importNow (mp4, ff, err, &prog);
        CHECK (ok, "import mp4: %s", err.toRawUTF8());
        clipCache = ClipLibrary::cacheFor (mp4);
        auto c = ClipData::open (clipCache);
        CHECK (c != nullptr, "open clip");
        if (c)
        {
            printf ("clip: %d frames, %.1f s, %d slices, cuts:", c->frames(), c->seconds(), (int) c->slices().size());
            for (int k : c->sceneCuts) printf (" %d", k);
            printf ("\n");
            CHECK (std::abs (c->frames() - 180) <= 3, "frames %d", c->frames());
            bool c60 = false, c120 = false;
            for (int k : c->sceneCuts) { c60 |= std::abs (k - 60) <= 2; c120 |= std::abs (k - 120) <= 2; }
            CHECK (c60 && c120, "scene cuts at 2 s and 4 s");
            std::vector<uint32_t> px;
            int w = 0, h = 0;
            CHECK (c->decode (10, px, w, h) && w == IMPORT_W && h == IMPORT_H, "decode %dx%d", w, h);
            CHECK (((px[(size_t) (200 * w + 300)] >> 16) & 255) > 180, "red scene is red");
            CHECK (c->decode (90, px, w, h) && (px[(size_t) (200 * w + 300)] & 255) > 180, "blue scene is blue");
            CHECK (clipCache.getChildFile ("audio.wav").getSize() > 100000, "clip sound");
            /* the engine plays it: slices from the scene cuts, a pad starts a slice, chop modes */
            Engine e;
            e.setSize (320, 200);
            auto cp = ClipData::open (clipCache);
            e.setClip (cp);
            CHECK (e.state().nslices == 16 && e.state().st[1] >= 58 && e.state().st[1] <= 62 && e.state().st[3] == e.state().st[0],
                   "3 scene slices on 16 pads (%d, %d)", e.state().nslices, e.state().st[1]);
            e.setChop (1);
            CHECK (e.state().nslices == 16 && e.state().st[15] > e.state().st[14], "16 equal");
            e.setChop (3);
            CHECK (e.state().st[4] == e.state().st[0] && e.state().st[1] == 45, "4 equal (%d)", e.state().st[1]);
            e.setChop (0);
            int clean = -1;
            for (size_t i = 0; i < ps.size(); i++) if (juce::String (ps[i].name) == "CLIP CLEAN") clean = (int) i;
            CHECK (clean > 0, "CLIP CLEAN exists");
            e.setPreset (ps[(size_t) clean]);
            Analyzer an; an.prepare (sr);
            e.state().pad_mode = PM_CLIP;
            e.pad (1, 1.0f);
            std::vector<float> z (4800, 0.0f);
            for (int f = 0; f < 20; f++) feed (e, an, z.data(), z.data(), 800, 1 / 60.0f);
            CHECK (e.playingSlice() == 1, "pad 2 plays slice 2 (%d)", e.playingSlice());
            uint32_t mid = e.pixels()[100 * 320 + 160];
            CHECK ((mid & 255) > 120 && ((mid >> 16) & 255) < 120, "blue slice on screen (%08x)", mid);
            e.pad (1, 0.0f);
            e.state().pad_mode = PM_SEQ;
            e.pad (5, 1.0f);
            CHECK (e.playingSlice() == 0, "scene seq starts at slice 1 (%d)", e.playingSlice());
            e.pad (5, 1.0f);
            CHECK (e.playingSlice() == 1, "scene seq next (%d)", e.playingSlice());
            /* a preset without a clip layer shows the clip on top (OVER: MIX) */
            e.setPreset (ps[1]);
            e.state().pad_mode = PM_CLIP;
            e.pad (0, 1.0f);
            for (int f = 0; f < 10; f++) feed (e, an, z.data(), z.data(), 800, 1 / 60.0f);
            uint32_t m2 = e.pixels()[100 * 320 + 160];
            CHECK (((m2 >> 16) & 255) > 150, "red clip over JF TUNNEL (%08x)", m2);
        }
        /* Bit Ripper style AVI (MJPEG + PCM), imported WITHOUT ffmpeg */
        auto avi = makeTestVideo (root, true);
        CHECK (avi.existsAsFile(), "test avi");
        ok = ClipLibrary::importNow (avi, juce::File(), err, nullptr);
        CHECK (ok, "import avi without ffmpeg: %s", err.toRawUTF8());
        auto ca = ClipData::open (ClipLibrary::cacheFor (avi));
        CHECK (ca && std::abs (ca->frames() - 150) <= 2 && std::abs (ca->fps() - 25) < 0.1, "avi frames %d fps %.2f", ca ? ca->frames() : -1, ca ? ca->fps() : 0.0);
        CHECK (ClipLibrary::cacheFor (avi).getChildFile ("audio.wav").getSize() > 100000, "avi sound");
        CHECK (ca && ca->sceneCuts.size() >= 2, "avi scene cuts %d", ca ? (int) ca->sceneCuts.size() : -1);
        /* 1.4: two clips on the pads, every pad its own start/end; Q-Link effects */
        {
            Engine e;
            e.setSize (320, 200);
            e.setClip (ClipData::open (clipCache));
            e.setBank (1, ca);
            e.assign (3, 1, 10, 20);
            CHECK (e.state().pclip[3] == 1 && e.state().st[3] == 10 && e.state().en[3] == 20 && e.state().pclip[0] == 0, "pad 4 = clip 2, 10-20");
            e.state().pad_mode = PM_CLIP;
            e.state().cl_mode = CLM_LOOP;
            e.pad (3, 1.0f);
            Analyzer an; an.prepare (48000);
            std::vector<float> z (4800, 0.0f);
            bool inRange = true;
            for (int f = 0; f < 40; f++)
            {
                feed (e, an, z.data(), z.data(), 800, 1 / 60.0f);
                int bk = -1, fi = vs_frame (&e.state(), &bk);
                inRange &= bk == 1 && fi >= 10 && fi < 20;
            }
            CHECK (inRange, "pad 4 loops clip 2 inside 10-20");
            e.assign (3, -1, 0, 0);
            CHECK (e.state().pclip[3] == -1, "pad 4 cleared");
            float m[NUM_MACROS];
            for (int i = 0; i < NUM_MACROS; i++) m[i] = macroDefault (i);
            m[M_FADE] = 1;
            e.setMacros (m);
            for (int f = 0; f < 5; f++) feed (e, an, z.data(), z.data(), 800, 1 / 60.0f);
            uint32_t mx = 0;
            for (int i = 0; i < 320 * 200; i++) mx = std::max (mx, e.pixels()[i] & 0xffffffu);
            CHECK (mx < 0x080808u, "FADE OUT 100 %% = black (%06x)", mx);
            for (int i = M_STROBE; i <= M_FADE; i++) m[i] = 0.8f;
            m[M_FADE] = 0;
            e.setMacros (m);
            for (int f = 0; f < 30; f++) feed (e, an, z.data(), z.data(), 800, 1 / 60.0f);
            CHECK (e.state().q_glitch > 0.79f && macroText (M_STROBE, 0) == "OFF" && HOST_ORDER[8] == M_STROBE && HOST_ORDER[15] == M_FADE, "Q-Link FX");
        }
        /* a half-written file is ignored, a garbage file fails cleanly */
        auto junk = clipsDir().getChildFile ("junk.mp4");
        junk.replaceWithText ("this is no video");
        ok = ClipLibrary::importNow (junk, ff, err, nullptr);
        CHECK (! ok && ! ClipLibrary::cacheFor (junk).exists(), "junk rejected");
        clipsDir().getChildFile ("rec.avi.part").replaceWithText ("partial");
        CHECK (! isVideoFile (clipsDir().getChildFile ("rec.avi.part")), ".part is not a video");
        junk.deleteFile();
    }

    /* ---- the Core: frames, presets through the parameter, pads, LEARN, state, REC + EXPORT */
    {
        std::atomic<float> params[NUM_MACROS];
        std::atomic<float>* pp[NUM_MACROS];
        for (int i = 0; i < NUM_MACROS; i++) { params[i] = macroDefault (i); pp[i] = &params[i]; }
        Core* coreP = nullptr;
        auto core = std::make_unique<Core> (pp, [&] (float v) { params[M_PRESET] = v; });
        coreP = core.get();
        (void) coreP;
        core->prepare (sr);
        core->setQuality (Q_STD);
        core->addViewer();
        std::atomic<bool> stop { false };
        std::thread audio ([&] {   // a fake host: 512-sample blocks in real time
            size_t pos = 0;
            while (! stop)
            {
                const float* ch[2] = { L.data() + pos, R.data() + pos };
                core->audio (ch, 2, 512);
                pos += 512;
                if (pos + 512 > L.size()) pos = 0;
                std::this_thread::sleep_for (std::chrono::microseconds (10667));
            }
        });
        juce::Thread::sleep (700);
        CHECK (core->frameNumber() > 5, "frames %llu", (unsigned long long) core->frameNumber());
        printf ("core: %.0f fps, %.2f ms, width %d\n", core->fps(), core->renderMs(), core->renderWidth());
        int w = 0;
        core->withFrame ([&] (juce::Image& img) { w = img.getWidth(); });
        CHECK (w == 640, "frame width %d", w);
        CHECK (core->currentName() == "INIT", "starts on INIT");
        /* host moves the PRESET parameter */
        params[M_PRESET] = 10.0f / (core->numFactory() - 1);
        juce::Thread::sleep (150);
        CHECK (core->currentIndex() == 10, "preset param -> %d", core->currentIndex());
        core->selectPreset (20);
        juce::Thread::sleep (100);
        CHECK (core->currentIndex() == 20 && std::abs (params[M_PRESET] - 20.0f / (core->numFactory() - 1)) < 1e-5f, "select -> param");
        /* pads in FX mode by default; MIDI note 36 = pad 1 */
        core->midiNote (10, 36, 1.0f);
        juce::Thread::sleep (100);
        CHECK (core->padStatus().startsWith ("PAD 1"), "pad 1: %s", core->padStatus().toRawUTF8());
        core->midiNote (1, 90, 1.0f);
        juce::Thread::sleep (100);
        CHECK (core->padStatus().contains ("NOT A PAD"), "not a pad: %s", core->padStatus().toRawUTF8());
        /* LEARN 1..16 with a double report and a repeated note */
        core->startLearn();
        for (int i = 0; i < 16; i++)
        {
            core->midiNote (2, 60 + i, 1.0f);
            core->midiNote (2, 60 + i, 1.0f);   // the same hit twice
            juce::Thread::sleep (25);
            if (i == 3) { core->midiNote (2, 61, 1.0f); juce::Thread::sleep (100); CHECK (core->padStatus().contains ("ALREADY"), "repeat rejected: %s", core->padStatus().toRawUTF8()); }
            juce::Thread::sleep (90);
        }
        CHECK (core->learning() < 0, "learn done");
        CHECK (core->padLabel (0).contains ("60") && core->padLabel (15).contains ("75"), "learned %s / %s", core->padLabel (0).toRawUTF8(), core->padLabel (15).toRawUTF8());
        core->startLearn (5);
        core->midiNote (3, 100, 1.0f);
        juce::Thread::sleep (120);
        CHECK (core->learning() < 0 && core->padLabel (5).contains ("100") && core->padLabel (6).contains ("66"), "relearn one pad");
        core->midiNote (3, 100, 0.8f);
        juce::Thread::sleep (100);
        CHECK (core->padStatus().startsWith ("PAD 6"), "learned pad plays: %s", core->padStatus().toRawUTF8());
        /* PRESETS pad mode with a category bank */
        core->setPadMode (PM_PRESET);
        core->setCategory ("RETRO");
        core->padFromUi (2);
        CHECK (core->presets()[(size_t) core->currentIndex()].category() == "RETRO", "pad -> RETRO preset (%s)", core->currentName().toRawUTF8());
        /* user preset save / load / delete */
        core->editField ("kaleido", "7");
        CHECK (core->presetEdited(), "edited");
        CHECK (core->saveUserPreset ("my look"), "save user preset");
        int ui = core->currentIndex();
        CHECK (ui >= core->numFactory() && core->currentName() == "MY LOOK", "user preset current (%d %s)", ui, core->currentName().toRawUTF8());
        core->selectPreset (1);
        core->selectPreset (ui);
        CHECK (core->getPreset().kaleido == 7, "user preset loads");
        CHECK (presetsDir().getChildFile ("MY LOOK.jfv").existsAsFile(), "saved as .jfv (MPC format)");
        /* clip in the core */
        if (clipCache.isDirectory())
        {
            core->setClip (clipCache);
            CHECK (core->clip() != nullptr, "core clip");
            core->setPadMode (PM_CLIP);
            core->padFromUi (2);
        }
        /* REC a few seconds with pads and a macro move, then EXPORT */
        core->setPadMode (PM_FX);
        CHECK (core->startRec(), "rec start");
        juce::Thread::sleep (600);
        core->padFromUi (0);
        params[M_COLOR] = 0.9f;
        juce::Thread::sleep (300);
        core->selectPreset (3);
        juce::Thread::sleep (900);
        core->stopRec();
        auto take = core->lastTake();
        CHECK (take.getChildFile ("take.json").existsAsFile() && take.getChildFile ("audio.wav").getSize() > 100000, "take written");
        auto tj = juce::JSON::parse (take.getChildFile ("take.json"));
        printf ("take: %.2f s, %d events\n", (double) tj["seconds"], tj["events"].size());
        CHECK ((double) tj["seconds"] > 1.5 && tj["events"].size() >= 3, "take content");
        /* state round trip */
        auto st = core->getState();
        stop = true;
        audio.join();
        core.reset();
        std::atomic<float> params2[NUM_MACROS];
        std::atomic<float>* pp2[NUM_MACROS];
        for (int i = 0; i < NUM_MACROS; i++) { params2[i] = params[i].load(); pp2[i] = &params2[i]; }
        auto core2 = std::make_unique<Core> (pp2, [&] (float v) { params2[M_PRESET] = v; });
        core2->setState (st);
        juce::Thread::sleep (100);
        CHECK (core2->currentIndex() == 3, "state preset %d", core2->currentIndex());
        CHECK (core2->padLabel (5).contains ("100"), "state pad map");
        core2.reset();

        /* EXPORT: AVI without ffmpeg (small), MP4 with ffmpeg */
        juce::String err;
        auto avi = root.getChildFile ("export.avi");
        bool ok = Exporter::renderTake (take, 320, 180, 30, avi, juce::File(), [] (float) { return true; }, err);
        CHECK (ok && avi.getSize() > 50000, "export avi: %s", err.toRawUTF8());
        if (ok && ff.existsAsFile())
        {
            juce::ChildProcess cp;
            cp.start (juce::StringArray { ff.getFullPathName(), "-v", "error", "-i", avi.getFullPathName(), "-f", "null", "-" });
            auto o = cp.readAllProcessOutput();
            CHECK (o.trim().isEmpty(), "ffmpeg reads our AVI: %s", o.toRawUTF8());
        }
        if (ff.existsAsFile())
        {
            auto mp4 = root.getChildFile ("export.mp4");
            ok = Exporter::renderTake (take, 1080, 1920, 30, mp4, ff, [] (float) { return true; }, err);
            CHECK (ok && mp4.getSize() > 20000, "export mp4 9:16: %s", err.toRawUTF8());
            juce::ChildProcess cp;
            cp.start (juce::StringArray { ff.getFullPathName(), "-hide_banner", "-i", mp4.getFullPathName() });
            auto o = cp.readAllProcessOutput();
            CHECK (o.contains ("1080x1920") && o.contains ("h264") && o.contains ("aac"), "mp4 streams");
            int cancelAt = 0;
            ok = Exporter::renderTake (take, 320, 180, 30, root.getChildFile ("cancel.mp4"), ff, [&] (float) { return ++cancelAt < 5; }, err);
            CHECK (! ok && err == "cancelled" && ! root.getChildFile ("cancel.mp4").exists(), "export cancel");
        }
    }

    printf ("\n%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
