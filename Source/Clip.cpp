/* JF VIZ Desktop (JJ DA PLUG): clips. MIT. */
#include "Clip.h"
#include "Log.h"
#include <juce_graphics/juce_graphics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <map>

namespace jv
{
/* ------------------------------------------------------------------ folders */
juce::File dataDir()
{
    auto env = juce::SystemStats::getEnvironmentVariable ("JFVIZ_DATA", {});
    if (env.isNotEmpty()) return juce::File (env);
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("JJ DA PLUG").getChildFile ("JF VIZ");
}
juce::File clipsDir() { return dataDir().getChildFile ("Clips"); }
juce::File cacheRoot() { return clipsDir().getChildFile (".jfviz"); }
// 1.3: exports go into the shared clip folder (JJ SYNC sends it to the MPCs), like JF VIZ 1.4 on the MPC
juce::File exportsDir() { return clipsDir().getChildFile ("JF VIZ EXPORT"); }

// The clip folder has one level of subfolders (BIT RIPPER, JF VIZ REC, JF VIZ EXPORT, THE PUBLISHER ...), kept the same on
// every device by JJ SYNC 1.1. ".jfviz" (the import cache) and other dot folders are not clip folders.
static juce::Array<juce::File> clipFiles()
{
    juce::Array<juce::File> all = clipsDir().findChildFiles (juce::File::findFiles, false);
    for (auto& d : clipsDir().findChildFiles (juce::File::findDirectories, false))
        if (! d.getFileName().startsWithChar ('.') && ! d.getFileName().endsWith (".jfclip"))
            all.addArray (d.findChildFiles (juce::File::findFiles, false));
    return all;
}
// made by JF VIZ (MPC or PC) or THE PUBLISHER: there to be sent and posted, not imported by itself
static bool ownVideo (const juce::String& n)
{
    return n.startsWith ("JF VIZ REC") || n.startsWith ("JF VIZ - SCREEN REC") || n.startsWith ("JF VIZ - EXPORT") || n.startsWith ("THE PUBLISHER")
           || n.startsWith ("JF VIZ ");
}
juce::File presetsDir() { return dataDir().getChildFile ("Presets"); }

static juce::String exeName (const char* n)
{
#if JUCE_WINDOWS
    return juce::String (n) + ".exe";
#else
    return n;
#endif
}

juce::File findFfmpeg()
{
    auto env = juce::SystemStats::getEnvironmentVariable ("JFVIZ_FFMPEG", {});
    if (env.isNotEmpty() && juce::File (env).existsAsFile()) return juce::File (env);
    auto mine = dataDir().getChildFile ("bin").getChildFile (exeName ("ffmpeg"));
    if (mine.existsAsFile()) return mine;
    juce::StringArray dirs;
    dirs.addTokens (juce::SystemStats::getEnvironmentVariable ("PATH", {}),
#if JUCE_WINDOWS
                    ";",
#else
                    ":",
#endif
                    "\"");
    dirs.addArray ({ "/opt/homebrew/bin", "/usr/local/bin", "/usr/bin", "C:\\ffmpeg\\bin" });
    for (auto& d : dirs)
    {
        if (d.trim().isEmpty() || ! juce::File::isAbsolutePath (d.trim())) continue;
        auto f = juce::File (d.trim()).getChildFile (exeName ("ffmpeg"));
        if (f.existsAsFile()) return f;
    }
    return {};
}

bool isVideoFile (const juce::File& f)
{
    return f.hasFileExtension ("mp4;mov;avi;mkv;webm;m4v;gif;mpg;mpeg;wmv;flv;3gp;ts");
}

/* ------------------------------------------------------------------ clip data */
ClipData::~ClipData() = default;

static bool readIndex (const juce::File& f, std::vector<std::pair<int64_t, int>>& offs)
{
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb) || mb.getSize() % 12 != 0) return false;
    offs.resize (mb.getSize() / 12);
    auto* p = static_cast<const uint8_t*> (mb.getData());
    for (size_t i = 0; i < offs.size(); i++)
    {
        int64_t o = 0;
        int32_t s = 0;
        memcpy (&o, p + i * 12, 8);
        memcpy (&s, p + i * 12 + 8, 4);
        offs[i] = { o, s };
    }
    return true;
}
static void scanMjpeg (const juce::File& f, std::vector<std::pair<int64_t, int>>& offs)
{
    offs.clear();
    juce::MemoryMappedFile m (f, juce::MemoryMappedFile::readOnly);
    auto* p = static_cast<const uint8_t*> (m.getData());
    int64_t n = (int64_t) m.getSize();
    int64_t start = -1;
    for (int64_t i = 0; i + 1 < n; i++)
    {
        if (p[i] != 0xff) continue;
        if (p[i + 1] == 0xd8 && i + 2 < n && p[i + 2] == 0xff && start < 0) start = i;
        else if (p[i + 1] == 0xd9 && start >= 0) { offs.push_back ({ start, (int) (i + 2 - start) }); start = -1; i++; }
    }
}
static void writeIndex (const juce::File& f, const std::vector<std::pair<int64_t, int>>& offs)
{
    juce::MemoryOutputStream os;
    for (auto& o : offs) { os.write (&o.first, 8); int32_t s = o.second; os.write (&s, 4); }
    f.replaceWithData (os.getData(), os.getDataSize());
}

