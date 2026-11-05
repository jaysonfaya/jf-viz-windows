/* JF VIZ Desktop (JJ DA PLUG): the instance's brain. MIT. */
#include "VizCore.h"
#include "BinaryData.h"
#include "Log.h"
#include <cmath>

namespace jv
{
const char* const QUALITY_NAMES[NUM_QUALITY] = { "AUTO", "ECO", "STD", "HIGH", "ULTRA" };

static double nowSec() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

static void ensureLogo()
{
    static std::once_flag once;
    std::call_once (once, [] {
        auto img = juce::ImageFileFormat::loadFrom (BinaryData::jf_gold_png, BinaryData::jf_gold_pngSize);
        if (! img.isValid()) return;
        if (img.getHeight() > 512) img = img.rescaled (img.getWidth() * 512 / img.getHeight(), 512, juce::Graphics::highResamplingQuality);
        img = img.convertedToFormat (juce::Image::ARGB);
        auto m = std::make_shared<Mask>();
        m->w = img.getWidth(); m->h = img.getHeight();
        m->a.resize ((size_t) (m->w * m->h));
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < m->h; y++)
            for (int x = 0; x < m->w; x++) m->a[(size_t) (y * m->w + x)] = bd.getPixelColour (x, y).getAlpha();
        setLogoMask (m);
    });
}

Core::Core (std::atomic<float>* const* mp, std::function<void (float)> spp) : juce::Thread ("JF VIZ render"), setPresetParam (std::move (spp))
{
    for (int i = 0; i < NUM_MACROS; i++) { macroParams[i] = mp ? mp[i] : nullptr; lastMacros[i] = macroDefault (i); }
    ensureLogo();
    for (auto& p : factoryPresets()) list.push_back ({ p, false, {} });
    nFactory = (int) list.size();
    reloadUserPresets();
    for (int i = 0; i < NUM_PADS; i++) padMap[i] = { -1, 36 + i };
    eng.setPreset (list[0].p);
    an.prepare (48000);
    lastPresetParam = macroValue (M_PRESET);
    startThread (juce::Thread::Priority::normal);
}

Core::~Core()
{
    stopThread (5000);
    rec.stop();
}

/* ------------------------------------------------------------------ audio thread */
void Core::prepare (double sampleRate)
{
    sr = sampleRate;
    an.prepare (sampleRate);
}

void Core::audio (const float* const* ch, int numCh, int n)
{
    if (numCh <= 0 || n <= 0) return;
    an.process (ch[0], numCh > 1 ? ch[1] : nullptr, n);
    rec.audio (ch, numCh, n);
}

void Core::midiNote (int channel, int note, float vel)
{
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0) notes[scope.startIndex1] = { channel, note, vel };
    else if (scope.blockSize2 > 0) notes[scope.startIndex2] = { channel, note, vel };
}

/* ------------------------------------------------------------------ render thread */
void Core::sizeFor (int level, int& w, int& h) const
{
    static const int S[5][2] = { { 640, 400 }, { 480, 300 }, { 640, 400 }, { 960, 600 }, { 1280, 800 } };
    level = juce::jlimit (1, 4, level);
    w = S[level][0]; h = S[level][1];
}

void Core::run()
{
    double last = nowSec(), fpsT = last;
    int fpsN = 0;
    while (! threadShouldExit())
    {
        double now = nowSec();
        if (now - lastScan > 3.0) { lastScan = now; lib->rescan(); }
        if (viewers.load() <= 0 && ! rec.recording())
        {
            /* nobody looks: no picture; pads still answer LEARN, nothing else */
            while (fifo.getNumReady() > 0)
            {
                Note nt {};
                const auto sc = fifo.read (1);
                if (sc.blockSize1 > 0) nt = notes[sc.startIndex1];
                else if (sc.blockSize2 > 0) nt = notes[sc.startIndex2];
                if (learnPad.load() >= 0) handleNote (nt);
            }
            {   /* the host moves the PRESET parameter (automation, program change) also while no window is open */
                float pv = macroValue (M_PRESET);
                std::lock_guard<std::mutex> g (engMx);
                if (std::fabs (pv - lastPresetParam) > 1e-5f) { lastPresetParam = pv; loadIndex ((int) std::lround (pv * (nFactory - 1))); }
            }
            wait (50);
            last = nowSec();
            continue;
        }
        double interval = 1.0 / targetFps.load();
        double left = interval - (now - last);
        if (left > 0.002) { wait (juce::jmax (1, (int) (left * 1000.0 - 0.5))); continue; }
        if (left > 0) continue;   // spin the last two milliseconds
        float dt = (float) juce::jlimit (0.0, 0.1, now - last);
        last = now;
        frame (dt);
        fpsN++;
        if (now - fpsT >= 1.0) { measuredFps = (float) (fpsN / (now - fpsT)); fpsN = 0; fpsT = now; }
    }
}

