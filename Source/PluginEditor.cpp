/* JF VIZ Desktop (JJ DA PLUG): the editor. MIT. */
#include "PluginEditor.h"
#include "Log.h"

using namespace jv;

class JFVizEditor::Content : public juce::Component
{
public:
    Content (JFVizProcessor& p, JFVizEditor& ed)
        : ctx { p, p.core(), [&ed] (int i) { ed.showTab (i); }, [&ed] { ed.toggleFullScreen(); } }
    {
        for (int i = 0; i < NUM_TABS; i++)
        {
            auto* b = tabBtn.add (new Btn (TAB_NAMES[i], [&ed, i] { ed.showTab (i); }));
            addAndMakeVisible (b);
            tabs.push_back (makeTab (i, ctx));
            addChildComponent (*tabs.back());
        }
        addAndMakeVisible (fullB);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        /* header */
        g.setGradientFill (neon ({ 18, 10, 190, 50 }));
        g.setFont (bebas (54));
        g.drawText ("JF VIZ", 18, 6, 220, 58, juce::Justification::left);
        g.setColour (col::ink);
        g.setFont (bebas (30));
        auto name = ctx.core.currentName() + (ctx.core.presetEdited() ? " *" : "");
        g.drawFittedText (name, 250, 10, 560, 50, juce::Justification::centredLeft, 1);
        const char* lamps[] = { "KICK", "SNARE", "HATS" };
        for (int i = 0; i < 3; i++)
        {
            float f = ctx.core.hitFlash (i);
            auto r = juce::Rectangle<float> (830.0f + i * 82, 20, 74, 30);
            g.setColour (col::panel2);
            g.fillRoundedRectangle (r, 6);
            if (f > 0) { g.setColour ((i == 0 ? col::mag : i == 1 ? col::cyan : col::gold).withAlpha (f)); g.fillRoundedRectangle (r, 6); }
            g.setColour (f > 0.3f ? juce::Colours::white : col::dim);
            g.setFont (bebas (18));
            g.drawText (lamps[i], r.toNearestInt(), juce::Justification::centred);
        }
        g.setColour (col::line);
        g.fillRect (0, 68, W, 1);
        /* status */
        g.setColour (col::panel);
        g.fillRect (0, H - 30, W, 30);
        g.setColour (col::ink);
        g.setFont (bebas (19));
        g.drawFittedText (status, 16, H - 30, W - 360, 30, juce::Justification::centredLeft, 1);
        g.setColour (col::dim);
        g.drawText (juce::String (juce::roundToInt (ctx.core.fps())) + " FPS   " + juce::String (QUALITY_NAMES[ctx.core.getQuality()]) + " " + juce::String (ctx.core.renderWidth())
                        + (ctx.core.recording() ? "   REC " + juce::String ((int) ctx.core.recSeconds()) + " S" : juce::String()),
                    W - 340, H - 30, 324, 30, juce::Justification::centredRight);
    }
    void resized() override
    {
        int w = (W - 32 - 180) / NUM_TABS;
        for (int i = 0; i < NUM_TABS; i++) tabBtn[i]->setBounds (16 + i * w, 76, w - 6, 42);
        fullB.setBounds (W - 196, 76, 180, 42);
        for (auto& t : tabs) t->setBounds (0, 126, W, 642);
    }
    void show (int i)
    {
        cur = juce::jlimit (0, NUM_TABS - 1, i);
        for (int k = 0; k < NUM_TABS; k++) { tabs[(size_t) k]->setVisible (k == cur); tabBtn[k]->setOn (k == cur); }
        tabs[(size_t) cur]->refresh();
    }
    void tick (bool slow)
    {
        tabs[(size_t) cur]->syncViews();
        if (! slow) return;
        tabs[(size_t) cur]->refresh();
        auto& ex = ctx.core.exporter();
        juce::String st = ex.busy() ? ex.status() : ctx.core.clips().busy() ? ctx.core.clips().status() + "  " + juce::String ((int) (ctx.core.clips().progress() * 100)) + " %"
                                                                           : ctx.core.padStatus();
        status = st;
        repaint (0, 0, W, 68);
        repaint (0, H - 30, W, 30);
    }
    int cur = 0;
    Ctx ctx;
private:
    juce::OwnedArray<Btn> tabBtn;
    std::vector<std::unique_ptr<Tab>> tabs;
    Btn fullB { "FULL SCREEN", [this] { ctx.fullScreen(); } };
    juce::String status;
};

JFVizEditor::JFVizEditor (JFVizProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);   /* only this window: never the process-wide default (the host owns that) */
    content = std::make_unique<Content> (p, *this);
    content->setBounds (0, 0, W, H);
    addAndMakeVisible (*content);
    cons.setFixedAspectRatio ((double) W / H);
    cons.setSizeLimits (W / 2, H / 2, W * 2, H * 2);
    setConstrainer (&cons);
    setResizable (true, true);
    float s = juce::jlimit (0.5f, 2.0f, p.uiScale);
    setSize (juce::roundToInt (W * s), juce::roundToInt (H * s));
    content->show (p.lastTab);
    startTimerHz (60);
}

JFVizEditor::~JFVizEditor()
{
    jv::logStep ("close editor");
    stopTimer();
    full.reset();
    content.reset();
    setLookAndFeel (nullptr);
}

void JFVizEditor::paint (juce::Graphics& g) { g.fillAll (col::bg); }

void JFVizEditor::resized()
{
    float s = getWidth() / (float) W;
    content->setTransform (juce::AffineTransform::scale (s));
    proc.uiScale = s;
}

void JFVizEditor::showTab (int i)
{
    jv::logStep ("tab %d", i);
    proc.lastTab = i;
    content->show (i);
}

void JFVizEditor::toggleFullScreen()
{
    if (full) { lastDisplay = full->display; full.reset(); return; }
    /* the screen the plug-in window is not on, if there is one (a projector / second monitor), else this one */
    auto& ds = juce::Desktop::getInstance().getDisplays();
    int here = 0, n = ds.displays.size();
    for (int i = 0; i < n; i++) if (ds.displays[i].totalArea.contains (getScreenBounds().getCentre())) here = i;
    int d = n > 1 ? (here + 1) % n : here;
    jv::logStep ("full screen on display %d of %d", d, n);
    juce::Component::SafePointer<JFVizEditor> safe (this);
    full = std::make_unique<FullScreen> (proc.core(), d, [safe] { juce::MessageManager::callAsync ([safe] { if (auto* e = safe.getComponent()) e->full.reset(); }); });
}

void JFVizEditor::timerCallback()
{
    content->tick (++ticks % 4 == 0);
}