std::shared_ptr<ClipData> ClipData::open (const juce::File& dir)
{
    auto info = juce::JSON::parse (dir.getChildFile ("info.json"));
    auto video = dir.getChildFile ("video.mjpg");
    if (! info.isObject() || ! video.existsAsFile()) return nullptr;
    auto c = std::shared_ptr<ClipData> (new ClipData());
    c->dir = dir;
    c->name = info["name"].toString();
    c->source = info["source"].toString();
    c->rate = juce::jlimit (1.0, 120.0, (double) info.getProperty ("fps", (double) IMPORT_FPS));
    c->scenes = (bool) info.getProperty ("scenes", true);
    if (! readIndex (dir.getChildFile ("index.bin"), c->offs) || c->offs.empty()) scanMjpeg (video, c->offs);
    if (c->offs.empty()) return nullptr;
    c->map = std::make_unique<juce::MemoryMappedFile> (video, juce::MemoryMappedFile::readOnly);
    if (c->map->getData() == nullptr) return nullptr;
    int64_t sz = (int64_t) c->map->getSize();
    c->offs.erase (std::remove_if (c->offs.begin(), c->offs.end(), [sz] (auto& o) { return o.first < 0 || o.second <= 0 || o.first + o.second > sz; }), c->offs.end());
    if (c->offs.empty()) return nullptr;
    if (auto* a = info["slices"].getArray())
        for (auto& s : *a) { int k = (int) s; if (k >= 0 && k < c->frames()) c->slc.push_back (k); }
    if (auto* a = info["cuts"].getArray())
        for (auto& s : *a) c->sceneCuts.push_back ((int) s);
    std::sort (c->slc.begin(), c->slc.end());
    c->slc.erase (std::unique (c->slc.begin(), c->slc.end()), c->slc.end());
    if (c->slc.empty()) c->slc.push_back (0);
    if (c->name.isEmpty()) c->name = dir.getFileName();
    return c;
}

bool ClipData::decode (int i, std::vector<uint32_t>& px, int& w, int& h) const
{
    if (i < 0 || i >= frames() || ! map) return false;
    auto* base = static_cast<const uint8_t*> (map->getData());
    auto img = juce::ImageFileFormat::loadFrom (base + offs[(size_t) i].first, (size_t) offs[(size_t) i].second);
    if (! img.isValid()) return false;
    img = img.convertedToFormat (juce::Image::ARGB);
    w = img.getWidth(); h = img.getHeight();
    px.resize ((size_t) (w * h));
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < h; y++)
    {
        auto* row = reinterpret_cast<const uint32_t*> (bd.getLinePointer (y));
        for (int x = 0; x < w; x++) px[(size_t) (y * w + x)] = row[x] | 0xff000000u;
    }
    return true;
}

/* ------------------------------------------------------------------ import */
juce::File ClipLibrary::cacheFor (const juce::File& f)
{
    auto base = f.getFileNameWithoutExtension().retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_ ").substring (0, 40).trim();
    if (base.isEmpty()) base = "clip";
    auto key = f.getFullPathName() + juce::String (f.getSize()) + juce::String (f.getLastModificationTime().toMilliseconds());
    return cacheRoot().getChildFile (base + "_" + juce::String::toHexString (key.hashCode64()).substring (0, 10));
}