void Core::frame (float dt)
{
    const double now = nowSec();
    while (fifo.getNumReady() > 0)
    {
        Note nt {};
        const auto sc = fifo.read (1);
        if (sc.blockSize1 > 0) nt = notes[sc.startIndex1];
        else if (sc.blockSize2 > 0) nt = notes[sc.startIndex2];
        handleNote (nt);
    }
    float m[NUM_MACROS];
    bool moved = false;
    for (int i = 0; i < NUM_MACROS; i++)
    {
        m[i] = macroValue (i);
        if (std::fabs (m[i] - lastMacros[i]) > 0.002f)
        {
            if (i != M_PRESET) moved = true;
            movedMacro = i; movedValue = m[i]; movedAt = now;
            lastMacros[i] = m[i];
        }
    }
    int w, h;
    int q = quality.load();
    sizeFor (q == Q_AUTO ? autoLevel : q, w, h);
    {
        std::lock_guard<std::mutex> g (engMx);
        if (std::fabs (m[M_PRESET] - lastPresetParam) > 1e-5f)
        {
            lastPresetParam = m[M_PRESET];
            loadIndex ((int) std::lround (m[M_PRESET] * (nFactory - 1)));
        }
        if (moved) logEvent ("macros", [&] (juce::DynamicObject& o) { juce::Array<juce::var> a; for (float v : m) a.add (v); o.setProperty ("m", a); });
        if (editPending && rec.recording() && now - lastEditLog > 0.15)
        {
            lastEditLog = now; editPending = false;
            auto js = juce::String::fromUTF8 (eng.preset().toJson().c_str());
            logEvent ("edit", [&] (juce::DynamicObject& o) { o.setProperty ("json", js); });
        }
        eng.setSize (w, h);
        eng.setMacros (m);
        an.setSensitivity (eng.sensitivity());
        const Features& f = an.snapshot();
        levelNow = f.level;
        uint32_t hs[3] = { f.kicks, f.snares, f.hats };
        for (int k = 0; k < 3; k++) if (hs[k] != seenHits[k]) { seenHits[k] = hs[k]; hitAt[k] = now; }
        eng.step (dt, f);
        eng.render();
        if (! back.isValid() || back.getWidth() != w || back.getHeight() != h) back = juce::Image (juce::Image::ARGB, w, h, false);
        juce::Image::BitmapData bd (back, juce::Image::BitmapData::writeOnly);
        const uint32_t* px = eng.pixels();
        for (int y = 0; y < h; y++) memcpy (bd.getLinePointer (y), px + (size_t) y * w, (size_t) w * 4);
        msAvg = msAvg.load() * 0.9f + eng.renderMs() * 0.1f;
    }
    {
        std::lock_guard<std::mutex> g (frameMx);
        std::swap (front, back);
    }
    rw = w;
    frameNo++;
    /* AUTO: one step down when a frame takes too long for a second, one step up after 4 calm seconds (up to HIGH) */
    if (q == Q_AUTO)
    {
        float budget = 1000.0f / targetFps.load();
        int tf = targetFps.load();
        if (msAvg.load() > budget * 0.7f) { if (++slowFrames > tf && autoLevel > Q_ECO) { autoLevel--; slowFrames = 0; fastFrames = 0; } }
        else slowFrames = 0;
        if (msAvg.load() < budget * 0.28f) { if (++fastFrames > tf * 4 && autoLevel < Q_HIGH) { autoLevel++; fastFrames = 0; } }
        else fastFrames = 0;
    }
}

