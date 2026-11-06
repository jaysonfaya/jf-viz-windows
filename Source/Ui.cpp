/* JF VIZ Desktop (JJ DA PLUG): look and widgets. MIT. */
#include "Ui.h"
#include "BinaryData.h"
#include <cmath>

namespace jv
{
/* fonts and pictures live as long as an editor does (a shared object, no statics): a plug-in DLL must not keep JUCE objects
 * alive until the host unloads it */
struct Assets
{
    juce::Typeface::Ptr face = juce::Typeface::createSystemTypefaceFor (BinaryData::BebasNeue_ttf, BinaryData::BebasNeue_ttfSize);
    juce::Image jf = juce::ImageFileFormat::loadFrom (BinaryData::jf_gold_png, BinaryData::jf_gold_pngSize);
};
juce::Font bebas (float h)
{
    juce::SharedResourcePointer<Assets> a;
    return juce::Font (juce::FontOptions (a->face).withHeight (h)).withExtraKerningFactor (0.04f);
}
juce::Font sans (float h, bool bold) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
juce::Image jfLogo() { juce::SharedResourcePointer<Assets> a; return a->jf; }

juce::ColourGradient neon (juce::Rectangle<float> r)
{
    return juce::ColourGradient (col::mag, r.getX(), r.getY(), col::cyan, r.getRight(), r.getBottom(), false);
}

void panelBox (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    auto f = r.toFloat();
    g.setColour (col::panel);
    g.fillRoundedRectangle (f, 10);
    g.setColour (col::line);
    g.drawRoundedRectangle (f.reduced (0.5f), 10, 1.0f);
    if (title.isNotEmpty())
    {
        g.setFont (bebas (19));
        g.setColour (col::dim);
        g.drawText (title, r.getX() + 14, r.getY() + 6, r.getWidth() - 28, 22, juce::Justification::left);
    }
}

/* ------------------------------------------------------------------ look */
Look::Look()
{
    keep = std::make_unique<juce::SharedResourcePointer<Assets>>();
    setColour (juce::ResizableWindow::backgroundColourId, col::bg);
    setColour (juce::TextEditor::textColourId, col::ink);
    setColour (juce::TextEditor::highlightColourId, col::mag.withAlpha (0.35f));
    setColour (juce::TextEditor::highlightedTextColourId, col::ink);
    setColour (juce::CaretComponent::caretColourId, col::cyan);
    setColour (juce::ListBox::backgroundColourId, col::panel);
    setColour (juce::ListBox::outlineColourId, col::line);
    setColour (juce::Label::textColourId, col::ink);
    setColour (juce::PopupMenu::backgroundColourId, col::panel2);
    setColour (juce::PopupMenu::textColourId, col::ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::mag);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::ComboBox::textColourId, col::ink);
    setColour (juce::ComboBox::backgroundColourId, col::panel2);
    setColour (juce::ComboBox::arrowColourId, col::cyan);
    setColour (juce::ScrollBar::thumbColourId, col::mag);
    setColour (juce::AlertWindow::backgroundColourId, col::panel2);
    setColour (juce::AlertWindow::textColourId, col::ink);
    setColour (juce::AlertWindow::outlineColourId, col::mag);
    setColour (juce::TooltipWindow::backgroundColourId, col::panel2);
    setColour (juce::TooltipWindow::textColourId, col::ink);
    setColour (juce::TooltipWindow::outlineColourId, col::mag);
}
Look::~Look() = default;

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    bool on = b.getToggleState();
    auto acc = b.getProperties().contains ("accent") ? juce::Colour ((juce::uint32) (int) b.getProperties()["accent"]) : juce::Colour();
    float rad = juce::jmin (9.0f, r.getHeight() * 0.3f);
    if (on)
    {
        if (acc.isTransparent()) g.setGradientFill (neon (r)); else g.setColour (acc);
        g.fillRoundedRectangle (r, rad);
    }
    else
    {
        g.setColour (down ? col::line : (over ? col::panel2.brighter (0.15f) : col::panel2));
        g.fillRoundedRectangle (r, rad);
        g.setColour (acc.isTransparent() ? col::line.brighter (0.3f) : acc);
        g.drawRoundedRectangle (r, rad, acc.isTransparent() ? 1.2f : 2.0f);
    }
    if (! b.isEnabled()) { g.setColour (col::bg.withAlpha (0.55f)); g.fillRoundedRectangle (r, rad); }
}
juce::Font Look::getTextButtonFont (juce::TextButton&, int h) { return bebas (juce::jmin (24.0f, h * 0.58f)); }
void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (b.getToggleState() ? juce::Colours::white : (b.isEnabled() ? col::ink : col::dim));
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 2), juce::Justification::centred, 2, 0.8f);
}