/* AVI with MJPEG video (Bit Ripper's recordings, many cameras): read the frames and the PCM sound without ffmpeg */
static bool importAvi (const juce::File& src, const juce::File& tmp, juce::String& err, double& fps)
{
    juce::MemoryMappedFile m (src, juce::MemoryMappedFile::readOnly);
    auto* p = static_cast<const uint8_t*> (m.getData());
    int64_t n = (int64_t) m.getSize();
    if (! p || n < 12 || memcmp (p, "RIFF", 4) != 0 || memcmp (p + 8, "AVI ", 4) != 0) { err = "not an AVI"; return false; }
    auto u32 = [&] (int64_t o) -> uint32_t { uint32_t v; memcpy (&v, p + o, 4); return v; };
    auto u16 = [&] (int64_t o) -> uint16_t { uint16_t v; memcpy (&v, p + o, 2); return v; };
    juce::FileOutputStream vid (tmp.getChildFile ("video.mjpg"));
    if (! vid.openedOk()) { err = "cannot write"; return false; }
    juce::MemoryOutputStream pcm;
    int ach = 0, arate = 0, abits = 0, streamNo = 0, audioStream = -1, videoStream = -1;
    bool mjpeg = false;
    fps = IMPORT_FPS;
    int frames = 0;
    std::function<void (int64_t, int64_t)> walk = [&] (int64_t a, int64_t b) {
        while (a + 8 <= b)
        {
            uint32_t sz = u32 (a + 4);
            int64_t body = a + 8, end = body + sz;
            if (end > b) end = b;
            if (memcmp (p + a, "LIST", 4) == 0 && body + 4 <= end) walk (body + 4, end);
            else if (memcmp (p + a, "avih", 4) == 0 && sz >= 4) { uint32_t us = u32 (body); if (us > 0) fps = 1e6 / us; }
            else if (memcmp (p + a, "strh", 4) == 0 && sz >= 8)
            {
                if (memcmp (p + body, "vids", 4) == 0)
                {
                    videoStream = streamNo;
                    char h[5] = {}; memcpy (h, p + body + 4, 4);
                    juce::String hs (h);
                    mjpeg = hs.equalsIgnoreCase ("MJPG") || hs.isEmpty() || hs.equalsIgnoreCase ("jpeg") || hs.equalsIgnoreCase ("AVRn");
                    if (sz >= 28) { uint32_t scale = u32 (body + 20), rate = u32 (body + 24); if (scale > 0 && rate > 0) fps = rate / (double) scale; }
                }
                else if (memcmp (p + body, "auds", 4) == 0) audioStream = streamNo;
                streamNo++;
            }
            else if (memcmp (p + a, "strf", 4) == 0 && audioStream == streamNo - 1 && sz >= 16 && ach == 0)
            {
                if (u16 (body) == 1) { ach = u16 (body + 2); arate = (int) u32 (body + 4); abits = u16 (body + 14); }
            }
            else if (sz > 0 && p[a] >= '0' && p[a] <= '9' && p[a + 1] >= '0' && p[a + 1] <= '9')
            {
                int sn = (p[a] - '0') * 10 + (p[a + 1] - '0');
                if (sn == videoStream && (p[a + 2] == 'd') && sz > 4 && p[body] == 0xff && p[body + 1] == 0xd8)
                {
                    vid.write (p + body, sz);
                    frames++;
                }
                else if (sn == audioStream && p[a + 2] == 'w' && p[a + 3] == 'b') pcm.write (p + body, sz);
            }
            a = body + sz + (sz & 1);
        }
    };
    walk (12, n);
    vid.flush();
    if (! mjpeg || frames == 0) { err = "this AVI is not MJPEG (needs ffmpeg)"; return false; }
    if (ach > 0 && arate > 0 && abits == 16 && pcm.getDataSize() > 0)
    {
        juce::WavAudioFormat wav;
        auto f = tmp.getChildFile ("audio.wav");
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        if (os)
        {
            auto opts = juce::AudioFormatWriterOptions().withSampleRate (arate).withNumChannels (ach).withBitsPerSample (16);
            if (auto w = wav.createWriterFor (os, opts))
            {
                int fr = (int) (pcm.getDataSize() / (size_t) (2 * ach));
                juce::AudioBuffer<float> b (ach, fr);
                auto* s = static_cast<const int16_t*> (pcm.getData());
                for (int i = 0; i < fr; i++)
                    for (int c = 0; c < ach; c++) b.setSample (c, i, s[i * ach + c] / 32768.0f);
                w->writeFromAudioSampleBuffer (b, 0, fr);
            }
        }
    }
    return true;
}

