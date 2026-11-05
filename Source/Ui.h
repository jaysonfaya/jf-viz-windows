/* JF VIZ Desktop (JJ DA PLUG): look and widgets. Dark stage, neon magenta -> cyan, JF gold for the INFO tab, Bebas Neue. */
#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "VizCore.h"

class JFVizProcessor;

namespace jv
{
namespace col
{
    const juce::Colour bg { 0xff07070b }, panel { 0xff111119 }, panel2 { 0xff181824 }, line { 0xff2a2a3a }, ink { 0xfff2f2f7 },
                       dim { 0xff8a8aa0 }, mag { 0xffff2bd2 }, cyan { 0xff00e5ff }, gold { 0xffffb52e }, green { 0xff3dff8a },
                       red { 0xffff3b5c };
}

juce::Font bebas (float h);
juce::Font sans (float h, bool bold = false);
juce::Image jfLogo();
void panelBox (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title = {});
juce::ColourGradient neon (juce::Rectangle<float> r);

struct Assets;
class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    ~Look() override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return bebas (20.0f); }
    juce::Font getPopupMenuFont() override { return bebas (20.0f); }
    juce::Font getLabelFont (juce::Label&) override { return sans (15.0f); }
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool over, bool down) override;
private:
    std::unique_ptr<juce::SharedResourcePointer<Assets>> keep;
};

class Btn : public juce::TextButton
{
public:
    Btn (const juce::String& label, std::function<void()> f = {});
    void setOn (bool on) { if (getToggleState() != on) setToggleState (on, juce::dontSendNotification); }
    void setAccent (juce::Colour c) { getProperties().set ("accent", (int) c.getARGB()); repaint(); }
};

class Seg : public juce::Component
{
public:
    Seg (const juce::StringArray& names, std::function<void (int)> f);
    void set (int i);
    int get() const { return cur; }
    void resized() override;
    std::function<void (int)> onChange;
private:
    juce::OwnedArray<Btn> bs;
    int cur = -1;
};

/* a rotary knob with its name and value; optionally attached to a host parameter */
class Knob : public juce::Component
{
public:
    Knob (const juce::String& name);
    void attach (juce::AudioProcessorValueTreeState& s, const char* id);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider s;
    std::function<juce::String (double)> text;
private:
    juce::String name;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

/* name | slider | value, for the EDIT and FX tabs */
class Row : public juce::Component
{
public:
    Row (const juce::String& name, double lo, double hi, double step, std::function<void (double)> f, std::function<juce::String (double)> fmt = {});
    void set (double v) { if (! s.isMouseButtonDown()) s.setValue (v, juce::dontSendNotification); repaint(); }
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider s;
private:
    juce::String name;
    std::function<juce::String (double)> fmt;
};

/* shows the live picture (16:10, letterboxed). Counts as a viewer only while it is on screen. */
class VizView : public juce::Component
{
public:
    explicit VizView (Core& c) : core (c) { setOpaque (true); }
    ~VizView() override { setCounted (false); }
    void paint (juce::Graphics&) override;
    void sync();   // from the editor's timer: viewer on/off, repaint on a new frame
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
    std::function<void()> onDoubleClick;
    juce::String emptyHint;   // shown over the picture when a CLIP preset has no clip
    bool overlay = false;     // macro names when a macro moves (full screen)
private:
    Core& core;
    bool counted = false;
    uint64_t seen = 0;
    void setCounted (bool c);
};

/* a borderless window over a whole screen; ESC or double-click closes */
class FullScreen : public juce::Component, private juce::Timer
{
public:
    FullScreen (Core& c, int display, std::function<void()> onClose);
    ~FullScreen() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override { view.setBounds (getLocalBounds()); }
    bool keyPressed (const juce::KeyPress&) override;
    void moveTo (int display);
    int display = 0;
private:
    Core& core;
    VizView view;
    std::function<void()> closeFn;
    void timerCallback() override;
};

struct Ctx
{
    JFVizProcessor& proc;
    Core& core;
    std::function<void (int)> showTab;
    std::function<void()> fullScreen;
};

class Tab : public juce::Component
{
public:
    explicit Tab (Ctx& c) : ctx (c) {}
    virtual void refresh() {}
    virtual void syncViews() {}
protected:
    Ctx& ctx;
};
} // namespace jv