void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    juce::Rectangle<float> tr ((float) x, y + h / 2.0f - 3, (float) w, 6.0f);
    g.setColour (col::line);
    g.fillRoundedRectangle (tr, 3);
    bool centre = s.getMinimum() < 0 && s.getMaximum() > 0;
    float c = centre ? x + w * (float) (-s.getMinimum() / (s.getMaximum() - s.getMinimum())) : (float) x;
    auto fill = tr.withLeft (juce::jmin (c, pos)).withRight (juce::jmax (c, pos));
    g.setGradientFill (neon (tr));
    g.fillRoundedRectangle (fill, 3);
    g.setColour (juce::Colours::white);
    g.fillEllipse (pos - 8, y + h / 2.0f - 8, 16, 16);
    g.setColour (col::mag);
    g.drawEllipse (pos - 8, y + h / 2.0f - 8, 16, 16, 2);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4);
    float d = juce::jmin (r.getWidth(), r.getHeight()), rad = d / 2;
    auto c = r.getCentre();
    float a = a0 + pos * (a1 - a0);
    juce::Path bg;
    bg.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, a0, a1, true);
    g.setColour (col::line);
    g.strokePath (bg, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path fg;
    fg.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, a0, a, true);
    g.setGradientFill (neon (r));
    g.strokePath (fg, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    float kr = rad - 10;
    g.setColour (col::panel2);
    g.fillEllipse (c.x - kr, c.y - kr, 2 * kr, 2 * kr);
    g.setColour (col::line.brighter (0.4f));
    g.drawEllipse (c.x - kr, c.y - kr, 2 * kr, 2 * kr, 1.5f);
    g.setColour (juce::Colours::white);
    g.drawLine (c.x + std::sin (a) * kr * 0.35f, c.y - std::cos (a) * kr * 0.35f, c.x + std::sin (a) * kr * 0.9f, c.y - std::cos (a) * kr * 0.9f, 3);
}

void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1);
    g.setColour (col::panel2);
    g.fillRoundedRectangle (r, 7);
    g.setColour (col::line.brighter (0.3f));
    g.drawRoundedRectangle (r, 7, 1.2f);
    juce::Path p;
    float cx = w - 16.0f, cy = h / 2.0f;
    p.addTriangle (cx - 6, cy - 3, cx + 6, cy - 3, cx, cy + 4);
    g.setColour (col::cyan);
    g.fillPath (p);
}
void Look::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (col::bg);
    g.fillRoundedRectangle (0, 0, (float) w, (float) h, 7);
}
void Look::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& t)
{
    g.setColour (t.hasKeyboardFocus (true) ? col::cyan : col::line.brighter (0.3f));
    g.drawRoundedRectangle (1, 1, (float) w - 2, (float) h - 2, 7, 1.5f);
}
void Look::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int ts, int tsz, bool, bool)
{
    g.setColour (col::panel2);
    g.fillRoundedRectangle ((float) x + 2, (float) y + 2, (float) w - 4, (float) h - 4, 4);
    g.setColour (col::mag.withAlpha (0.8f));
    if (vertical) g.fillRoundedRectangle ((float) x + 3, (float) ts + 2, (float) w - 6, (float) tsz - 4, 4);
    else g.fillRoundedRectangle ((float) ts + 2, (float) y + 3, (float) tsz - 4, (float) h - 6, 4);
}

/* ------------------------------------------------------------------ widgets */
Btn::Btn (const juce::String& label, std::function<void()> f) : juce::TextButton (label)
{
    if (f) onClick = std::move (f);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

Seg::Seg (const juce::StringArray& names, std::function<void (int)> f) : onChange (std::move (f))
{
    for (int i = 0; i < names.size(); i++)
    {
        auto* b = bs.add (new Btn (names[i], [this, i] { set (i); if (onChange) onChange (i); }));
        addAndMakeVisible (b);
    }
}
void Seg::set (int i)
{
    cur = i;
    for (int k = 0; k < bs.size(); k++) bs[k]->setOn (k == i);
}
void Seg::resized()
{
    int n = bs.size();
    for (int i = 0; i < n; i++) bs[i]->setBounds (getWidth() * i / n, 0, getWidth() * (i + 1) / n - getWidth() * i / n, getHeight());
}

Knob::Knob (const juce::String& n) : name (n)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRange (0, 1);
    s.setDoubleClickReturnValue (true, 0.5);
    s.onValueChange = [this] { repaint(); };
    addAndMakeVisible (s);
}
void Knob::attach (juce::AudioProcessorValueTreeState& st, const char* id)
{
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (st, id, s);
    if (auto* p = st.getParameter (id)) s.setDoubleClickReturnValue (true, p->getDefaultValue());
}
void Knob::resized() { s.setBounds (getLocalBounds().withTrimmedTop (20).withTrimmedBottom (20).reduced (4, 0)); }
void Knob::paint (juce::Graphics& g)
{
    g.setFont (bebas (18));
    g.setColour (col::dim);
    g.drawText (name, 0, 0, getWidth(), 20, juce::Justification::centred);
    g.setColour (col::ink);
    g.setFont (bebas (17));
    juce::String t = text ? text (s.getValue()) : juce::String (juce::roundToInt (s.getValue() * 100)) + " %";
    g.drawFittedText (t, 0, getHeight() - 20, getWidth(), 20, juce::Justification::centred, 1, 0.7f);
}

