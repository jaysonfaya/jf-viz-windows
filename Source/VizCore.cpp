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
        static std::vector<uint8_t> mask;   /* lives as long as the DLL: the renderer keeps the pointer */
        int w = img.getWidth(), h = img.getHeight();
        mask.resize ((size_t) (w * h));
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) mask[(size_t) (y * w + x)] = bd.getPixelColour (x, y).getAlpha();
        setLogoMask (mask.data(), w, h);
    });
}

Core::Core (std::atomic<float>* const* mp, std::function<void (float)> spp) : juce::Thread ("JF VIZ render"), setPresetParam (std::move (spp))
{
    for (int i = 0; i < NUM_MACROS; i++) { macroParams[i] = mp ? mp[i] : nullptr; lastMacros[i] = macroDefault (i); }
    ensureLogo();
    {
        PresetEntry e;
        initPreset (&e.p);
        list.push_back (e);
        for (int i = 0; i < preset_factory_count(); i++) { preset_factory (i, &e.p); list.push_back (e); }
    }
    nFactory = (int) list.size();
    reloadUserPresets();
    for (int i = 0; i < NUM_PADS; i++) padMap[i] = { -1, 36 + i };
    eng.setPreset (list[0].p);
    eng.state().pad_mode = PM_FX;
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
    an.push (ch[0], numCh > 1 ? ch[1] : nullptr, n);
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
            {
                Note bn[64];
                int nb = pullBus (bn, 64);
                for (int i = 0; i < nb; i++) if (learnPad.load() >= 0) handleNote (bn[i]);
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
    {
        Note bn[64];
        int nb = pullBus (bn, 64);
        for (int i = 0; i < nb; i++) handleNote (bn[i]);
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
            auto txt = juce::String::fromUTF8 (presetText (eng.preset()).c_str());
            logEvent ("edit", [&] (juce::DynamicObject& o) { o.setProperty ("text", txt); });
        }
        eng.setSize (w, h);
        eng.setMacros (m);
        an.setSensitivity (eng.sensitivity());
        an.pull();
        viz_in_t in;
        an.read (in, dt);
        levelNow = in.level;
        int hs[3] = { in.kick_hit, in.snare_hit, in.hat_hit };
        for (int k = 0; k < 3; k++) if (hs[k] > 0) hitAt[k] = now;
        eng.frame (dt, in);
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

int Core::pullBus (Note* out, int max)
{
    PadNote pn[64];
    int n = bus.read (pn, juce::jmin (max, 64));
    for (int i = 0; i < n; i++) out[i] = { pn[i].ch, pn[i].note, pn[i].vel };
    if (n > 0 && ! busSeen) { busSeen = true; jv::logStep ("pad bus: first note from JF VIZ PADS (ch %d note %d)", pn[0].ch, pn[0].note); }
    return n;
}

void Core::handleNote (const Note& n)
{
    const double now = nowSec();
    int lp = learnPad.load();
    if (lp >= 0)
    {
        if (n.vel <= 0) return;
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
        if (n.vel > 0)
        {
            if (pad >= 0 && n.note == lastLearnNote && now - lastLearnAt < 0.02) return;   // one hit reported twice
            lastLearnNote = n.note; lastLearnAt = now;
            padStat = pad < 0 ? "CH " + juce::String (n.ch) + " NOTE " + juce::String (n.note) + "  NOT A PAD"
                              : "PAD " + juce::String (pad + 1) + "  (CH " + juce::String (n.ch) + " NOTE " + juce::String (n.note) + ")";
        }
    }
    if (pad >= 0)
    {
        std::lock_guard<std::mutex> g (engMx);
        triggerPad (pad, n.vel);
    }
}

void Core::triggerPad (int pad, float vel)
{
    if (vel > 0) { std::lock_guard<std::mutex> g (padMx); padHitAt[pad] = nowSec(); }
    if (padMode.load() == PM_PRESET)
    {
        if (vel <= 0) return;
        eng.pad (pad, vel);   /* the PADS source still pulses */
        logEvent ("pad", [&] (juce::DynamicObject& o) { o.setProperty ("pad", pad); o.setProperty ("vel", vel); });
        juce::String cat;
        { std::lock_guard<std::mutex> g (padMx); cat = bankCategory; }
        int k = 0;
        for (int i = 0; i < (int) list.size(); i++)
            if (list[(size_t) i].category() == cat)
            {
                if (k == pad) { loadIndex (i); break; }
                k++;
            }
        return;
    }
    eng.pad (pad, vel);
    logEvent ("pad", [&] (juce::DynamicObject& o) { o.setProperty ("pad", pad); o.setProperty ("vel", vel); });
    if (int w = eng.state().want_preset)   /* the pad's own FX link was NEXT/PREV/RANDOM PRESET */
    {
        eng.state().want_preset = 0;
        int n = (int) list.size();
        if (n > 1)
        {
            int i = curIndex.load();
            if (w == 2) { int j; do j = 1 + juce::Random::getSystemRandom().nextInt (n - 1); while (j == i && n > 2); i = j; }
            else i = ((i + w) % n + n) % n;
            loadIndex (i);
        }
    }
}

void Core::setPadMode (int m)
{
    m = juce::jlimit (0, PM_COUNT - 1, m);
    std::lock_guard<std::mutex> g (engMx);
    padMode = m;
    eng.state().pad_mode = m;
    logEvent ("vs", [&] (juce::DynamicObject& o) { o.setProperty ("k", "pad_mode"); o.setProperty ("v", m); });
}

void Core::loadIndex (int i)
{
    i = juce::jlimit (0, (int) list.size() - 1, i);
    jv::logStep ("preset %d", i);
    eng.setPreset (list[(size_t) i].p);
    curIndex = i;
    { std::lock_guard<std::mutex> g (padMx); curName = list[(size_t) i].p.name; }
    edited = false;
    auto txt = juce::String::fromUTF8 (presetText (list[(size_t) i].p).c_str());
    logEvent ("preset", [&] (juce::DynamicObject& o) { o.setProperty ("text", txt); });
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

preset_t Core::getPreset()
{
    std::lock_guard<std::mutex> g (engMx);
    return eng.preset();
}

void Core::editField (const char* key, const juce::String& value)
{
    std::lock_guard<std::mutex> g (engMx);
    preset_set_field (&eng.preset(), key, value.toRawUTF8());
    edited = true;
    editPending = true;
}

void Core::editLayer (int layer, const std::function<void (layer_t&)>& f)
{
    std::lock_guard<std::mutex> g (engMx);
    f (eng.preset().L[juce::jlimit (0, NLAYERS - 1, layer)]);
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
    preset_t p = getPreset();
    snprintf (p.name, sizeof p.name, "%s", nm.toRawUTF8());
    presetsDir().createDirectory();
    auto f = presetsDir().getChildFile (nm + ".jfv");
    if (! f.replaceWithText (juce::String::fromUTF8 (presetText (p).c_str()))) return false;
    reloadUserPresets();
    std::lock_guard<std::mutex> g (engMx);
    for (int i = nFactory; i < (int) list.size(); i++)
        if (list[(size_t) i].file == f) { curIndex = i; { std::lock_guard<std::mutex> g2 (padMx); curName = nm.toStdString(); } edited = false; break; }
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
    /* .jfv = the MPC version's preset files (U01.jfv ...): they can be copied over as they are */
    for (auto& f : presetsDir().findChildFiles (juce::File::findFiles, false, "*.jfv"))
    {
        PresetEntry e;
        if (! presetFromText (e.p, f.loadFileAsString().toStdString())) continue;
        e.user = true; e.file = f;
        if (e.p.name[0] == 0) snprintf (e.p.name, sizeof e.p.name, "%s", f.getFileNameWithoutExtension().toRawUTF8());
        users.push_back (e);
    }
    std::sort (users.begin(), users.end(), [] (auto& a, auto& b) { return a.name().compareNatural (b.name()) < 0; });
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
    if (learnPad.load() >= 0) { if (vel > 0) startLearn (pad); return; }
    std::lock_guard<std::mutex> g (engMx);
    triggerPad (pad, vel);
    if (vel <= 0) return;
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
    for (auto& d : bankDirs) d = juce::File();
    bankDirs[0] = curClip;
    auto path = curClip.getFullPathName();
    logEvent ("clip", [&] (juce::DynamicObject& o) { o.setProperty ("dir", path); });
}

int Core::bankFor (const juce::File& dir, std::shared_ptr<ClipData>* opened)
{
    for (int b = 0; b < NSLICE; b++) if (bankDirs[b] == dir && eng.bank (b)) return b;
    auto c = ClipData::open (dir);
    if (! c || c->frames() <= 0) return -1;
    auto& v = eng.state();
    int slot = -1;
    for (int b = 0; b < NSLICE && slot < 0; b++) if (! eng.bank (b)) slot = b;
    for (int b = 0; b < NSLICE && slot < 0; b++)   /* full: a bank no pad uses any more */
    {
        bool used = false;
        for (int p = 0; p < NSLICE; p++) used |= v.pclip[p] == b;
        if (! used) slot = b;
    }
    if (slot < 0) return -1;
    eng.setBank (slot, c);
    bankDirs[slot] = dir;
    auto path = dir.getFullPathName();
    logEvent ("bank", [&] (juce::DynamicObject& o) { o.setProperty ("b", slot); o.setProperty ("dir", path); });
    if (opened) *opened = c;
    return slot;
}

void Core::logPads()
{
    char b[1024];
    vs_pads_text (&eng.state(), b, (int) sizeof b);
    auto txt = juce::String (b);
    logEvent ("vs", [&] (juce::DynamicObject& o) { o.setProperty ("k", "pads"); o.setProperty ("v", txt); });
}

void Core::picksToPads (const juce::Array<juce::File>& dirs, int firstPad)
{
    std::lock_guard<std::mutex> g (engMx);
    int put = 0;
    for (auto& d : dirs)
    {
        int b = bankFor (d, nullptr);
        if (b < 0) continue;
        int pad = (firstPad + put++) % NSLICE;
        eng.assign (pad, b, 0, eng.state().bank_n[b]);
    }
    if (put)
    {
        curClip = eng.clip() ? bankDirs[juce::jmax (0, eng.state().pclip[0])] : juce::File();
        logPads();
    }
}

void Core::setPadClip (int pad, const juce::File& dir)
{
    std::lock_guard<std::mutex> g (engMx);
    if (dir == juce::File()) eng.assign (pad, -1, 0, 0);
    else
    {
        int b = bankFor (dir, nullptr);
        if (b < 0) return;
        eng.assign (pad, b, 0, eng.state().bank_n[b]);
    }
    logPads();
}

void Core::setPadRange (int pad, int st, int en)
{
    std::lock_guard<std::mutex> g (engMx);
    auto& v = eng.state();
    if (pad < 0 || pad >= NSLICE || v.pclip[pad] < 0) return;
    eng.assign (pad, v.pclip[pad], st, en);
    logPads();
}

void Core::setPadFx (int pad, int slot, int fx)
{
    std::lock_guard<std::mutex> g (engMx);
    if (pad < 0 || pad >= NSLICE || slot < 0 || slot > 1) return;
    eng.state().pfx[pad][slot] = fx >= 0 && fx < NPFX ? fx : -1;
    char b[512];
    vs_pfx_text (&eng.state(), b, (int) sizeof b);
    auto txt = juce::String (b);
    logEvent ("vs", [&] (juce::DynamicObject& o) { o.setProperty ("k", "pfx"); o.setProperty ("v", txt); });
}

std::shared_ptr<const ClipData> Core::bankClip (int b)
{
    std::lock_guard<std::mutex> g (engMx);
    return eng.bank (b);
}

void Core::restoreBanks (const juce::var& banks, const vstate_t& from)
{
    eng.setClip (nullptr);
    for (auto& d : bankDirs) d = juce::File();
    if (auto* a = banks.getArray())
        for (int b = 0; b < juce::jmin (NSLICE, a->size()); b++)
        {
            juce::File d (a->getReference (b).toString());
            if (a->getReference (b).toString().isEmpty() || ! d.isDirectory()) continue;
            auto c = ClipData::open (d);
            if (! c) continue;
            eng.setBank (b, c);
            bankDirs[b] = d;
        }
    for (int p = 0; p < NSLICE; p++)
        eng.assign (p, from.pclip[p] >= 0 && eng.bank (from.pclip[p]) ? from.pclip[p] : -1, from.st[p], from.en[p]);
    curClip = eng.clip() ? bankDirs[juce::jmax (0, eng.state().pclip[0])] : juce::File();
}

juce::File Core::clipDir() const { return curClip; }

std::shared_ptr<const ClipData> Core::clip()
{
    std::lock_guard<std::mutex> g (engMx);
    return eng.clip();
}

void Core::setChop (int mode)
{
    std::lock_guard<std::mutex> g (engMx);
    eng.setChop (mode);
    if (auto c = eng.clip()) for (int b = 0; b < NSLICE; b++) if (eng.bank (b) == c) curClip = bankDirs[b];
    logEvent ("vs", [&] (juce::DynamicObject& o) { o.setProperty ("k", "chop"); o.setProperty ("v", mode); });
}

void Core::clipSetting (const char* key, const juce::String& value)
{
    std::lock_guard<std::mutex> g (engMx);
    vs_apply (&eng.state(), key, value.toRawUTF8());
    auto k = juce::String (key);
    logEvent ("vs", [&] (juce::DynamicObject& o) { o.setProperty ("k", k); o.setProperty ("v", value); });
}

vstate_t Core::stateCopy()
{
    std::lock_guard<std::mutex> g (engMx);
    return eng.state();
}

void Core::clipJump (int slice)
{
    std::lock_guard<std::mutex> g (engMx);
    int m = eng.state().pad_mode;
    eng.state().pad_mode = PM_CLIP;
    eng.pad (slice, 1.0f);
    eng.state().pad_mode = m;
    eng.state().held = 0;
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
    {
        std::vector<char> b (32768);
        vs_write (&eng.state(), b.data(), (int) b.size());
        o->setProperty ("state", juce::String::fromUTF8 (b.data()));
    }
    auto* m = new juce::DynamicObject();
    m->setProperty ("type", "macros");
    juce::Array<juce::var> a;
    for (int i = 0; i < NUM_MACROS; i++) a.add (macroValue (i));
    m->setProperty ("m", a);
    o->setProperty ("startMacros", juce::var (m));
    o->setProperty ("clip", curClip.getFullPathName());
    { juce::Array<juce::var> bk; for (auto& d : bankDirs) bk.add (d.getFullPathName()); o->setProperty ("banks", bk); }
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
        std::vector<char> b (32768);
        vs_write (&eng.state(), b.data(), (int) b.size());
        o->setProperty ("state", juce::String::fromUTF8 (b.data()));
        o->setProperty ("presetIndex", curIndex.load());
        o->setProperty ("edited", edited.load());
        o->setProperty ("clip", curClip.getFullPathName());
        juce::Array<juce::var> bk;
        for (auto& d : bankDirs) bk.add (d.getFullPathName());
        o->setProperty ("banks", bk);
    }
    {
        std::lock_guard<std::mutex> g (padMx);
        juce::Array<juce::var> pm;
        for (auto& p : padMap) { juce::Array<juce::var> e; e.add (p.ch); e.add (p.note); pm.add (e); }
        o->setProperty ("padMap", pm);
        o->setProperty ("category", bankCategory);
    }
    o->setProperty ("quality", quality.load());
    o->setProperty ("fps", targetFps.load());
    o->setProperty ("autoImport", lib->autoImport.load());
    return juce::var (o);
}

void Core::setState (const juce::var& s)
{
    if (! s.isObject()) return;
    {
        std::lock_guard<std::mutex> g (engMx);
        auto txt = s["state"].toString();
        if (txt.isNotEmpty())
        {
            vstate_t v;
            vs_init (&v);
            initPreset (&v.p);
            vs_parse (&v, txt.toRawUTF8());
            auto& e = eng.state();
            e.p = v.p; e.pad_mode = v.pad_mode; e.cl_mode = v.cl_mode; e.cl_over = v.cl_over; e.cl_rev = v.cl_rev;
            e.cl_hold = v.cl_hold; e.cl_speed = v.cl_speed; e.cl_opacity = v.cl_opacity; e.chop = v.chop;
            memcpy (e.pfx, v.pfx, sizeof e.pfx);
            padMode = v.pad_mode;
            if (s.hasProperty ("banks")) restoreBanks (s["banks"], v);
        }
        int idx = juce::jlimit (0, (int) list.size() - 1, (int) s.getProperty ("presetIndex", 0));
        curIndex = idx;
        edited = (bool) s.getProperty ("edited", false);
        { std::lock_guard<std::mutex> g2 (padMx); curName = txt.isNotEmpty() ? std::string (eng.preset().name) : std::string (list[(size_t) idx].p.name); }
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
    quality = juce::jlimit (0, NUM_QUALITY - 1, (int) s.getProperty ("quality", (int) Q_AUTO));
    targetFps = (int) s.getProperty ("fps", 60) >= 60 ? 60 : 30;
    lib->autoImport = (bool) s.getProperty ("autoImport", true);
    if (! s.hasProperty ("banks"))   /* a state from 1.3 or older: one clip on all pads */
    {
        juce::File c (s["clip"].toString());
        setClip (s["clip"].toString().isNotEmpty() && c.isDirectory() ? c : juce::File());
    }
}
} // namespace jv
