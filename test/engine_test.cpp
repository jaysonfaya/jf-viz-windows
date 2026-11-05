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

/* runs a preset for secs of the beat and returns the engine (rendered) */
static void runPreset (Engine& e, Analyzer& an, const Preset& p, const std::vector<float>& L, const std::vector<float>& R, double sr, double from, double secs, int fps)
{
    e.setPreset (p);
    e.clear();
    an.reset();
    size_t pos = (size_t) (from * sr);
    int frames = (int) (secs * fps);
    for (int f = 0; f < frames; f++)
    {
        size_t n = (size_t) (sr / fps);
        if (pos + n > L.size()) pos = 0;
        an.process (L.data() + pos, R.data() + pos, (int) n);
        pos += n;
        e.step (1.0f / fps, an.snapshot());
        e.render();
    }
}

static void makeSheet (const juce::File& out, std::shared_ptr<const ClipData> clip)
{
    std::vector<float> L, R;
    makeBeat (L, R, 48000, 12);
    auto ps = factoryPresets();
    Engine e;
    e.setSize (384, 240);
    if (clip) e.setClip (clip);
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
        g.drawText (juce::String (i) + " " + ps[i].name + " (" + ps[i].category + ")", x + 4, y + 242, 376, 18, juce::Justification::left);
    }
    savePng (sheet, out);
    printf ("sheet: %s\n", out.getFullPathName().toRawUTF8());
}