static bool runFfmpeg (const juce::File& ff, const juce::StringArray& args, std::atomic<float>* progress, double& duration, juce::String& tail)
{
    juce::ChildProcess cp;
    juce::StringArray a;
    a.add (ff.getFullPathName());
    a.addArray (args);
    if (! cp.start (a, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr)) { tail = "ffmpeg did not start"; return false; }
    juce::String buf;
    char b[4096];
    for (;;)
    {
        int got = cp.readProcessOutput (b, sizeof b);
        if (got > 0)
        {
            buf += juce::String::fromUTF8 (b, got);
            if (duration <= 0)
            {
                int k = buf.indexOf ("Duration: ");
                if (k >= 0 && buf.length() > k + 21)
                {
                    auto t = buf.substring (k + 10, k + 21);
                    duration = t.substring (0, 2).getIntValue() * 3600.0 + t.substring (3, 5).getIntValue() * 60.0 + t.substring (6).getDoubleValue();
                }
            }
            int tk = buf.lastIndexOf ("time=");
            if (tk >= 0 && duration > 0 && progress)
            {
                auto t = buf.substring (tk + 5, tk + 16);
                double s = t.substring (0, 2).getIntValue() * 3600.0 + t.substring (3, 5).getIntValue() * 60.0 + t.substring (6).getDoubleValue();
                progress->store ((float) juce::jlimit (0.0, 1.0, s / juce::jmin (duration, 600.0)));
            }
            if (buf.length() > 20000) buf = buf.substring (buf.length() - 4000);
        }
        else if (! cp.isRunning()) break;
        else juce::Thread::sleep (20);
    }
    tail = buf.substring (juce::jmax (0, buf.length() - 600));
    return cp.getExitCode() == 0;
}

/* scene cuts from small luma pictures of every frame; strongest first */
static std::vector<int> findCuts (const ClipData& c, std::atomic<float>* progress)
{
    std::vector<std::pair<float, int>> cand;
    std::vector<uint32_t> px;
    std::vector<float> prev, curL (32 * 20);
    std::vector<float> diffs;
    int w = 0, h = 0;
    for (int i = 0; i < c.frames(); i++)
    {
        if (progress && (i & 15) == 0) progress->store (0.85f + 0.14f * i / std::max (1, c.frames()));
        if (! c.decode (i, px, w, h)) continue;
        for (int gy = 0; gy < 20; gy++)
            for (int gx = 0; gx < 32; gx++)
            {
                uint32_t q = px[(size_t) ((gy * h / 20 + h / 40) * w + gx * w / 32 + w / 64)];
                curL[(size_t) (gy * 32 + gx)] = 0.3f * ((q >> 16) & 255) + 0.59f * ((q >> 8) & 255) + 0.11f * (q & 255);
            }
        if (! prev.empty())
        {
            float d = 0;
            for (size_t k = 0; k < curL.size(); k++) d += std::fabs (curL[k] - prev[k]);
            d /= (float) curL.size();
            float avg = 0;
            int nAvg = 0;
            for (int k = (int) diffs.size() - 1; k >= 0 && nAvg < 12; k--, nAvg++) avg += diffs[(size_t) k];
            avg = nAvg ? avg / nAvg : d;
            if (d > 22 && d > avg * 2.5f) cand.push_back ({ d, i });
            diffs.push_back (d);
        }
        prev = curL;
    }
    std::sort (cand.begin(), cand.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    std::vector<int> cuts;
    int gap = (int) (c.fps() * 0.4);
    for (auto& cd : cand)
    {
        bool near = false;
        for (int k : cuts) near |= std::abs (k - cd.second) < gap;
        if (! near) cuts.push_back (cd.second);
    }
    return cuts;
}

static std::vector<int> makeSlices (int frames, const std::vector<int>& cuts, bool scenes)
{
    std::vector<int> s;
    if (scenes && cuts.size() >= 1)
    {
        s.push_back (0);
        for (size_t i = 0; i < cuts.size() && s.size() < (size_t) MAX_SLICES; i++) s.push_back (cuts[i]);
        std::sort (s.begin(), s.end());
    }
    else
    {
        int n = std::min (MAX_SLICES, std::max (1, frames));
        for (int i = 0; i < n; i++) s.push_back ((int) ((int64_t) frames * i / n));
    }
    return s;
}

static void writeInfo (const juce::File& dir, const juce::String& name, const juce::String& source, double fps, bool scenes,
                       const std::vector<int>& slices, const std::vector<int>& cuts, int frames)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("name", name);
    o->setProperty ("source", source);
    o->setProperty ("fps", fps);
    o->setProperty ("frames", frames);
    o->setProperty ("scenes", scenes);
    juce::Array<juce::var> a, b;
    for (int s : slices) a.add (s);
    for (int s : cuts) b.add (s);
    o->setProperty ("slices", a);
    o->setProperty ("cuts", b);
    dir.getChildFile ("info.json").replaceWithText (juce::JSON::toString (juce::var (o)));
}

