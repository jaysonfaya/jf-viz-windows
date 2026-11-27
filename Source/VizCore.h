/* JF VIZ Desktop (JJ DA PLUG): one plug-in instance's brain. Owns the analyser (fed by the audio thread), the engine and the
 * render thread, the presets, pads/LEARN, clips, REC and EXPORT. The editor only talks to this class. MIT. */
#pragma once
#include "Analyzer.h"
#include "Clip.h"
#include "Recorder.h"
#include "VizEngine.h"
#include "PadBus.h"
#include <juce_graphics/juce_graphics.h>
#include <functional>
#include <mutex>

namespace jv
{
enum Quality { Q_AUTO, Q_ECO, Q_STD, Q_HIGH, Q_ULTRA, NUM_QUALITY };
extern const char* const QUALITY_NAMES[NUM_QUALITY];

struct PresetEntry
{
    preset_t p;
    bool user = false;
    juce::File file;
    juce::String name() const { return juce::String::fromUTF8 (p.name); }
    juce::String category() const { return user ? juce::String ("USER") : juce::String (categoryName (p.cat + 1)); }
};

class Core : private juce::Thread
{
public:
    /* macros: the host's parameters (read every frame); setPresetParam: asks the processor to move the PRESET parameter */
    Core (std::atomic<float>* const* macroParams, std::function<void (float)> setPresetParam);
    ~Core() override;

    /* ---- audio thread */
    void prepare (double sampleRate);
    void audio (const float* const* ch, int numCh, int n);
    void transport (double ppq, double bpm, bool playing) { an.setTransport (ppq, bpm, playing); }
    void midiNote (int channel, int note, float vel);   // note on (vel > 0), note off (vel 0)

    /* ---- picture (message thread) */
    void addViewer() { viewers++; notify(); }
    void removeViewer() { viewers--; }
    template <typename F> void withFrame (F&& f) { std::lock_guard<std::mutex> g (frameMx); f (front); }
    uint64_t frameNumber() const { return frameNo.load(); }
    float fps() const { return measuredFps.load(); }
    float renderMs() const { return msAvg.load(); }
    int renderWidth() const { return rw.load(); }
    void setQuality (int q) { quality = juce::jlimit (0, NUM_QUALITY - 1, q); }
    int getQuality() const { return quality.load(); }
    void setTargetFps (int f) { targetFps = f >= 60 ? 60 : 30; }
    int getTargetFps() const { return targetFps.load(); }

    /* ---- presets */
    const std::vector<PresetEntry>& presets() const { return list; }   // factory first, then user; message thread
    int numFactory() const { return nFactory; }
    void selectPreset (int index);              // factory: through the PRESET parameter; user: directly
    void nextPreset (int dir);
    void randomPreset();
    int currentIndex() const { return curIndex.load(); }
    juce::String currentName() const;
    bool presetEdited() const { return edited.load(); }
    preset_t getPreset();
    void editField (const char* key, const juce::String& value);   // EDIT/FX tabs: "zoom", "L2.size" ...
    void editLayer (int layer, const std::function<void (layer_t&)>& f);   // copy/paste/clear
    bool saveUserPreset (const juce::String& name);            // returns false if the name is empty
    bool deleteUserPreset (int index);
    void reloadUserPresets();
    void setCategory (const juce::String& c);                   // the browser's category = the PRESETS pad bank
    juce::String getCategory() const;

    /* ---- macros (for the full-screen overlay) */
    int lastMacroMoved (float& value, double& when) const;

    /* ---- pads */
    void padFromUi (int pad, float vel = 1.0f);
    void setPadMode (int m);
    int getPadMode() const { return padMode.load(); }
    void startLearn (int onlyPad = -1);   // -1: pads 1..16 one after the other
    void stopLearn();
    void clearMap();
    int learning() const { return learnPad.load(); }   // -1 if not learning
    juce::String padStatus() const;
    juce::String padLabel (int pad) const;             // "CH 10 NOTE 37" or "NOTE 36"
    float padFlash (int pad) const;                    // 0..1 for the grid
    int padPage = 0;

