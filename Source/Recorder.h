/* JF VIZ Desktop (JJ DA PLUG): REC and EXPORT.
 * REC writes a "take": the sound (WAV), the preset, macros and clip at the start, and everything that happened on the way
 * (pads, preset changes, macro moves). EXPORT renders the take again, frame by frame in full quality, at any size:
 * MP4 (H.264 + AAC) when ffmpeg is there, else AVI (MJPEG + PCM). MIT. */
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <mutex>

namespace jv
{
struct ExportFormat { const char* name; int w, h; };
constexpr int NUM_EXPORT_FORMATS = 5;
extern const ExportFormat EXPORT_FORMATS[NUM_EXPORT_FORMATS];
juce::File takesDir();

class Recorder
{
public:
    Recorder();
    ~Recorder();
    /* message/render thread */
    bool start (double sampleRate, const juce::var& startInfo);   // startInfo: preset, macros, clip ...
    void stop();
    bool recording() const { return rec.load(); }
    double seconds() const { return written.load() / sr; }
    void event (const juce::var& e);   // adds "t" (seconds since the start)
    juce::File lastTake() const;
    /* audio thread: never blocks (skips the block if the recorder is being started or stopped) */
    void audio (const float* const* ch, int numCh, int n);
private:
    juce::TimeSliceThread writerThread { "JF VIZ rec" };
    juce::SpinLock audioLock;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
    std::atomic<bool> rec { false };
    std::atomic<int64_t> written { 0 };
    double sr = 48000;
    std::mutex evMx;
    juce::Array<juce::var> events;
    juce::var info;
    juce::File dir, last;
};

class Exporter : private juce::Thread
{
public:
    Exporter();
    ~Exporter() override;
    bool start (const juce::File& take, int format, int fps);
    void cancel() { signalThreadShouldExit(); }
    bool busy() const { return isThreadRunning(); }
    float progress() const { return prog.load(); }
    juce::String status() const { std::lock_guard<std::mutex> g (mx); return stat; }
    juce::File result() const { std::lock_guard<std::mutex> g (mx); return res; }
    /* for the test: render without a thread */
    static bool renderTake (const juce::File& take, int w, int h, int fps, const juce::File& outFile, const juce::File& ffmpeg,
                            std::function<bool (float)> progress, juce::String& err);
private:
    void run() override;
    juce::File take;
    int fmt = 0, rate = 30;
    std::atomic<float> prog { 0 };
    mutable std::mutex mx;
    juce::String stat;
    juce::File res;
};
} // namespace jv