bool ClipLibrary::importNow (const juce::File& src, const juce::File& ff, juce::String& err, std::atomic<float>* progress)
{
    if (! src.existsAsFile()) { err = "file not found"; return false; }
    auto dest = cacheFor (src);
    auto tmp = dest.getSiblingFile (dest.getFileName() + ".part");
    tmp.deleteRecursively();
    if (! tmp.createDirectory()) { err = "cannot create the cache folder"; return false; }
    if (progress) progress->store (0.02f);
    double fps = IMPORT_FPS;
    bool ok = false;
    jv::logStep ("clip import: %s (ffmpeg %s)", src.getFullPathName().toRawUTF8(), ff.exists() ? ff.getFullPathName().toRawUTF8() : "none");
    if (ff.existsAsFile())
    {
        double dur = 0;
        juce::String tail;
        ok = runFfmpeg (ff, { "-hide_banner", "-nostdin", "-y", "-i", src.getFullPathName(), "-t", "600", "-an", "-vf",
                              juce::String ("fps=") + juce::String (IMPORT_FPS) + ",scale=" + juce::String (IMPORT_W) + ":" + juce::String (IMPORT_H)
                                  + ":force_original_aspect_ratio=increase,crop=" + juce::String (IMPORT_W) + ":" + juce::String (IMPORT_H),
                              "-q:v", "4", "-f", "mjpeg", tmp.getChildFile ("video.mjpg").getFullPathName() }, progress, dur, tail);
        if (! ok) err = "ffmpeg could not read the video: " + tail.fromLastOccurrenceOf ("\n", false, false).trim().substring (0, 120);
        if (ok)
        {
            double d2 = 0;
            juce::String t2;
            runFfmpeg (ff, { "-hide_banner", "-nostdin", "-y", "-i", src.getFullPathName(), "-t", "600", "-vn", "-ac", "2", "-ar", "44100",
                             "-c:a", "pcm_s16le", tmp.getChildFile ("audio.wav").getFullPathName() }, nullptr, d2, t2);
        }
    }
    else if (src.hasFileExtension ("avi"))
        ok = importAvi (src, tmp, err, fps);
    else err = "ffmpeg is needed for this file (CLIPS: INSTALL FFMPEG)";
    if (ok)
    {
        std::vector<std::pair<int64_t, int>> offs;
        scanMjpeg (tmp.getChildFile ("video.mjpg"), offs);
        if (offs.empty()) { ok = false; err = "no frames in the video"; }
        else
        {
            writeIndex (tmp.getChildFile ("index.bin"), offs);
            writeInfo (tmp, src.getFileNameWithoutExtension(), src.getFullPathName(), fps, true, { 0 }, {}, (int) offs.size());
            std::vector<int> cuts;
            if (auto c = ClipData::open (tmp)) cuts = findCuts (*c, progress);
            writeInfo (tmp, src.getFileNameWithoutExtension(), src.getFullPathName(), fps, true, makeSlices ((int) offs.size(), cuts, true), cuts, (int) offs.size());
        }
    }
    if (! ok) { tmp.deleteRecursively(); jv::logStep ("clip import failed: %s", err.toRawUTF8()); return false; }
    dest.deleteRecursively();
    if (! tmp.moveFileTo (dest)) { err = "cannot finish the cache folder"; tmp.deleteRecursively(); return false; }
    if (progress) progress->store (1.0f);
    jv::logStep ("clip import ok: %s", dest.getFullPathName().toRawUTF8());
    return true;
}

