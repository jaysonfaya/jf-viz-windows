/* JF VIZ Desktop (JJ DA PLUG): video clips. A clip is imported once into a cache: an MJPEG stream (640x400, 30 fps) with a frame
 * index, its sound as a WAV and up to 16 slices (scene cuts or equal parts). Sources: any video ffmpeg can read, and AVI files
 * with MJPEG video (Bit Ripper's recordings) even without ffmpeg. MIT. */
#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace jv
{
constexpr int IMPORT_W = 640, IMPORT_H = 400, IMPORT_FPS = 30, MAX_SLICES = 16;

class ClipData
{
public:
    ~ClipData();
    static std::shared_ptr<ClipData> open (const juce::File& cacheDir);   // nullptr if not imported (or broken)
    int frames() const { return (int) offs.size(); }
    double fps() const { return rate; }
    double seconds() const { return frames() / rate; }
    const std::vector<int>& slices() const { return slc; }
    juce::String name, source;
    juce::File dir;
    bool decode (int i, std::vector<uint32_t>& px, int& w, int& h) const;   // thread safe
    bool scenes = true;   // slices from scene cuts (else equal)
    std::vector<int> sceneCuts;   // every cut found, strongest first
private:
    std::unique_ptr<juce::MemoryMappedFile> map;
    std::vector<std::pair<int64_t, int>> offs;
    std::vector<int> slc;
    double rate = IMPORT_FPS;
    friend class ClipLibrary;
};

/* where things go, and ffmpeg */
juce::File dataDir();            // Documents/JJ DA PLUG/JF VIZ
juce::File clipsDir();           // .../Clips (put videos here)
juce::File cacheRoot();          // .../Clips/.jfviz
juce::File exportsDir();
juce::File presetsDir();
juce::File findFfmpeg();         // empty if none
bool isVideoFile (const juce::File&);

/* imports and lists the clips; import runs on its own thread */
class ClipLibrary : private juce::Thread
{
public:
    ClipLibrary();
    ~ClipLibrary() override;

    struct Item { juce::File file; juce::String name; bool imported = false, importing = false, failed = false; juce::String err; };
    std::vector<Item> list();                 // the files in the Clips folder (and imported ones from elsewhere)
    void rescan();                            // read the folder again (cheap), auto-import new files if on
    void import (const juce::File& f);        // queue
    bool busy() const { return working.load(); }
    juce::String status() const;
    float progress() const { return prog.load(); }
    std::atomic<bool> autoImport { true };
    static juce::File cacheFor (const juce::File& f);
    static bool resliceCache (const juce::File& cacheDir, bool scenes);   // rewrite the slices
    /* direct use (tests, the import thread) */
    static bool importNow (const juce::File& src, const juce::File& ffmpeg, juce::String& err, std::atomic<float>* progress = nullptr);
    void installFfmpeg();                     // download on Windows/macOS (background)
    bool ffmpegBusy() const { return ffBusy.load(); }

private:
    void run() override;
    juce::CriticalSection lock;
    juce::Array<juce::File> queue, extra;
    std::map<juce::String, juce::String> failed;
    juce::String current, stat;
    std::atomic<bool> working { false }, ffBusy { false };
    std::atomic<float> prog { 0 };
    std::map<juce::String, int64_t> seen;
    void ffmpegJob();
    bool wantFf = false;
};
} // namespace jv