void Core::handleNote (const Note& n)
{
    const double now = nowSec();
    int lp = learnPad.load();
    if (lp >= 0)
    {
        std::lock_guard<std::mutex> g (padMx);
        if (n.note == lastLearnNote && now - lastLearnAt < 0.08) return;   // one hit reported twice
        lastLearnNote = n.note; lastLearnAt = now;
        for (int j = 0; j < NUM_PADS; j++)
            if (j != lp && padMap[j].note == n.note && (padMap[j].ch == n.ch || padMap[j].ch < 0) && j < lp)
            {
                padStat = "NOTE " + juce::String (n.note) + " IS PAD " + juce::String (j + 1) + " ALREADY - HIT PAD " + juce::String (lp + 1);
                return;
            }
        padMap[lp] = { n.ch, n.note };
        padHitAt[lp] = now;
        padStat = "PAD " + juce::String (lp + 1) + " = CH " + juce::String (n.ch) + " NOTE " + juce::String (n.note);
        if (learnOne || lp + 1 >= NUM_PADS) { learnPad = -1; padStat += learnOne ? "" : "   LEARN DONE"; }
        else { learnPad = lp + 1; padStat += "   HIT PAD " + juce::String (lp + 2); }
        return;
    }
    int pad = -1;
    {
        std::lock_guard<std::mutex> g (padMx);
        for (int j = 0; j < NUM_PADS && pad < 0; j++)
            if (padMap[j].note == n.note && (padMap[j].ch < 0 || padMap[j].ch == n.ch)) pad = j;
        padStat = pad < 0 ? "CH " + juce::String (n.ch) + " NOTE " + juce::String (n.note) + "  NOT A PAD"
                          : "PAD " + juce::String (pad + 1) + "  (CH " + juce::String (n.ch) + " NOTE " + juce::String (n.note) + ")";
    }
    if (pad >= 0)
    {
        std::lock_guard<std::mutex> g (engMx);
        triggerPad (pad, n.vel);
    }
}

void Core::triggerPad (int pad, float vel)
{
    { std::lock_guard<std::mutex> g (padMx); padHitAt[pad] = nowSec(); }
    eng.padPulse (vel);
    logEvent ("pulse", [&] (juce::DynamicObject& o) { o.setProperty ("vel", vel); });
    switch (padMode.load())
    {
        case PM_SLICES:
            eng.clipJump (pad);
            logEvent ("slice", [&] (juce::DynamicObject& o) { o.setProperty ("slice", pad); });
            break;
        case PM_SCENESEQ:
            eng.clipNextSlice();
            logEvent ("slice", [&] (juce::DynamicObject& o) { o.setProperty ("slice", eng.clipSlice()); });
            break;
        case PM_PRESETS:
        {
            juce::String cat;
            { std::lock_guard<std::mutex> g (padMx); cat = bankCategory; }
            int k = 0;
            for (int i = 0; i < (int) list.size(); i++)
                if (juce::String (list[(size_t) i].p.category) == cat || (cat == "USER" && list[(size_t) i].user))
                {
                    if (k == pad) { loadIndex (i); break; }
                    k++;
                }
            break;
        }
        default:
            if (pad == 15) { loadIndex (1 + (int) (juce::Random::getSystemRandom().nextInt (juce::jmax (1, (int) list.size() - 1)))); }
            else
            {
                eng.triggerFx (pad, vel);
                logEvent ("fx", [&] (juce::DynamicObject& o) { o.setProperty ("fx", pad); o.setProperty ("vel", vel); });
            }
            break;
    }
}

void Core::loadIndex (int i)
{
    i = juce::jlimit (0, (int) list.size() - 1, i);
    jv::logStep ("preset %d", i);
    eng.setPreset (list[(size_t) i].p);
    curIndex = i;
    { std::lock_guard<std::mutex> g (padMx); curName = list[(size_t) i].p.name; }
    edited = false;
    auto js = juce::String::fromUTF8 (list[(size_t) i].p.toJson().c_str());
    logEvent ("preset", [&] (juce::DynamicObject& o) { o.setProperty ("json", js); });
}