bool ClipLibrary::resliceCache (const juce::File& dir, bool scenes)
{
    auto info = juce::JSON::parse (dir.getChildFile ("info.json"));
    if (! info.isObject()) return false;
    std::vector<int> cuts;
    if (auto* a = info["cuts"].getArray()) for (auto& s : *a) cuts.push_back ((int) s);
    int frames = (int) info["frames"];
    if (frames <= 0) { if (auto c = ClipData::open (dir)) frames = c->frames(); }
    writeInfo (dir, info["name"].toString(), info["source"].toString(), (double) info.getProperty ("fps", (double) IMPORT_FPS), scenes,
               makeSlices (frames, cuts, scenes), cuts, frames);
    return true;
}

/* ------------------------------------------------------------------ library */
ClipLibrary::ClipLibrary() : juce::Thread ("JF VIZ clips")
{
    startThread (juce::Thread::Priority::low);
}
ClipLibrary::~ClipLibrary() { stopThread (8000); }

std::vector<ClipLibrary::Item> ClipLibrary::list()
{
    std::vector<Item> out;
    std::map<juce::String, bool> inFolder;
    juce::ScopedLock g (lock);
    for (auto& f : clipFiles())
    {
        if (! isVideoFile (f) || f.getFileName().startsWithChar ('.')) continue;
        Item it;
        it.file = f;
        it.name = f.getFileNameWithoutExtension();
        it.imported = cacheFor (f).getChildFile ("info.json").existsAsFile();
        it.importing = current == f.getFullPathName() || queue.contains (f);
        auto fl = failed.find (f.getFullPathName());
        if (fl != failed.end()) { it.failed = true; it.err = fl->second; }
        inFolder[f.getFullPathName()] = true;
        out.push_back (it);
    }
    for (auto& d : cacheRoot().findChildFiles (juce::File::findDirectories, false))
    {
        if (d.getFileName().endsWith (".part")) continue;
        auto info = juce::JSON::parse (d.getChildFile ("info.json"));
        if (! info.isObject()) continue;
        juce::File src (info["source"].toString());
        if (inFolder.count (src.getFullPathName())) continue;
        if (src.existsAsFile() && cacheFor (src) != d) continue;   // an old cache of a file that changed
        Item it;
        it.file = src;
        it.name = info["name"].toString();
        it.imported = true;
        out.push_back (it);
    }
    for (auto& f : queue)
        if (! inFolder.count (f.getFullPathName()) && ! cacheFor (f).getChildFile ("info.json").existsAsFile())
        {
            Item it; it.file = f; it.name = f.getFileNameWithoutExtension(); it.importing = true;
            out.push_back (it);
        }
    std::sort (out.begin(), out.end(), [] (const Item& a, const Item& b) { return a.name.compareNatural (b.name) < 0; });
    return out;
}

void ClipLibrary::rescan()
{
    clipsDir().createDirectory();
    if (! autoImport.load()) return;
    juce::ScopedLock g (lock);
    for (auto& f : clipFiles())
    {
        if (! isVideoFile (f) || f.getFileName().startsWithChar ('.')) continue;   // xyz.avi.part is not a video yet
        if (ownVideo (f.getFileName())) continue;   // tap to import one anyway
        auto key = f.getFullPathName();
        if (failed.count (key) || queue.contains (f) || current == key) continue;
        if (cacheFor (f).getChildFile ("info.json").existsAsFile()) continue;
        int64_t sz = f.getSize();
        auto s = seen.find (key);
        if (s == seen.end() || s->second != sz) { seen[key] = sz; continue; }   // still being written: wait for the next look
        queue.add (f);
    }
    if (! queue.isEmpty()) notify();
}