Row::Row (const juce::String& n, double lo, double hi, double step, std::function<void (double)> f, std::function<juce::String (double)> fm)
    : name (n), fmt (std::move (fm))
{
    s.setSliderStyle (juce::Slider::LinearHorizontal);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRange (lo, hi, step);
    s.onValueChange = [this, f] { if (f) f (s.getValue()); repaint(); };
    addAndMakeVisible (s);
}
void Row::resized() { s.setBounds (116, 0, getWidth() - 116 - 62, getHeight()); }
void Row::paint (juce::Graphics& g)
{
    g.setFont (bebas (19));
    g.setColour (col::dim);
    g.drawFittedText (name, 0, 0, 112, getHeight(), juce::Justification::centredLeft, 1, 0.8f);
    g.setColour (col::ink);
    double v = s.getValue();
    juce::String t = fmt ? fmt (v) : (s.getInterval() >= 1 ? juce::String ((int) v) : juce::String (v, 2));
    g.drawText (t, getWidth() - 60, 0, 60, getHeight(), juce::Justification::centredRight);
}

/* ------------------------------------------------------------------ the picture */
void VizView::setCounted (bool c)
{
    if (c == counted) return;
    counted = c;
    if (c) core.addViewer(); else core.removeViewer();
}

void VizView::sync()
{
    setCounted (isShowing());
    if (counted && core.frameNumber() != seen) { seen = core.frameNumber(); repaint(); }
}

void VizView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    auto b = getLocalBounds().toFloat();
    float w = b.getWidth(), h = w * 10 / 16;
    if (h > b.getHeight()) { h = b.getHeight(); w = h * 16 / 10; }
    juce::Rectangle<float> r (b.getCentreX() - w / 2, b.getCentreY() - h / 2, w, h);
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    core.withFrame ([&] (juce::Image& img) { if (img.isValid()) g.drawImage (img, r); });
    if (emptyHint.isNotEmpty())
    {
        g.setColour (col::dim);
        g.setFont (bebas (juce::jmax (16.0f, h / 16)));
        g.drawFittedText (emptyHint, r.reduced (20).toNearestInt(), juce::Justification::centred, 2);
    }
    if (overlay)
    {
        float v; double when;
        int m = core.lastMacroMoved (v, when);
        double age = juce::Time::getMillisecondCounterHiRes() * 0.001 - when;
        if (m >= 0 && age < 1.6)
        {
            float a = (float) juce::jlimit (0.0, 1.0, (1.6 - age) / 0.4);
            float bw = juce::jmin (520.0f, w * 0.5f), bh = 92;
            juce::Rectangle<float> box (r.getCentreX() - bw / 2, r.getBottom() - bh - h * 0.06f, bw, bh);
            g.setColour (juce::Colours::black.withAlpha (0.6f * a));
            g.fillRoundedRectangle (box, 14);
            g.setColour (juce::Colours::white.withAlpha (a));
            g.setFont (bebas (34));
            juce::String val = m == M_PRESET ? core.currentName() : juce::String::fromUTF8 (macroText (m, v).c_str());
            g.drawText (juce::String (MACRO_NAMES[m]) + "   " + val, box.withHeight (54).toNearestInt(), juce::Justification::centred);
            auto bar = box.reduced (28, 0).withTop (box.getY() + 60).withHeight (10);
            g.setColour (col::line.withAlpha (a));
            g.fillRoundedRectangle (bar, 5);
            g.setGradientFill (neon (bar));
            g.setOpacity (a);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * v), 5);
            g.setOpacity (1);
        }
    }
}

/* ------------------------------------------------------------------ full screen */
FullScreen::FullScreen (Core& c, int d, std::function<void()> onClose) : core (c), view (c), closeFn (std::move (onClose))
{
    view.overlay = true;
    view.onDoubleClick = [this] { if (closeFn) closeFn(); };
    view.setInterceptsMouseClicks (true, false);
    addAndMakeVisible (view);
    setOpaque (true);
    setWantsKeyboardFocus (true);
    addToDesktop (juce::ComponentPeer::windowAppearsOnTaskbar);
    moveTo (d);
    setAlwaysOnTop (true);
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    startTimerHz (60);
}
FullScreen::~FullScreen() { stopTimer(); }

void FullScreen::moveTo (int d)
{
    auto& ds = juce::Desktop::getInstance().getDisplays().displays;
    if (ds.isEmpty()) return;
    display = ((d % ds.size()) + ds.size()) % ds.size();
    setBounds (ds[display].totalArea);
}

bool FullScreen::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (closeFn) closeFn(); return true; }
    if (k == juce::KeyPress::rightKey) { core.nextPreset (1); return true; }
    if (k == juce::KeyPress::leftKey) { core.nextPreset (-1); return true; }
    auto ch = juce::CharacterFunctions::toUpperCase (k.getTextCharacter());
    if (ch == 'R') { core.randomPreset(); return true; }
    if (ch == 'H') { core.setHold (! core.hold()); return true; }
    if (ch == 'B') { core.setBlack (! core.black()); return true; }
    if (ch == 'S') { moveTo (display + 1); return true; }
    return false;
}

void FullScreen::timerCallback() { view.sync(); }
} // namespace jv
