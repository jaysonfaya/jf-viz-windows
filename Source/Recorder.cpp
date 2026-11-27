/* JF VIZ Desktop (JJ DA PLUG): REC and EXPORT. MIT. */
#include "Recorder.h"
#include "Analyzer.h"
#include "Clip.h"
#include "Log.h"
#include "VizEngine.h"
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace jv
{
const ExportFormat EXPORT_FORMATS[NUM_EXPORT_FORMATS] = { { "1080P 16:9", 1920, 1080 }, { "720P 16:9", 1280, 720 },
                                                          { "9:16 REELS", 1080, 1920 }, { "1:1 SQUARE", 1080, 1080 }, { "4:5 FEED", 1080, 1350 } };
juce::File takesDir() { return dataDir().getChildFile ("Takes"); }

/* ------------------------------------------------------------------ REC */
Recorder::Recorder() { writerThread.startThread (juce::Thread::Priority::normal); }
Recorder::~Recorder()
{
    stop();
    writerThread.stopThread (4000);
}

bool Recorder::start (double sampleRate, const juce::var& startInfo)
{
    stop();
    sr = sampleRate > 1000 ? sampleRate : 48000;
    auto d = takesDir().getChildFile ("TAKE " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    if (! d.createDirectory()) return false;
    auto f = d.getChildFile ("audio.wav");
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    if (! os) return false;
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    if (! w) return false;
    {
        std::lock_guard<std::mutex> g (evMx);
        events.clear();
        info = startInfo;
        dir = d;
    }
    auto tw = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w.release(), writerThread, 1 << 17);
    {
        juce::SpinLock::ScopedLockType g (audioLock);
        writer = std::move (tw);
        written = 0;
        rec = true;
    }
    jv::logStep ("rec start: %s", d.getFullPathName().toRawUTF8());
    return true;
}

void Recorder::stop()
{
    if (! rec.load()) return;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> old;
    {
        juce::SpinLock::ScopedLockType g (audioLock);
        rec = false;
        old = std::move (writer);
    }
    old.reset();   // flushes and closes the WAV
    std::lock_guard<std::mutex> g (evMx);
    if (auto* o = info.getDynamicObject())
    {
        o->setProperty ("sampleRate", sr);
        o->setProperty ("seconds", written.load() / sr);
        o->setProperty ("events", events);
    }
    dir.getChildFile ("take.json").replaceWithText (juce::JSON::toString (info));
    last = dir;
    jv::logStep ("rec stop: %.1f s, %d events", written.load() / sr, events.size());
}

void Recorder::event (const juce::var& e)
{
    if (! rec.load()) return;
    if (auto* o = e.getDynamicObject()) o->setProperty ("t", written.load() / sr);
    std::lock_guard<std::mutex> g (evMx);
    if (events.size() < 200000) events.add (e);
}

juce::File Recorder::lastTake() const { return last; }

void Recorder::audio (const float* const* ch, int numCh, int n)
{
    if (! rec.load (std::memory_order_relaxed) || numCh <= 0) return;
    juce::SpinLock::ScopedTryLockType g (audioLock);
    if (! g.isLocked() || ! writer) return;
    const float* two[2] = { ch[0], numCh > 1 ? ch[1] : ch[0] };
    if (writer->write (two, n)) written += n;
}

/* ------------------------------------------------------------------ AVI (MJPEG + PCM), when there is no ffmpeg */
class AviWriter
{
public:
    AviWriter (const juce::File& f, int w, int h, int fps, int sr) : os (f), W (w), H (h), rate (fps), srate (sr)
    {
        if (! os.openedOk()) return;
        os.setPosition (0); os.truncate();
        writeHeader();
        moviStart = os.getPosition();
        tag ("LIST"); u32 (0); tag ("movi");
    }
    bool ok() const { return os.openedOk() && ! tooBig; }
    void video (const void* d, size_t n) { chunk ("00dc", d, n, true); frames++; }
    void audio (const void* d, size_t n) { if (n) { chunk ("01wb", d, n, false); audioBytes += (uint32_t) n; } }
    void finish()
    {
        if (! os.openedOk()) return;
        int64_t moviEnd = os.getPosition();
        tag ("idx1"); u32 ((uint32_t) (idx.size() * 16));
        for (auto& e : idx) { os.write (e.id, 4); u32 (e.key ? 0x10 : 0); u32 (e.off); u32 (e.len); }
        int64_t end = os.getPosition();
        patch (4, (uint32_t) (end - 8));
        patch (moviStart + 4, (uint32_t) (moviEnd - moviStart - 8));
        patch (framesAt, frames); patch (vLenAt, frames); patch (aLenAt, audioBytes / 4);
        os.flush();
    }
private:
    struct Ix { char id[4]; bool key; uint32_t off, len; };
    juce::FileOutputStream os;
    int W, H, rate, srate;
    int64_t moviStart = 0, framesAt = 0, vLenAt = 0, aLenAt = 0;
    uint32_t frames = 0, audioBytes = 0;
    std::vector<Ix> idx;
    bool tooBig = false;
    void tag (const char* t) { os.write (t, 4); }
    void u32 (uint32_t v) { os.writeInt ((int) v); }
    void u16 (uint16_t v) { os.writeShort ((short) v); }
    void patch (int64_t at, uint32_t v) { auto p = os.getPosition(); os.setPosition (at); u32 (v); os.setPosition (p); }
    void chunk (const char* id, const void* d, size_t n, bool key)
    {
        if (os.getPosition() + (int64_t) n > 0xF0000000LL) { tooBig = true; return; }
        Ix e; memcpy (e.id, id, 4); e.key = key; e.off = (uint32_t) (os.getPosition() - moviStart - 8); e.len = (uint32_t) n;
        idx.push_back (e);
        tag (id); u32 ((uint32_t) n); os.write (d, n);
        if (n & 1) os.writeByte (0);
    }
    void writeHeader()
    {
        tag ("RIFF"); u32 (0); tag ("AVI ");
        tag ("LIST"); u32 (4 + 64 + (12 + 64 + 48) + (12 + 64 + 26)); tag ("hdrl");
        tag ("avih"); u32 (56);
        u32 ((uint32_t) (1000000 / rate)); u32 (0); u32 (0); u32 (0x10 | 0x100); framesAt = os.getPosition(); u32 (0); u32 (0); u32 (2); u32 (1 << 20);
        u32 ((uint32_t) W); u32 ((uint32_t) H); u32 (0); u32 (0); u32 (0); u32 (0);
        /* video stream */
        tag ("LIST"); u32 (4 + 64 + 48); tag ("strl");
        tag ("strh"); u32 (56); tag ("vids"); tag ("MJPG"); u32 (0); u16 (0); u16 (0); u32 (0); u32 (1); u32 ((uint32_t) rate); u32 (0);
        vLenAt = os.getPosition(); u32 (0); u32 (1 << 20); u32 (0xffffffff); u32 (0); u16 (0); u16 (0); u16 ((uint16_t) W); u16 ((uint16_t) H);
        tag ("strf"); u32 (40); u32 (40); u32 ((uint32_t) W); u32 ((uint32_t) H); u16 (1); u16 (24); tag ("MJPG"); u32 ((uint32_t) (W * H * 3));
        u32 (0); u32 (0); u32 (0); u32 (0);
        /* audio stream: PCM 16-bit stereo */
        tag ("LIST"); u32 (4 + 64 + 26); tag ("strl");
        tag ("strh"); u32 (56); tag ("auds"); u32 (0); u32 (0); u16 (0); u16 (0); u32 (0); u32 (1); u32 ((uint32_t) srate); u32 (0);
        aLenAt = os.getPosition(); u32 (0); u32 (1 << 16); u32 (0xffffffff); u32 (4); u16 (0); u16 (0); u16 (0); u16 (0);
        tag ("strf"); u32 (18); u16 (1); u16 (2); u32 ((uint32_t) srate); u32 ((uint32_t) srate * 4); u16 (4); u16 (16); u16 (0);
    }
};

/* ------------------------------------------------------------------ EXPORT */
static void applyEvent (Engine& eng, const juce::var& e)
{
    auto type = e["type"].toString();
    if (type == "pad") eng.pad ((int) e["pad"], (float) (double) e["vel"]);
    else if (type == "slice")
    {
        auto& v = eng.state();
        int m = v.pad_mode;
        v.pad_mode = PM_CLIP;
        eng.pad ((int) e["slice"], 1.0f);
        v.pad_mode = m; v.held = 0;
    }
    else if (type == "preset" || type == "edit") { preset_t p; if (presetFromText (p, e["text"].toString().toStdString())) eng.setPreset (p); }
    else if (type == "vs")
    {
        auto k = e["k"].toString(), v = e["v"].toString();
        if (k == "chop") eng.setChop (v.getIntValue());
        else vs_apply (&eng.state(), k.toRawUTF8(), v.toRawUTF8());
    }
    else if (type == "macros")
    {
        if (auto* a = e["m"].getArray())
        {
            float m[NUM_MACROS];
            for (int i = 0; i < NUM_MACROS; i++) m[i] = i < a->size() ? (float) (double) a->getReference (i) : macroDefault (i);
            eng.setMacros (m);
        }
    }
    else if (type == "clip") eng.setClip (ClipData::open (juce::File (e["dir"].toString())));
    else if (type == "bank") eng.setBank ((int) e["b"], ClipData::open (juce::File (e["dir"].toString())));
    else if (type == "hold") eng.setHold ((bool) e["on"]);
    else if (type == "black") eng.setBlack ((bool) e["on"]);
}

bool Exporter::renderTake (const juce::File& take, int W, int H, int fps, const juce::File& outFile, const juce::File& ff,
                           std::function<bool (float)> progress, juce::String& err)
{
    auto info = juce::JSON::parse (take.getChildFile ("take.json"));
    if (! info.isObject()) { err = "the take is not complete"; return false; }
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (take.getChildFile ("audio.wav")));
    if (! rd || rd->lengthInSamples <= 0) { err = "the take has no sound"; return false; }
    const double sr = rd->sampleRate;
    const int64_t len = rd->lengthInSamples;
    const int total = (int) std::ceil (len / sr * fps);

    Engine eng;
    eng.setSize (W, H);
    eng.seed (12345);
    {
        auto& v = eng.state();
        vs_parse (&v, info["state"].toString().toRawUTF8());
    }
    applyEvent (eng, info["startMacros"]);
    if (auto* bk = info["banks"].getArray())   /* 1.4: every pad its own clip */
    {
        vstate_t pads = eng.state();
        for (int b = 0; b < juce::jmin (NSLICE, bk->size()); b++)
            if (bk->getReference (b).toString().isNotEmpty()) eng.setBank (b, ClipData::open (juce::File (bk->getReference (b).toString())));
        for (int p = 0; p < NSLICE; p++) eng.assign (p, eng.bank (pads.pclip[p]) ? pads.pclip[p] : -1, pads.st[p], pads.en[p]);
    }
    else if (info["clip"].toString().isNotEmpty()) eng.setClip (ClipData::open (juce::File (info["clip"].toString())));
    Analyzer an;
    an.prepare (sr);
    an.setSensitivity (eng.sensitivity());
    auto* evs = info["events"].getArray();
    int ev = 0;

    const bool mp4 = ff.existsAsFile();
    auto tmp = outFile.getSiblingFile (outFile.getFileNameWithoutExtension() + ".part");
    tmp.deleteRecursively();
    tmp.createDirectory();
    std::unique_ptr<juce::FileOutputStream> mj;
    std::unique_ptr<AviWriter> avi;
    if (mp4) { mj = std::make_unique<juce::FileOutputStream> (tmp.getChildFile ("video.mjpg")); if (! mj->openedOk()) { err = "cannot write"; return false; } }
    else { avi = std::make_unique<AviWriter> (outFile, W, H, fps, (int) sr); if (! avi->ok()) { err = "cannot write " + outFile.getFullPathName(); return false; } }

    juce::Image img (juce::Image::RGB, W, H, false);
    juce::JPEGImageFormat jpg;
    jpg.setQuality (mp4 ? 0.95f : 0.85f);
    juce::AudioBuffer<float> buf (2, (int) (sr / fps) + 4);
    std::vector<int16_t> pcm;
    int64_t pos = 0;
    bool ok = true;
    for (int f = 0; f < total && ok; f++)
    {
        int64_t end = std::min (len, (int64_t) std::llround ((f + 1) * sr / fps));
        int n = (int) (end - pos);
        if (n > 0)
        {
            if (buf.getNumSamples() < n) buf.setSize (2, n);
            rd->read (&buf, 0, n, pos, true, true);
            an.push (buf.getReadPointer (0), buf.getReadPointer (1), n);
            an.pull();
            if (avi)
            {
                pcm.resize ((size_t) n * 2);
                for (int i = 0; i < n; i++)
                    for (int c = 0; c < 2; c++) pcm[(size_t) (i * 2 + c)] = (int16_t) juce::jlimit (-32767.0f, 32767.0f, buf.getSample (c, i) * 32767.0f);
            }
            pos = end;
        }
        double tNow = (f + 1) / (double) fps;
        while (evs && ev < evs->size() && (double) evs->getReference (ev)["t"] <= tNow) applyEvent (eng, evs->getReference (ev++));
        an.setSensitivity (eng.sensitivity());
        viz_in_t in;
        an.read (in, 1.0f / fps);
        eng.frame (1.0f / fps, in);
        {
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            const uint32_t* px = eng.pixels();
            for (int y = 0; y < H; y++)
            {
                auto* row = bd.getLinePointer (y);
                for (int x = 0; x < W; x++)
                {
                    uint32_t c = px[(size_t) (y * W + x)];
                    auto* q = reinterpret_cast<juce::PixelRGB*> (row + x * bd.pixelStride);
                    q->setARGB (255, (uint8_t) (c >> 16), (uint8_t) (c >> 8), (uint8_t) c);
                }
            }
        }
        juce::MemoryOutputStream ms;
        jpg.writeImageToStream (img, ms);
        if (mp4) ok = mj->write (ms.getData(), ms.getDataSize());
        else { avi->video (ms.getData(), ms.getDataSize()); avi->audio (pcm.data(), pcm.size() * 2); pcm.clear(); ok = avi->ok(); if (! ok) err = "the AVI is full (4 GB): install ffmpeg for long exports"; }
        if (progress && ! progress (mp4 ? 0.85f * (f + 1) / total : (f + 1) / (float) total)) { err = "cancelled"; ok = false; }
    }
    if (avi) avi->finish();
    if (mj) { mj->flush(); mj.reset(); }
    if (ok && mp4)
    {
        juce::ChildProcess cp;
        juce::StringArray a { ff.getFullPathName(), "-hide_banner", "-nostdin", "-y", "-framerate", juce::String (fps), "-f", "mjpeg",
                              "-i", tmp.getChildFile ("video.mjpg").getFullPathName(), "-i", take.getChildFile ("audio.wav").getFullPathName(),
                              "-map", "0:v", "-map", "1:a", "-c:v", "libx264", "-preset", "medium", "-crf", "18", "-pix_fmt", "yuv420p",
                              // Instagram / TikTok / YouTube ready: a keyframe every 2 s, at most 12 Mbps, AAC 128k 48 kHz
                              "-profile:v", "high", "-g", juce::String (fps * 2), "-keyint_min", juce::String (fps * 2), "-maxrate", "12M", "-bufsize", "24M",
                              "-c:a", "aac", "-b:a", "128k", "-ar", "48000", "-ac", "2", "-shortest", "-movflags", "+faststart", outFile.getFullPathName() };
        ok = cp.start (a, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr);
        juce::String log;
        char b[4096];
        while (ok)
        {
            int got = cp.readProcessOutput (b, sizeof b);
            if (got > 0)
            {
                log += juce::String::fromUTF8 (b, got);
                int tk = log.lastIndexOf ("time=");
                if (tk >= 0 && progress)
                {
                    auto t = log.substring (tk + 5, tk + 16);
                    double s = t.substring (0, 2).getIntValue() * 3600.0 + t.substring (3, 5).getIntValue() * 60.0 + t.substring (6).getDoubleValue();
                    if (! progress (0.85f + 0.15f * (float) juce::jlimit (0.0, 1.0, s / (len / sr)))) { cp.kill(); err = "cancelled"; ok = false; }
                }
                if (log.length() > 20000) log = log.substring (log.length() - 4000);
            }
            else if (! cp.isRunning()) break;
            else juce::Thread::sleep (30);
        }
        if (ok && cp.getExitCode() != 0) { ok = false; err = "ffmpeg: " + log.trim().fromLastOccurrenceOf ("\n", false, false).substring (0, 160); }
    }
    tmp.deleteRecursively();
    if (! ok) outFile.deleteFile();
    return ok;
}