void Core::logEvent (const char* type, std::function<void (juce::DynamicObject&)> fill)
{
    if (! rec.recording()) return;
    auto* o = new juce::DynamicObject();
    o->setProperty ("type", type);
    if (fill) fill (*o);
    rec.event (juce::var (o));
}

/* ------------------------------------------------------------------ presets */
juce::String Core::currentName() const
{
    std::lock_guard<std::mutex> g (padMx);
    return juce::String::fromUTF8 (curName.c_str());
}

void Core::setCategory (const juce::String& c) { std::lock_guard<std::mutex> g (padMx); bankCategory = c; }
juce::String Core::getCategory() const { std::lock_guard<std::mutex> g (padMx); return bankCategory; }

void Core::selectPreset (int index)
{
    if (index < 0 || index >= (int) list.size()) return;
    std::lock_guard<std::mutex> g (engMx);
    if (index < nFactory)
    {
        float v = nFactory > 1 ? (float) index / (float) (nFactory - 1) : 0.0f;
        lastPresetParam = v;
        if (setPresetParam) setPresetParam (v);
        lastPresetParam = v;
    }
    loadIndex (index);
}

void Core::nextPreset (int dir)
{
    int n = (int) list.size();
    selectPreset (((curIndex.load() + dir) % n + n) % n);
}

void Core::randomPreset()
{
    int n = (int) list.size();
    if (n < 2) return;
    int i;
    do i = 1 + juce::Random::getSystemRandom().nextInt (n - 1); while (i == curIndex.load() && n > 2);
    selectPreset (i);
}

Preset Core::getPreset()
{
    std::lock_guard<std::mutex> g (engMx);
    return eng.preset();
}

void Core::editPreset (const std::function<void (Preset&)>& f)
{
    std::lock_guard<std::mutex> g (engMx);
    f (eng.edit());
    edited = true;
    editPending = true;
}

static juce::String safeName (const juce::String& n)
{
    return n.toUpperCase().retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_+#!&.").trim().substring (0, 32);
}

bool Core::saveUserPreset (const juce::String& name)
{
    auto nm = safeName (name);
    if (nm.isEmpty()) return false;
    Preset p = getPreset();
    p.name = nm.toStdString();
    p.category = "USER";
    presetsDir().createDirectory();
    auto f = presetsDir().getChildFile (nm + ".jfviz");
    if (! f.replaceWithText (juce::String::fromUTF8 (p.toJson().c_str()))) return false;
    reloadUserPresets();
    std::lock_guard<std::mutex> g (engMx);
    for (int i = nFactory; i < (int) list.size(); i++)
        if (list[(size_t) i].file == f) { curIndex = i; { std::lock_guard<std::mutex> g2 (padMx); curName = p.name; } edited = false; break; }
    return true;
}

bool Core::deleteUserPreset (int index)
{
    if (index < nFactory || index >= (int) list.size()) return false;
    list[(size_t) index].file.deleteFile();
    reloadUserPresets();
    return true;
}

void Core::reloadUserPresets()
{
    std::vector<PresetEntry> users;
    for (auto& f : presetsDir().findChildFiles (juce::File::findFiles, false, "*.jfviz"))
    {
        PresetEntry e;
        if (! e.p.fromJson (f.loadFileAsString().toStdString())) continue;
        e.user = true; e.file = f;
        e.p.category = "USER";
        if (e.p.name.empty()) e.p.name = f.getFileNameWithoutExtension().toStdString();
        users.push_back (e);
    }
    std::sort (users.begin(), users.end(), [] (auto& a, auto& b) { return juce::String (a.p.name).compareNatural (juce::String (b.p.name)) < 0; });
    std::lock_guard<std::mutex> g (engMx);
    list.resize ((size_t) nFactory);
    for (auto& u : users) list.push_back (u);
    if (curIndex.load() >= (int) list.size()) curIndex = 0;
}