static int makeDemo (const juce::File& out, int W, int H, std::shared_ptr<const ClipData> clip)
{
    auto ff = findFfmpeg();
    if (! ff.existsAsFile()) { printf ("no ffmpeg\n"); return 1; }
    const double sr = 48000, secsPer = 3.0;
    std::vector<int> pick = { 1, 3, 9, 17, 22, 25, 29, 33, 37, 41, 45, 47, 50, 53, 59, 61, 62 };
    auto ps = factoryPresets();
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
    if (clip) e.setClip (clip);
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
        if (f % (int) (secsPer * fps) == 0) { e.setPreset (ps[(size_t) pick[(size_t) seg]]); }
        size_t n = (size_t) (sr / fps);
        an.process (L.data() + pos, R.data() + pos, (int) n);
        pos += n;
        e.step (1.0f / fps, an.snapshot());
        e.render();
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
    if (argc >= 4 && juce::String (argv[1]) == "one")
    {   /* one preset, 960x600, 2 s into the beat */
        std::vector<float> L1, R1;
        makeBeat (L1, R1, 48000, 4);
        Engine e; e.setSize (960, 600);
        Analyzer an; an.prepare (48000);
        runPreset (e, an, factoryPresets()[(size_t) atoi (argv[2])], L1, R1, 48000, 0, argc >= 5 ? atof (argv[4]) : 2.0, 60);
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
    {
        Analyzer an;
        an.prepare (sr);
        for (size_t p = 0; p + 512 <= L.size(); p += 512) an.process (L.data() + p, R.data() + p, 512);
        auto f = an.snapshot();
        double bars = 10.0 / (4 * 60.0 / 92.0);
        printf ("analyser: %u kicks, %u snares, %u hats in %.1f bars\n", f.kicks, f.snares, f.hats, bars);
        CHECK (f.kicks >= (uint32_t) (bars * 3 * 0.7) && f.kicks <= (uint32_t) (bars * 3 * 1.6 + 2), "kicks %u", f.kicks);
        CHECK (f.snares >= (uint32_t) (bars * 2 * 0.5) && f.snares <= (uint32_t) (bars * 2 * 3 + 2), "snares %u", f.snares);
        CHECK (f.hats >= (uint32_t) (bars * 4), "hats %u", f.hats);
        CHECK (f.level > 0 && f.level <= 1, "level %f", f.level);
        /* silence: no hits, no NaN */
        Analyzer s;
        s.prepare (sr);
        std::vector<float> z (48000, 0.0f);
        s.process (z.data(), z.data(), (int) z.size());
        auto fs = s.snapshot();
        CHECK (fs.kicks == 0 && fs.snares == 0 && fs.hats == 0, "silence hits %u %u %u", fs.kicks, fs.snares, fs.hats);
        std::vector<float> bad (4096, std::nanf (""));
        s.process (bad.data(), nullptr, (int) bad.size());
        auto fb = s.snapshot();
        CHECK (std::isfinite (fb.level) && std::isfinite (fb.wave[100]), "NaN input");
    }

    /* ---- presets: count, names, JSON round trip */
    auto ps = factoryPresets();
    printf ("presets: %d\n", (int) ps.size());
    CHECK (ps.size() >= 61, "presets %d", (int) ps.size());
    CHECK (ps[0].name == "INIT", "first is INIT");
    for (auto& p : ps)
    {
        Preset q;
        CHECK (q.fromJson (p.toJson()), "json %s", p.name.c_str());
        CHECK (q.toJson() == p.toJson(), "round trip %s", p.name.c_str());
        bool known = false;
        for (int c = 0; CATEGORIES[c]; c++) known |= p.category == CATEGORIES[c];
        CHECK (known, "category of %s", p.name.c_str());
    }
    {
        Preset q;
        CHECK (! q.fromJson ("{\"format\":\"nope\"}"), "foreign json rejected");
        CHECK (q.fromJson ("{\"format\":\"JFVIZ1\",\"layers\":[{\"shape\":\"TUNNEL\",\"size\":99,\"count\":-5}],\"fx\":{\"decay\":7}}"), "clamped json");
        CHECK (q.layers[0].shape == SH_TUNNEL && q.layers[0].size <= 1 && q.layers[0].count >= 1 && q.fx.decay <= 0.995f, "clamped values");
    }

    /* ---- every preset renders something, in time, and reacts to the beat */
    {
        Engine e;
        e.setSize (640, 400);
        Analyzer an;
        an.prepare (sr);
        double worst = 0;
        std::string worstName;
        for (auto& p : ps)
        {
            if (p.category == "CLIP") continue;   // needs a clip
            runPreset (e, an, p, L, R, sr, 0, 1.5, 60);
            double b = brightness (e);
            CHECK (b > 1.0, "preset %s is black (%.2f)", p.name.c_str(), b);
            CHECK (b < 250, "preset %s is white (%.2f)", p.name.c_str(), b);
            if (e.renderMs() > worst) { worst = e.renderMs(); worstName = p.name; }
        }
        printf ("render 640x400: slowest %.2f ms (%s), %d threads\n", worst, worstName.c_str(), (int) std::thread::hardware_concurrency());
        /* reacts: the INIT scope with and without sound */
        std::vector<float> z (L.size(), 0.0f);
        runPreset (e, an, ps[1], z, z, sr, 0, 1.5, 60);
        double quiet = brightness (e);
        runPreset (e, an, ps[1], L, R, sr, 0, 1.5, 60);
        double loud = brightness (e);
        printf ("NEON TUNNEL: silent %.1f, beat %.1f\n", quiet, loud);
        CHECK (loud > quiet, "reacts to the beat");
        /* all shapes, all post effects, odd sizes, hold/black, macros to the ends */
        for (int sz : { 17, 333, 1280 })
        {
            e.setSize (sz, sz * 10 / 16 + 1);
            Preset p;
            for (int s = 1; s < NUM_SHAPES; s++)
            {
                p.layers[0].shape = s; p.layers[1].shape = (s + 7) % NUM_SHAPES; p.layers[1].sym = 3;
                p.fx.kaleido = s % 3 ? 6 : 0; p.fx.mirror = s % 4; p.fx.rgbSplit = 0.5f; p.fx.pixel = s % 5 ? 0 : 0.6f; p.fx.scan = 0.4f; p.fx.shake = 0.5f;
                runPreset (e, an, p, L, R, sr, 1, 0.1, 60);
            }
        }
        float mins[NUM_MACROS], maxs[NUM_MACROS];
        for (int i = 0; i < NUM_MACROS; i++) { mins[i] = 0; maxs[i] = 1; }
        e.setSize (320, 200);
        e.setMacros (mins); runPreset (e, an, ps[5], L, R, sr, 0, 0.3, 60);
        e.setMacros (maxs); runPreset (e, an, ps[5], L, R, sr, 0, 0.3, 60);
        for (int fx = 0; fx < NUM_PADS; fx++) { e.triggerFx (fx, 1); runPreset (e, an, ps[8], L, R, sr, 0, 0.05, 60); }
        e.setBlack (true); runPreset (e, an, ps[3], L, R, sr, 0, 0.1, 60);
        CHECK (brightness (e) < 0.01, "BLACK is black");
        e.setBlack (false);
        e.setHold (true);
        auto before = std::vector<uint32_t> (e.pixels(), e.pixels() + 320 * 200);
        an.process (L.data(), R.data(), 4800); e.step (0.1f, an.snapshot()); e.render();
        CHECK (memcmp (before.data(), e.pixels(), before.size() * 4) == 0, "HOLD freezes");
        e.setHold (false);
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
            CHECK (c->decode (10, px, w, h) && w == CLIP_W && h == CLIP_H, "decode %dx%d", w, h);
            CHECK (((px[(size_t) (200 * w + 300)] >> 16) & 255) > 180, "red scene is red");
            CHECK (c->decode (90, px, w, h) && (px[(size_t) (200 * w + 300)] & 255) > 180, "blue scene is blue");
            CHECK (clipCache.getChildFile ("audio.wav").getSize() > 100000, "clip sound");
            CHECK (ClipLibrary::resliceCache (clipCache, false), "reslice");
            auto c2 = ClipData::open (clipCache);
            CHECK (c2 && c2->slices().size() == 16, "16 equal slices");
            ClipLibrary::resliceCache (clipCache, true);
            /* the engine plays it: slice jumps, next slice */
            Engine e;
            e.setSize (320, 200);
            auto cp = ClipData::open (clipCache);
            e.setClip (cp);
            Preset p = ps[0];
            p.layers[0].shape = SH_CLIP; p.layers[0].form = 1; p.layers[0].bright = 1; p.layers[0].size = 0.4f; p.fx.decay = 0.5f;
            e.setPreset (p);
            Analyzer an; an.prepare (sr);
            e.clipJump (1);
            for (int f = 0; f < 10; f++) { e.step (1 / 60.0f, an.snapshot()); e.render(); }
            CHECK (e.clipSlice() == 1 && e.clipPos() >= cp->slices()[1], "slice jump");
            uint32_t mid = e.pixels()[100 * 320 + 160];
            CHECK ((mid & 255) > 120, "blue slice on screen (%08x)", mid);
            e.clipNextSlice();
            CHECK (e.clipSlice() == 2, "next slice");
            for (int f = 0; f < 200; f++) { e.step (1 / 60.0f, an.snapshot()); e.render(); }
            CHECK (e.clipPos() >= cp->slices()[2], "slice loops (%.1f)", e.clipPos());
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
        CHECK (core->frameNumber() > 20, "frames %llu", (unsigned long long) core->frameNumber());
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
        core->setPadMode (PM_PRESETS);
        core->setCategory ("RETRO");
        core->padFromUi (2);
        CHECK (juce::String (core->presets()[(size_t) core->currentIndex()].p.category) == "RETRO", "pad -> RETRO preset (%s)", core->currentName().toRawUTF8());
        /* user preset save / load / delete */
        core->editPreset ([] (Preset& p) { p.fx.kaleido = 7; });
        CHECK (core->presetEdited(), "edited");
        CHECK (core->saveUserPreset ("my look"), "save user preset");
        int ui = core->currentIndex();
        CHECK (ui >= core->numFactory() && core->currentName() == "MY LOOK", "user preset current (%d %s)", ui, core->currentName().toRawUTF8());
        core->selectPreset (1);
        core->selectPreset (ui);
        CHECK (core->getPreset().fx.kaleido == 7, "user preset loads");
        /* clip in the core */
        if (clipCache.isDirectory())
        {
            core->setClip (clipCache);
            CHECK (core->clip() != nullptr, "core clip");
            core->setPadMode (PM_SLICES);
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