Exporter::Exporter() : juce::Thread ("JF VIZ export") {}
Exporter::~Exporter() { stopThread (20000); }

bool Exporter::start (const juce::File& t, int format, int fps)
{
    if (isThreadRunning()) return false;
    take = t;
    fmt = juce::jlimit (0, NUM_EXPORT_FORMATS - 1, format);
    rate = fps == 60 ? 60 : 30;
    prog = 0;
    { std::lock_guard<std::mutex> g (mx); stat = "EXPORT STARTING"; res = juce::File(); }
    startThread (juce::Thread::Priority::low);
    return true;
}

void Exporter::run()
{
    auto ff = findFfmpeg();
    exportsDir().createDirectory();
    const auto& F = EXPORT_FORMATS[fmt];
    auto name = "JF VIZ - EXPORT - PC - " + take.getFileName().fromFirstOccurrenceOf ("TAKE ", false, false) + " " + juce::String (F.name).replaceCharacter (':', 'x') + " " + juce::String (rate) + "fps";
    auto out = exportsDir().getChildFile (name + (ff.existsAsFile() ? ".mp4" : ".avi"));
    juce::String err;
    auto t0 = juce::Time::getMillisecondCounterHiRes();
    jv::logStep ("export: %s -> %s", take.getFullPathName().toRawUTF8(), out.getFullPathName().toRawUTF8());
    bool ok = renderTake (take, F.w, F.h, rate, out, ff, [this, t0] (float p) {
        prog = p;
        double el = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        int left = p > 0.02f ? (int) (el / p * (1 - p)) : -1;
        std::lock_guard<std::mutex> g (mx);
        stat = "EXPORTING " + juce::String ((int) (p * 100)) + " %" + (left >= 0 ? "   ~" + juce::String (left / 60) + ":" + juce::String (left % 60).paddedLeft ('0', 2) + " LEFT" : juce::String());
        return ! threadShouldExit();
    }, err);
    std::lock_guard<std::mutex> g (mx);
    if (ok) { res = out; stat = "DONE: " + out.getFileName(); prog = 1; }
    else stat = "EXPORT FAILED: " + err;
    jv::logStep ("export %s %s", ok ? "ok" : "failed", err.toRawUTF8());
}
} // namespace jv