void ClipLibrary::import (const juce::File& f)
{
    juce::ScopedLock g (lock);
    failed.erase (f.getFullPathName());
    if (! queue.contains (f)) queue.add (f);
    notify();
}

juce::String ClipLibrary::status() const
{
    juce::ScopedLock g (lock);
    return stat;
}

void ClipLibrary::installFfmpeg()
{
    juce::ScopedLock g (lock);
    wantFf = true;
    notify();
}

void ClipLibrary::ffmpegJob()
{
    ffBusy = true;
    auto bin = dataDir().getChildFile ("bin");
    bin.createDirectory();
    juce::String url;
#if JUCE_WINDOWS
    url = "https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip";
#elif JUCE_MAC
    url = "https://evermeet.cx/ffmpeg/getrelease/zip";
#endif
    auto setStat = [this] (const juce::String& s) { juce::ScopedLock g (lock); stat = s; };
    if (url.isEmpty()) { setStat ("Linux: install ffmpeg with your package manager (sudo apt install ffmpeg)"); ffBusy = false; return; }
    setStat ("DOWNLOADING FFMPEG ...");
    auto zip = bin.getChildFile ("ffmpeg-download.zip");
    zip.deleteFile();
    bool ok = false;
    {
        auto st = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                         .withConnectionTimeoutMs (20000).withNumRedirectsToFollow (10));
        if (st)
        {
            juce::FileOutputStream os (zip);
            int64_t total = st->getTotalLength(), got = 0;
            char b[65536];
            while (! threadShouldExit())
            {
                int n = st->read (b, sizeof b);
                if (n <= 0) break;
                os.write (b, (size_t) n);
                got += n;
                if (total > 0) prog = (float) got / (float) total;
                if ((got & 0xfffff) < 65536) setStat ("DOWNLOADING FFMPEG " + juce::String (got / 1048576) + " MB");
            }
            os.flush();
            ok = got > 1000000 && ! threadShouldExit();
        }
    }
    if (ok)
    {
        juce::ZipFile z (zip);
        ok = false;
        for (int i = 0; i < z.getNumEntries(); i++)
        {
            auto* e = z.getEntry (i);
            if (e->filename.endsWithIgnoreCase (exeName ("ffmpeg")) && ! e->filename.endsWithChar ('/'))
            {
                std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (i));
                auto dst = bin.getChildFile (exeName ("ffmpeg"));
                dst.deleteFile();
                juce::FileOutputStream os (dst);
                if (in && os.openedOk()) { os.writeFromInputStream (*in, -1); os.flush(); ok = true; }
#if ! JUCE_WINDOWS
                dst.setExecutePermission (true);
#endif
                break;
            }
        }
    }
    zip.deleteFile();
    setStat (ok ? "FFMPEG READY" : "FFMPEG DOWNLOAD FAILED - put ffmpeg into " + bin.getFullPathName());
    jv::logStep ("ffmpeg install: %s", ok ? "ok" : "failed");
    ffBusy = false;
}

void ClipLibrary::run()
{
    while (! threadShouldExit())
    {
        juce::File next;
        bool ffJob = false;
        {
            juce::ScopedLock g (lock);
            if (wantFf) { wantFf = false; ffJob = true; }
            else if (! queue.isEmpty()) { next = queue.removeAndReturn (0); current = next.getFullPathName(); }
        }
        if (ffJob) { ffmpegJob(); continue; }
        if (next == juce::File()) { wait (500); continue; }
        working = true;
        prog = 0;
        { juce::ScopedLock g (lock); stat = "IMPORTING " + next.getFileName().toUpperCase(); }
        juce::String err;
        bool ok = importNow (next, findFfmpeg(), err, &prog);
        {
            juce::ScopedLock g (lock);
            current = {};
            if (! ok) failed[next.getFullPathName()] = err;
            stat = ok ? "IMPORTED " + next.getFileName().toUpperCase() : "IMPORT FAILED: " + err;
        }
        working = false;
    }
}
} // namespace jv