int Core::lastMacroMoved (float& value, double& when) const
{
    value = movedValue.load();
    when = movedAt.load();
    return movedMacro.load();
}

/* ------------------------------------------------------------------ pads */
void Core::padFromUi (int pad, float vel)
{
    if (pad < 0 || pad >= NUM_PADS) return;
    if (learnPad.load() >= 0) { startLearn (pad); return; }
    std::lock_guard<std::mutex> g (engMx);
    triggerPad (pad, vel);
    std::lock_guard<std::mutex> g2 (padMx);
    padStat = "PAD " + juce::String (pad + 1) + "  (MOUSE)";
}

void Core::startLearn (int only)
{
    std::lock_guard<std::mutex> g (padMx);
    learnOne = only >= 0;
    learnPad = only >= 0 ? only : 0;
    lastLearnNote = -1;
    padStat = "LEARN: HIT PAD " + juce::String (learnPad.load() + 1) + " ON YOUR CONTROLLER";
}

void Core::stopLearn()
{
    std::lock_guard<std::mutex> g (padMx);
    learnPad = -1;
    padStat = "LEARN STOPPED";
}

void Core::clearMap()
{
    std::lock_guard<std::mutex> g (padMx);
    for (int i = 0; i < NUM_PADS; i++) padMap[i] = { -1, 36 + i };
    padStat = "MAP CLEARED: PADS = NOTES 36-51 ON ANY CHANNEL";
}

juce::String Core::padStatus() const { std::lock_guard<std::mutex> g (padMx); return padStat; }

juce::String Core::padLabel (int pad) const
{
    std::lock_guard<std::mutex> g (padMx);
    auto& m = padMap[juce::jlimit (0, NUM_PADS - 1, pad)];
    static const char* nn[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    juce::String s = juce::String (nn[m.note % 12]) + juce::String (m.note / 12 - 2) + " (" + juce::String (m.note) + ")";
    return m.ch < 0 ? s : "CH " + juce::String (m.ch) + "  " + s;
}

float Core::padFlash (int pad) const
{
    std::lock_guard<std::mutex> g (padMx);
    double d = nowSec() - padHitAt[juce::jlimit (0, NUM_PADS - 1, pad)];
    return d < 0.3 ? (float) (1.0 - d / 0.3) : 0.0f;
}

float Core::hitFlash (int src) const
{
    double d = nowSec() - hitAt[juce::jlimit (0, 2, src)];
    return d < 0.2 ? (float) (1.0 - d / 0.2) : 0.0f;
}

/* ------------------------------------------------------------------ clips */
void Core::setClip (const juce::File& dir)
{
    std::shared_ptr<ClipData> c;
    if (dir != juce::File()) c = ClipData::open (dir);
    std::lock_guard<std::mutex> g (engMx);
    eng.setClip (c);
    curClip = c ? dir : juce::File();
    auto path = curClip.getFullPathName();
    logEvent ("clip", [&] (juce::DynamicObject& o) { o.setProperty ("dir", path); });
}

juce::File Core::clipDir() const { return curClip; }

std::shared_ptr<const ClipData> Core::clip()
{
    std::lock_guard<std::mutex> g (engMx);
    return eng.clip();
}

void Core::reslice (bool scenes)
{
    auto d = clipDir();
    if (d == juce::File()) return;
    ClipLibrary::resliceCache (d, scenes);
    setClip (d);
}

void Core::clipJump (int slice)
{
    std::lock_guard<std::mutex> g (engMx);
    eng.clipJump (slice);
    logEvent ("slice", [&] (juce::DynamicObject& o) { o.setProperty ("slice", slice); });
}

void Core::setHold (bool h)
{
    std::lock_guard<std::mutex> g (engMx);
    holdOn = h;
    eng.setHold (h);
    logEvent ("hold", [&] (juce::DynamicObject& o) { o.setProperty ("on", h); });
}

void Core::setBlack (bool b)
{
    std::lock_guard<std::mutex> g (engMx);
    blackOn = b;
    eng.setBlack (b);
    logEvent ("black", [&] (juce::DynamicObject& o) { o.setProperty ("on", b); });
}

/* ------------------------------------------------------------------ REC */
juce::var Core::startInfo()
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("format", "JFVIZTAKE1");
    o->setProperty ("preset", juce::String::fromUTF8 (eng.preset().toJson().c_str()));
    auto* m = new juce::DynamicObject();
    m->setProperty ("type", "macros");
    juce::Array<juce::var> a;
    for (int i = 0; i < NUM_MACROS; i++) a.add (macroValue (i));
    m->setProperty ("m", a);
    o->setProperty ("startMacros", juce::var (m));
    o->setProperty ("clip", curClip.getFullPathName());
    o->setProperty ("padMode", padMode.load());
    return juce::var (o);
}