    /* ---- clips */
    ClipLibrary& clips() { return *lib; }
    void setClip (const juce::File& cacheDir);   // empty: no clip
    juce::File clipDir() const;
    std::shared_ptr<const ClipData> clip();
    void setChop (int mode);                     // 0 scenes, 1 16 equal, 2 8 equal, 3 4 equal
    void clipSetting (const char* key, const juce::String& value);   // cl_mode, cl_over, cl_speed, cl_opacity, cl_rev, cl_hold
    vstate_t stateCopy();
    void clipJump (int slice);
    /* 1.4: several clips on the pads, every pad its own clip with start/end */
    void picksToPads (const juce::Array<juce::File>& cacheDirs, int firstPad);   // pick k goes to pad firstPad+k
    void setPadClip (int pad, const juce::File& cacheDir);   // empty: the pad plays nothing
    void setPadRange (int pad, int startFrame, int endFrame);
    void setPadFx (int pad, int slot, int fx);                // slot 0/1; fx: -1 none, 0..15 FX_NAMES, 16.. NEXT/PREV/RANDOM PRESET
    std::shared_ptr<const ClipData> bankClip (int b);
    juce::File bankDir (int b) const { return b >= 0 && b < NSLICE ? bankDirs[b] : juce::File(); }
    int clipSlice() { std::lock_guard<std::mutex> g (engMx); return eng.playingSlice(); }
    int numSlices() { std::lock_guard<std::mutex> g (engMx); return eng.state().nslices; }

    /* ---- view */
    void setHold (bool);
    void setBlack (bool);
    bool hold() const { return holdOn.load(); }
    bool black() const { return blackOn.load(); }

    /* ---- REC / EXPORT */
    bool startRec();
    void stopRec();
    bool recording() const { return rec.recording(); }
    double recSeconds() const { return rec.seconds(); }
    juce::File lastTake() const { return rec.lastTake(); }
    Exporter& exporter() { return exp; }

    /* ---- state */
    juce::var getState();
    void setState (const juce::var&);
    float macroValue (int i) const { return macroParams[i] ? macroParams[i]->load() : macroDefault (i); }
    float analyserLevel() const { return levelNow.load(); }
    float hitFlash (int src) const;   // kick/snare/hats lamps

private:
    std::atomic<float>* macroParams[NUM_MACROS];
    std::function<void (float)> setPresetParam;
    Analyzer an;
    Engine eng;
    std::mutex engMx, frameMx;
    juce::Image front, back;
    std::atomic<uint64_t> frameNo { 0 };
    std::atomic<int> viewers { 0 }, quality { Q_AUTO }, targetFps { 60 }, rw { 0 };
    std::atomic<float> measuredFps { 0 }, msAvg { 0 }, levelNow { 0 };
    int autoLevel = Q_HIGH, slowFrames = 0, fastFrames = 0;
    std::atomic<double> sr { 48000 };

    std::vector<PresetEntry> list;
    int nFactory = 0;
    std::atomic<int> curIndex { 0 };
    std::atomic<bool> edited { false };
    float lastPresetParam = -1;
    std::string curName = "INIT";
    float lastMacros[NUM_MACROS];
    std::atomic<int> movedMacro { -1 };
    std::atomic<float> movedValue { 0 };
    std::atomic<double> movedAt { 0 };

    /* pads: the audio thread pushes notes, the render thread handles them */
    struct Note { int ch, note; float vel; };
    juce::AbstractFifo fifo { 256 };
    Note notes[256];
    struct Map { int ch = -1, note = -1; };
    Map padMap[NUM_PADS];
    padbus::Reader bus;
    bool busSeen = false;
    int pullBus (Note* out, int max);   // render thread: notes from JF VIZ PADS
    std::atomic<int> padMode { PM_FX }, learnPad { -1 };
    int lastNoteFor[NUM_PADS] = {};
    bool learnOne = false;
    int lastLearnNote = -1;
    double lastLearnAt = 0;
    juce::String padStat, bankCategory = "INIT";
    double padHitAt[NUM_PADS] = {};
    mutable std::mutex padMx;

    juce::SharedResourcePointer<ClipLibrary> lib;
    juce::File curClip;
    juce::File bankDirs[NSLICE];
    int bankFor (const juce::File& dir, std::shared_ptr<ClipData>* opened);   // engMx held; -1 if it can't be opened
    void logPads();                                                           // engMx held
    void restoreBanks (const juce::var& banks, const vstate_t& padsFrom);     // engMx held
    double lastScan = 0;
    std::atomic<bool> holdOn { false }, blackOn { false };
    Recorder rec;
    Exporter exp;
    double lastEditLog = 0;
    bool editPending = false;
    double hitAt[3] = {};
    uint32_t seenHits[3] = {};

    void run() override;
    void frame (float dt);
    void handleNote (const Note& n);
    void triggerPad (int pad, float vel);   // render thread, engMx held
    void loadIndex (int i);                 // engMx held
    void logEvent (const char* type, std::function<void (juce::DynamicObject&)> fill = {});
    juce::var startInfo();
    void sizeFor (int level, int& w, int& h) const;
};
} // namespace jv
