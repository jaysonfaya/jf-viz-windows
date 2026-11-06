/* JF VIZ PADS (JJ DA PLUG): an instrument plug-in that only passes the track's notes on to JF VIZ.
 * MPC 2 (and some other hosts) send MIDI only to instruments, never to an insert effect: load JF VIZ PADS as a plug-in
 * program on the track with the pads, JF VIZ (on the master or any track) gets every note. It makes no sound. MIT. */
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include "PadBus.h"
#include <atomic>

namespace
{
const juce::Colour BG { 0xff07070b }, PANEL { 0xff181824 }, INK { 0xfff2f2f7 }, DIM { 0xff8a8aa0 }, MAG { 0xffff2bd2 }, CYAN { 0xff00e5ff }, GOLD { 0xffffb52e };

struct Assets
{
    juce::Typeface::Ptr face = juce::Typeface::createSystemTypefaceFor (BinaryData::BebasNeue_ttf, BinaryData::BebasNeue_ttfSize);
    juce::Image logo = juce::ImageFileFormat::loadFrom (BinaryData::jf_gold_png, BinaryData::jf_gold_pngSize);
};

class PadsProcessor : public juce::AudioProcessor
{
public:
    PadsProcessor() : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    {
        for (auto& t : hitAt) t = 0;
        jv::padbus::shared();
    }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        auto o = l.getMainOutputChannelSet();
        return o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono();
    }
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        buffer.clear();
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            if (m.isNoteOn())
            {
                jv::padbus::send (m.getChannel(), m.getNoteNumber(), m.getFloatVelocity());
                lastCh = m.getChannel(); lastNote = m.getNoteNumber();
                int p = m.getNoteNumber() - 36;
                if (p >= 0 && p < 16) hitAt[p] = juce::Time::getMillisecondCounter();
                count++;
            }
            else if (m.isNoteOff()) jv::padbus::send (m.getChannel(), m.getNoteNumber(), 0.0f);
        }
    }
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "JF VIZ PADS"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "PADS TO JF VIZ"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& d) override { d.setSize (4); d.fillWith (0); }
    void setStateInformation (const void*, int) override {}

    std::atomic<int> lastCh { 0 }, lastNote { -1 }, count { 0 };
    std::atomic<juce::uint32> hitAt[16];
};

class PadsEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PadsEditor (PadsProcessor& p) : AudioProcessorEditor (&p), proc (p)
    {
        setSize (560, 330);
        startTimerHz (30);
    }
    void paint (juce::Graphics& g) override
    {
        auto font = [this] (float h) { return juce::Font (juce::FontOptions (assets->face).withHeight (h)); };
        g.fillAll (BG);
        g.setGradientFill (juce::ColourGradient (MAG, 20, 0, CYAN, 300, 60, false));
        g.setFont (font (46));
        g.drawText ("JF VIZ PADS", 20, 10, 340, 52, juce::Justification::left);
        g.setColour (INK);
        g.setFont (font (20));
        g.drawFittedText ("SENDS THE PADS OF THIS TRACK TO JF VIZ.\nPUT JF VIZ ON THE MASTER (OR ANY TRACK) AS AN INSERT.", 20, 62, 360, 50, juce::Justification::topLeft, 2);
        /* 16 pads, pad 1 bottom left */
        auto now = juce::Time::getMillisecondCounter();
        for (int i = 0; i < 16; i++)
        {
            int c = i % 4, r = 3 - i / 4;
            juce::Rectangle<float> rc (20.0f + c * 52, 122.0f + r * 46, 46, 40);
            g.setColour (PANEL);
            g.fillRoundedRectangle (rc, 6);
            auto d = now - proc.hitAt[i].load();
            if (d < 250) { g.setColour (MAG.withAlpha (1.0f - d / 250.0f)); g.fillRoundedRectangle (rc, 6); }
            g.setColour (DIM);
            g.setFont (font (16));
            g.drawText (juce::String (i + 1), rc.toNearestInt(), juce::Justification::centred);
        }
        g.setColour (INK);
        g.setFont (font (22));
        int ln = proc.lastNote.load();
        g.drawFittedText (ln < 0 ? juce::String ("WAITING FOR PADS ...") : "CH " + juce::String (proc.lastCh.load()) + "  NOTE " + juce::String (ln)
                                                                              + "   (" + juce::String (proc.count.load()) + " SENT)",
                          240, 130, 300, 30, juce::Justification::left, 1);
        g.setColour (DIM);
        g.setFont (font (17));
        g.drawFittedText ("MPC: NOTES 36-51 = JF VIZ PADS 1-16.\nOTHER NOTES: LEARN THEM IN JF VIZ (PADS TAB).\n"
                          + juce::String (jv::padbus::shared() ? "LINK: OK" : "LINK: THIS PLUG-IN ONLY"),
                          240, 166, 300, 70, juce::Justification::topLeft, 3);
        if (assets->logo.isValid())
            g.drawImage (assets->logo, juce::Rectangle<float> (400, 8, 140, 100), juce::RectanglePlacement::centred);
        g.setColour (GOLD);
        g.setFont (font (20));
        g.drawText ("CREATOR: JJ DA PLUG", 240, 290, 300, 26, juce::Justification::right);
    }
private:
    PadsProcessor& proc;
    juce::SharedResourcePointer<Assets> assets;
    void timerCallback() override { repaint(); }
};

juce::AudioProcessorEditor* PadsProcessor::createEditor() { return new PadsEditor (*this); }
} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PadsProcessor(); }