bool Core::startRec()
{
    std::lock_guard<std::mutex> g (engMx);
    bool ok = rec.start (sr.load(), startInfo());
    if (ok) { if (holdOn) logEvent ("hold", [] (juce::DynamicObject& o) { o.setProperty ("on", true); }); }
    notify();
    return ok;
}

void Core::stopRec()
{
    std::lock_guard<std::mutex> g (engMx);
    rec.stop();
}

/* ------------------------------------------------------------------ state */
juce::var Core::getState()
{
    auto* o = new juce::DynamicObject();
    {
        std::lock_guard<std::mutex> g (engMx);
        o->setProperty ("preset", juce::String::fromUTF8 (eng.preset().toJson().c_str()));
        o->setProperty ("presetIndex", curIndex.load());
        o->setProperty ("edited", edited.load());
        o->setProperty ("clip", curClip.getFullPathName());
    }
    {
        std::lock_guard<std::mutex> g (padMx);
        juce::Array<juce::var> pm;
        for (auto& p : padMap) { juce::Array<juce::var> e; e.add (p.ch); e.add (p.note); pm.add (e); }
        o->setProperty ("padMap", pm);
        o->setProperty ("category", bankCategory);
    }
    o->setProperty ("padMode", padMode.load());
    o->setProperty ("quality", quality.load());
    o->setProperty ("fps", targetFps.load());
    o->setProperty ("autoImport", lib->autoImport.load());
    return juce::var (o);
}

void Core::setState (const juce::var& s)
{
    if (! s.isObject()) return;
    Preset p;
    bool hasPreset = p.fromJson (s["preset"].toString().toStdString());
    {
        std::lock_guard<std::mutex> g (engMx);
        if (hasPreset) eng.setPreset (p);
        int idx = juce::jlimit (0, (int) list.size() - 1, (int) s.getProperty ("presetIndex", 0));
        curIndex = idx;
        edited = (bool) s.getProperty ("edited", false);
        { std::lock_guard<std::mutex> g2 (padMx); curName = hasPreset ? p.name : list[(size_t) idx].p.name; }
        lastPresetParam = macroValue (M_PRESET);
        jv::logStep ("state: preset %d (param %.4f)", idx, lastPresetParam);
    }
    {
        std::lock_guard<std::mutex> g (padMx);
        if (auto* pm = s["padMap"].getArray())
            for (int i = 0; i < juce::jmin (NUM_PADS, pm->size()); i++)
            {
                auto e = pm->getReference (i);
                padMap[i] = { juce::jlimit (-1, 16, (int) e[0]), juce::jlimit (0, 127, (int) e[1]) };
            }
        if (s.hasProperty ("category")) bankCategory = s["category"].toString();
    }
    padMode = juce::jlimit (0, NUM_PADMODES - 1, (int) s.getProperty ("padMode", (int) PM_FX));
    quality = juce::jlimit (0, NUM_QUALITY - 1, (int) s.getProperty ("quality", (int) Q_AUTO));
    targetFps = (int) s.getProperty ("fps", 60) >= 60 ? 60 : 30;
    lib->autoImport = (bool) s.getProperty ("autoImport", true);
    juce::File c (s["clip"].toString());
    setClip (s["clip"].toString().isNotEmpty() && c.isDirectory() ? c : juce::File());
}
} // namespace jv
