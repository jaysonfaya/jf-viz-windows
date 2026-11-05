/* JF VIZ Desktop (JJ DA PLUG): the tabs. MIT. */
#include "Tabs.h"
#include "PluginProcessor.h"
#include <cmath>

namespace jv
{
const char* const TAB_NAMES[NUM_TABS] = { "VIZ", "PRESETS", "EDIT", "FX", "CLIPS", "PADS", "REC", "INFO" };
static constexpr int TW = 1280, TH = 642;   // the tab area

static bool presetNeedsClip (const Preset& p)
{
    for (auto& l : p.layers) if (l.shape == SH_CLIP) return true;
    return false;
}

/* ================================================================== VIZ */
class VizTab : public Tab
{
public:
    explicit VizTab (Ctx& c) : Tab (c), view (c.core)
    {
        addAndMakeVisible (view);
        view.onDoubleClick = [this] { ctx.fullScreen(); };
        for (int i = 0; i < NUM_MACROS; i++)
        {
            auto* k = knobs.add (new Knob (MACRO_NAMES[i]));
            k->attach (ctx.proc.params, MACRO_IDS[i]);
            if (i == M_PRESET) k->text = [this] (double) { return ctx.core.currentName(); };
            addAndMakeVisible (k);
        }
        for (auto* b : { &prev, &next, &rnd, &hold, &black, &full, &recB }) addAndMakeVisible (b);
        recB.setAccent (col::red);
    }
    void resized() override
    {
        for (int i = 0; i < NUM_MACROS; i++)
        {
            int side = i < 8 ? 0 : 1, k = i % 8, colm = k % 2, row = k / 2;
            int x = side == 0 ? 12 + colm * 104 : TW - 12 - 208 + colm * 104;
            knobs[i]->setBounds (x, 8 + row * 136, 104, 132);
        }
        view.setBounds (232, 8, 816, 510);
        int y = 530, w = 816 / 7;
        Btn* bs[] = { &prev, &next, &rnd, &hold, &black, &full, &recB };
        for (int i = 0; i < 7; i++) bs[i]->setBounds (232 + i * w, y, w - 6, 50);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim);
        g.setFont (sans (14));
        g.drawText ("16 MACROS = HOST PARAMETERS (Q-LINKS / AUTOMATION)   -   DOUBLE-CLICK THE PICTURE FOR FULL SCREEN", 232, 590, 816, 20, juce::Justification::centred);
    }
    void refresh() override
    {
        hold.setOn (ctx.core.hold());
        black.setOn (ctx.core.black());
        recB.setOn (ctx.core.recording());
        recB.setButtonText (ctx.core.recording() ? "STOP " + juce::String ((int) ctx.core.recSeconds()) + " S" : "REC");
        knobs[M_PRESET]->repaint();
        bool needs = presetNeedsClip (ctx.core.getPreset()) && ! ctx.core.clip();
        view.emptyHint = needs ? "LOAD A VIDEO IN THE CLIPS TAB" : "";
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    juce::OwnedArray<Knob> knobs;
    Btn prev { "< PREV", [this] { ctx.core.nextPreset (-1); } }, next { "NEXT >", [this] { ctx.core.nextPreset (1); } },
        rnd { "RANDOM", [this] { ctx.core.randomPreset(); } }, hold { "HOLD", [this] { ctx.core.setHold (! ctx.core.hold()); } },
        black { "BLACK", [this] { ctx.core.setBlack (! ctx.core.black()); } }, full { "FULL SCREEN", [this] { ctx.fullScreen(); } },
        recB { "REC", [this] { if (ctx.core.recording()) ctx.core.stopRec(); else ctx.core.startRec(); } };
};

/* ================================================================== PRESETS */
class PresetsTab : public Tab, private juce::ListBoxModel
{
public:
    explicit PresetsTab (Ctx& c) : Tab (c), view (c.core)
    {
        for (int i = 0; CATEGORIES[i]; i++) cats.add (CATEGORIES[i]);
        cats.add ("USER");
        for (int i = 0; i < cats.size(); i++)
        {
            auto* b = catBtns.add (new Btn (cats[i], [this, i] { setCat (cats[i]); }));
            addAndMakeVisible (b);
        }
        list.setModel (this);
        list.setRowHeight (34);
        addAndMakeVisible (list);
        addAndMakeVisible (view);
        name.setFont (bebas (22));
        name.setTextToShowWhenEmpty ("NAME OF YOUR PRESET", col::dim);
        name.setJustification (juce::Justification::centredLeft);
        addAndMakeVisible (name);
        for (auto* b : { &save, &del, &prev, &next, &rnd }) addAndMakeVisible (b);
        cur = ctx.core.getCategory();
        filter();
    }
    void setCat (const juce::String& c)
    {
        cur = c;
        ctx.core.setCategory (c);
        filter();
    }
    void filter()
    {
        rows.clear();
        auto& ps = ctx.core.presets();
        for (int i = 0; i < (int) ps.size(); i++)
            if (cur == "USER" ? ps[(size_t) i].user : juce::String (ps[(size_t) i].p.category) == cur) rows.push_back (i);
        for (int i = 0; i < cats.size(); i++) catBtns[i]->setOn (cats[i] == cur);
        list.updateContent();
        list.repaint();
    }
    void resized() override
    {
        for (int i = 0; i < catBtns.size(); i++) catBtns[i]->setBounds (12, 8 + i * 56, 200, 50);
        list.setBounds (226, 8, 420, 620);
        view.setBounds (662, 8, 606, 379);
        int y = 400;
        prev.setBounds (662, y, 150, 46); rnd.setBounds (818, y, 150, 46); next.setBounds (974, y, 150, 46);
        name.setBounds (662, y + 64, 400, 46);
        save.setBounds (1068, y + 64, 200, 46);
        del.setBounds (1068, y + 118, 200, 46);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim);
        g.setFont (sans (14));
        g.drawFittedText ("PADS IN \"PRESETS\" MODE LOAD THE FIRST 16 PRESETS OF THE CATEGORY YOU SEE HERE.\n"
                          "SAVE AS: YOUR CURRENT LOOK (WITH YOUR EDIT/FX CHANGES) GOES INTO USER.", 662, 582, 606, 44, juce::Justification::left, 3);
    }
    void refresh() override
    {
        if (ctx.core.getCategory() != cur) { cur = ctx.core.getCategory(); filter(); }
        if ((int) ctx.core.presets().size() != lastCount) { lastCount = (int) ctx.core.presets().size(); filter(); }
        int ci = ctx.core.currentIndex();
        if (ci != lastIdx)
        {
            lastIdx = ci;
            /* the browser follows the preset (not in PRESETS pad mode: there the category is the pad bank) */
            auto& e = ctx.core.presets()[(size_t) juce::jlimit (0, (int) ctx.core.presets().size() - 1, ci)];
            juce::String c = e.user ? juce::String ("USER") : juce::String (e.p.category);
            if (c != cur && ctx.core.getPadMode() != PM_PRESETS) setCat (c);
            list.repaint();
        }
        del.setEnabled (ci >= ctx.core.numFactory());
        bool needs = presetNeedsClip (ctx.core.getPreset()) && ! ctx.core.clip();
        view.emptyHint = needs ? "LOAD A VIDEO IN THE CLIPS TAB" : "";
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    juce::StringArray cats;
    juce::OwnedArray<Btn> catBtns;
    juce::ListBox list;
    juce::TextEditor name;
    juce::String cur;
    std::vector<int> rows;
    int lastIdx = -1, lastCount = -1;
    Btn save { "SAVE AS USER", [this] {
            auto n = name.getText().trim();
            if (n.isEmpty()) n = ctx.core.currentName() + " 2";
            if (ctx.core.saveUserPreset (n)) { name.clear(); setCat ("USER"); }
        } },
        del { "DELETE USER", [this] { ctx.core.deleteUserPreset (ctx.core.currentIndex()); filter(); } },
        prev { "< PREV", [this] { ctx.core.nextPreset (-1); } }, next { "NEXT >", [this] { ctx.core.nextPreset (1); } },
        rnd { "RANDOM", [this] { ctx.core.randomPreset(); } };
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        int idx = rows[(size_t) row];
        auto& e = ctx.core.presets()[(size_t) idx];
        bool on = idx == ctx.core.currentIndex();
        if (on) { g.setGradientFill (neon ({ 0, 0, (float) w, (float) h })); g.fillRoundedRectangle (2, 2, (float) w - 4, (float) h - 4, 6); }
        g.setColour (on ? juce::Colours::white : col::ink);
        g.setFont (bebas (22));
        g.drawText (juce::String (e.p.name), 14, 0, w - 90, h, juce::Justification::centredLeft);
        g.setColour (on ? juce::Colours::white : col::dim);
        g.setFont (bebas (16));
        g.drawText (row < 16 ? "PAD " + juce::String (row + 1) : juce::String(), w - 80, 0, 70, h, juce::Justification::centredRight);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent&) override
    {
        if (row >= 0 && row < (int) rows.size()) ctx.core.selectPreset (rows[(size_t) row]);
        list.repaint();
    }
};

/* ================================================================== EDIT */
class EditTab : public Tab
{
public:
    explicit EditTab (Ctx& c) : Tab (c), view (c.core)
    {
        addAndMakeVisible (view);
        for (int i = 0; i < NUM_LAYERS; i++)
        {
            auto* b = layerBtns.add (new Btn ("LAYER " + juce::String (i + 1), [this, i] { layer = i; load(); }));
            addAndMakeVisible (b);
        }
        for (int i = 0; i < NUM_SHAPES; i++) shape.addItem (SHAPE_NAMES[i], i + 1);
        for (int i = 0; i < NUM_SOURCES; i++) src.addItem (SOURCE_NAMES[i], i + 1);
        for (int i = 0; i < NUM_PALETTES; i++) pal.addItem (PALETTE_NAMES[i], i + 1);
        shape.onChange = [this] { if (! loading) set ([v = shape.getSelectedId() - 1] (Layer& l) { l.shape = juce::jmax (0, v); }); };
        src.onChange = [this] { if (! loading) set ([v = src.getSelectedId() - 1] (Layer& l) { l.src = juce::jmax (0, v); }); };
        pal.onChange = [this] { if (! loading) ctx.core.editPreset ([v = pal.getSelectedId() - 1] (Preset& p) { p.palette = juce::jmax (0, v); }); };
        for (auto* cb : { &shape, &src, &pal }) addAndMakeVisible (cb);
        for (int t = 0; t < NUM_TARGETS; t++)
        {
            auto* b = tgBtns.add (new Btn (TARGET_NAMES[t], [this, t] { set ([t] (Layer& l) { l.targets ^= (1 << t); }); }));
            addAndMakeVisible (b);
        }
        auto pct = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + " %"; };
        auto sgn = [] (double v) { return (v > 0 ? "+" : "") + juce::String (v, 2); };
        rows.add (new Row ("REACTION", 0, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.amt = (float) v; }); }, pct));
        rows.add (new Row ("SIZE", 0, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.size = (float) v; }); }, pct));
        rows.add (new Row ("POSITION X", -1, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.x = (float) v; }); }, sgn));
        rows.add (new Row ("POSITION Y", -1, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.y = (float) v; }); }, sgn));
        rows.add (new Row ("SPIN", -1, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.spin = (float) v; }); }, sgn));
        rows.add (new Row ("COUNT", 1, 64, 1, [this] (double v) { set ([v] (Layer& l) { l.count = (int) v; }); }));
        rows.add (new Row ("LINE WIDTH", 0, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.thick = (float) v; }); }, pct));
        rows.add (new Row ("FORM", 0, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.form = (float) v; }); }, pct));
        rows.add (new Row ("COLOUR", 0, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.hue = (float) v; }); }, pct));
        rows.add (new Row ("COLOUR SPEED", -1, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.hueSpeed = (float) v; }); }, sgn));
        rows.add (new Row ("BRIGHTNESS", 0, 1, 0.01, [this] (double v) { set ([v] (Layer& l) { l.bright = (float) v; }); }, pct));
        rows.add (new Row ("COPIES", 1, 8, 1, [this] (double v) { set ([v] (Layer& l) { l.sym = (int) v; }); }));
        for (auto* r : rows) addAndMakeVisible (r);
        for (auto* b : { &copyB, &pasteB, &clearB }) addAndMakeVisible (b);
        load();
    }
    void resized() override
    {
        for (int i = 0; i < NUM_LAYERS; i++) layerBtns[i]->setBounds (12 + i * 114, 8, 108, 44);
        shape.setBounds (12, 66, 330, 40);
        src.setBounds (352, 66, 330, 40);
        for (int t = 0; t < NUM_TARGETS; t++) tgBtns[t]->setBounds (12 + t * 112, 116, 106, 38);
        for (int i = 0; i < rows.size(); i++) rows[i]->setBounds (16 + (i / 6) * 340, 170 + (i % 6) * 46, 326, 40);
        copyB.setBounds (12, 456, 160, 44); pasteB.setBounds (178, 456, 160, 44); clearB.setBounds (344, 456, 160, 44);
        view.setBounds (712, 8, 556, 348);
        pal.setBounds (712, 400, 556, 40);
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (bebas (18));
        g.setColour (col::dim);
        g.drawText ("SHAPE", 16, 50, 200, 18, juce::Justification::left);
        g.drawText ("REACTS TO", 356, 50, 200, 18, juce::Justification::left);
        g.drawText ("PALETTE (WHOLE PRESET)", 716, 376, 400, 22, juce::Justification::left);
        g.setFont (sans (14));
        g.drawFittedText ("THE BEAT MOVES WHAT IS LIT: SIZE, GLOW, SPIN, MOVE, COLOUR, COUNT.\n"
                          "FORM CHANGES THE SHAPE ITSELF (SIDES, TWIST, DEPTH ...). COPIES TURNS THE LAYER AROUND THE CENTRE.\n"
                          "VIDEO CLIP: FORM ABOVE 50 % COVERS, BELOW ADDS LIGHT.", 16, 516, 680, 64, juce::Justification::topLeft, 4);
    }
    void refresh() override
    {
        int ci = ctx.core.currentIndex();
        bool ed = ctx.core.presetEdited();
        if (ci != lastIdx || (lastEdited && ! ed)) { lastIdx = ci; load(); }
        lastEdited = ed;
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    int layer = 0, lastIdx = -1;
    bool loading = false, lastEdited = false;
    juce::OwnedArray<Btn> layerBtns, tgBtns;
    juce::ComboBox shape, src, pal;
    juce::OwnedArray<Row> rows;
    Layer clip;
    bool hasClip = false;
    Btn copyB { "COPY LAYER", [this] { clip = ctx.core.getPreset().layers[layer]; hasClip = true; } },
        pasteB { "PASTE LAYER", [this] { if (hasClip) { set ([this] (Layer& l) { l = clip; }); load(); } } },
        clearB { "CLEAR LAYER", [this] { set ([] (Layer& l) { l = Layer(); }); load(); } };
    void set (std::function<void (Layer&)> f)
    {
        if (loading) return;
        int L = layer;
        ctx.core.editPreset ([&] (Preset& p) { f (p.layers[L]); });
        loadButtons (ctx.core.getPreset());
    }
    void loadButtons (const Preset& p)
    {
        for (int i = 0; i < NUM_LAYERS; i++)
        {
            layerBtns[i]->setOn (i == layer);
            layerBtns[i]->setButtonText (juce::String (i + 1) + ": " + SHAPE_NAMES[p.layers[i].shape]);
        }
        for (int t = 0; t < NUM_TARGETS; t++) tgBtns[t]->setOn ((p.layers[layer].targets >> t) & 1);
    }
    void load()
    {
        loading = true;
        auto p = ctx.core.getPreset();
        const Layer& l = p.layers[layer];
        shape.setSelectedId (l.shape + 1, juce::dontSendNotification);
        src.setSelectedId (l.src + 1, juce::dontSendNotification);
        pal.setSelectedId (p.palette + 1, juce::dontSendNotification);
        double v[] = { l.amt, l.size, l.x, l.y, l.spin, (double) l.count, l.thick, l.form, l.hue, l.hueSpeed, l.bright, (double) l.sym };
        for (int i = 0; i < rows.size(); i++) rows[i]->set (v[i]);
        loadButtons (p);
        loading = false;
    }
};

/* ================================================================== FX */
class FxTab : public Tab
{
public:
    explicit FxTab (Ctx& c) : Tab (c), view (c.core)
    {
        addAndMakeVisible (view);
        auto pct = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + " %"; };
        auto sgn = [] (double v) { return (v > 0 ? "+" : "") + juce::String (v, 2); };
        auto add = [this] (Row* r, bool post) { (post ? postRows : fbRows).add (r); addAndMakeVisible (r); };
        add (new Row ("TRAILS", 0.4, 0.995, 0.001, [this] (double v) { set ([v] (Fx& f) { f.decay = (float) v; }); }, pct), false);
        add (new Row ("ZOOM", -1, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.zoom = (float) v; }); }, sgn), false);
        add (new Row ("ROTATE", -1, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.rot = (float) v; }); }, sgn), false);
        add (new Row ("WARP", 0, 1.5, 0.01, [this] (double v) { set ([v] (Fx& f) { f.warp = (float) v; }); }, pct), false);
        add (new Row ("WARP SPEED", 0, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.warpSpeed = (float) v; }); }, pct), false);
        add (new Row ("SWIRL", -1, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.swirl = (float) v; }); }, sgn), false);
        add (new Row ("DRIFT X", -1, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.dx = (float) v; }); }, sgn), false);
        add (new Row ("DRIFT Y", -1, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.dy = (float) v; }); }, sgn), false);
        add (new Row ("KICK ZOOM", 0, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.beatZoom = (float) v; }); }, pct), false);
        add (new Row ("KICK PUNCH", 0, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.punch = (float) v; }); }, pct), false);
        add (new Row ("KALEIDO", 0, 16, 1, [this] (double v) { set ([v] (Fx& f) { f.kaleido = v < 1.5 ? 0 : (int) v; }); },
                      [] (double v) { return v < 1.5 ? juce::String ("OFF") : juce::String ((int) v); }), true);
        add (new Row ("KALEIDO SPIN", -1, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.kaleidoSpin = (float) v; }); }, sgn), true);
        add (new Row ("RGB SPLIT", 0, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.rgbSplit = (float) v; }); }, pct), true);
        add (new Row ("STROBE", 0, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.strobe = (float) v; }); }, pct), true);
        add (new Row ("SHAKE", 0, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.shake = (float) v; }); }, pct), true);
        add (new Row ("PIXEL", 0, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.pixel = (float) v; }); }, pct), true);
        add (new Row ("SCANLINES", 0, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.scan = (float) v; }); }, pct), true);
        add (new Row ("BEAT SENS", 0, 1, 0.01, [this] (double v) { set ([v] (Fx& f) { f.sens = (float) v; }); }, pct), true);
        mirror.onChange = [this] (int i) { set ([i] (Fx& f) { f.mirror = i; }); };
        addAndMakeVisible (mirror);
        invert.onClick = [this] { set ([] (Fx& f) { f.invert = f.invert ? 0 : 1; }); };
        addAndMakeVisible (invert);
        load();
    }
    void resized() override
    {
        for (int i = 0; i < fbRows.size(); i++) fbRows[i]->setBounds (16, 36 + i * 46, 330, 40);
        for (int i = 0; i < postRows.size(); i++) postRows[i]->setBounds (370, 36 + i * 46, 330, 40);
        mirror.setBounds (370, 36 + 8 * 46 + 30, 330, 40);
        invert.setBounds (370, 36 + 9 * 46 + 46, 330, 40);
        view.setBounds (720, 8, 548, 342);
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (bebas (20));
        g.setColour (col::mag);
        g.drawText ("FEEDBACK (THE MILKDROP MOTION)", 16, 6, 330, 24, juce::Justification::left);
        g.setColour (col::cyan);
        g.drawText ("ON TOP", 370, 6, 330, 24, juce::Justification::left);
        g.setColour (col::dim);
        g.setFont (bebas (18));
        g.drawText ("MIRROR", 372, 36 + 8 * 46 + 8, 200, 20, juce::Justification::left);
        g.setFont (sans (14));
        g.drawFittedText ("TRAILS: HOW LONG THE PICTURE STAYS. ZOOM ABOVE 0 FLIES IN, BELOW 0 OUT.\n"
                          "WARP BENDS THE TRAILS LIKE LIQUID, SWIRL TURNS THE MIDDLE.\n"
                          "THE MACROS (VIZ TAB) WORK ON TOP OF THESE SETTINGS.", 720, 370, 548, 64, juce::Justification::topLeft, 4);
    }
    void refresh() override
    {
        int ci = ctx.core.currentIndex();
        bool ed = ctx.core.presetEdited();
        if (ci != lastIdx || (lastEdited && ! ed)) { lastIdx = ci; load(); }
        lastEdited = ed;
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    juce::OwnedArray<Row> fbRows, postRows;
    Seg mirror { { "OFF", "LEFT/RIGHT", "UP/DOWN", "BOTH" }, {} };
    Btn invert { "INVERT ON THE SNARE" };
    int lastIdx = -1;
    bool loading = false, lastEdited = false;
    void set (std::function<void (Fx&)> f)
    {
        if (loading) return;
        ctx.core.editPreset ([&] (Preset& p) { f (p.fx); });
        invert.setOn (ctx.core.getPreset().fx.invert != 0);
    }
    void load()
    {
        loading = true;
        auto f = ctx.core.getPreset().fx;
        double a[] = { f.decay, f.zoom, f.rot, f.warp, f.warpSpeed, f.swirl, f.dx, f.dy, f.beatZoom, f.punch };
        double b[] = { (double) f.kaleido, f.kaleidoSpin, f.rgbSplit, f.strobe, f.shake, f.pixel, f.scan, f.sens };
        for (int i = 0; i < fbRows.size(); i++) fbRows[i]->set (a[i]);
        for (int i = 0; i < postRows.size(); i++) postRows[i]->set (b[i]);
        mirror.set (f.mirror);
        invert.setOn (f.invert != 0);
        loading = false;
    }
};

/* ================================================================== CLIPS */
class ClipsTab : public Tab, private juce::ListBoxModel
{
public:
    explicit ClipsTab (Ctx& c) : Tab (c), view (c.core)
    {
        list.setModel (this);
        list.setRowHeight (40);
        addAndMakeVisible (list);
        addAndMakeVisible (view);
        for (auto* b : { &addB, &folderB, &importB, &useB, &noneB, &autoB, &ffB, &showB }) addAndMakeVisible (b);
        slices.onChange = [this] (int i) { ctx.core.reslice (i == 0); thumbsFor = {}; };
        addAndMakeVisible (slices);
        items = ctx.core.clips().list();
    }
    void resized() override
    {
        list.setBounds (12, 8, 470, 470);
        addB.setBounds (12, 488, 152, 44); folderB.setBounds (171, 488, 152, 44); importB.setBounds (330, 488, 152, 44);
        useB.setBounds (12, 538, 230, 44); noneB.setBounds (252, 538, 230, 44);
        autoB.setBounds (12, 588, 230, 44); ffB.setBounds (252, 588, 230, 44);
        view.setBounds (500, 8, 512, 320);
        showB.setBounds (1024, 8, 244, 44);
        slices.setBounds (1024, 96, 244, 40);
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (bebas (18));
        g.setColour (col::dim);
        g.drawText ("SLICES", 1026, 72, 200, 20, juce::Justification::left);
        auto c = ctx.core.clip();
        if (c)
        {
            g.setColour (col::ink);
            g.setFont (bebas (22));
            g.drawFittedText (c->name.toUpperCase(), 1026, 150, 240, 50, juce::Justification::topLeft, 2);
            g.setFont (bebas (18));
            g.setColour (col::dim);
            g.drawText (juce::String (c->seconds(), 1) + " S   " + juce::String (c->frames()) + " FRAMES   " + juce::String ((int) c->slices().size()) + " SLICES",
                        1026, 204, 240, 20, juce::Justification::left);
        }
        /* slices: 16 thumbnails, the playing one lit */
        for (int i = 0; i < MAX_SLICES; i++)
        {
            auto r = thumbRect (i);
            g.setColour (col::panel2);
            g.fillRoundedRectangle (r.toFloat(), 6);
            if (i < thumbs.size() && thumbs[i].isValid()) g.drawImage (thumbs[i], r.reduced (3).toFloat(), juce::RectanglePlacement::centred);
            g.setColour (playing == i ? col::cyan : col::line);
            g.drawRoundedRectangle (r.toFloat(), 6, playing == i ? 3.0f : 1.0f);
            g.setColour (juce::Colours::white);
            g.setFont (bebas (16));
            g.drawText (juce::String (i + 1), r.reduced (6, 2), juce::Justification::topLeft);
        }
        g.setColour (col::dim);
        g.setFont (sans (14));
        auto ff = findFfmpeg();
        g.drawFittedText ((ff.existsAsFile() ? "FFMPEG: " + ff.getFullPathName() : juce::String ("FFMPEG: NOT FOUND - AVI (MJPEG, E.G. BIT RIPPER) WORKS WITHOUT IT, FOR MP4/MOV/GIF ... PRESS INSTALL FFMPEG"))
                          + "\nPUT VIDEOS INTO " + clipsDir().getFullPathName() + "  (AUTO IMPORT LOOKS EVERY 3 S)", 500, 600, 768, 38, juce::Justification::left, 2);
        auto st = ctx.core.clips().status();
        if (st.isNotEmpty())
        {
            g.setColour (ctx.core.clips().busy() ? col::cyan : col::ink);
            g.setFont (bebas (19));
            g.drawText (st + (ctx.core.clips().busy() ? "  " + juce::String ((int) (ctx.core.clips().progress() * 100)) + " %" : juce::String()), 500, 572, 768, 24, juce::Justification::left);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < MAX_SLICES; i++)
            if (thumbRect (i).contains (e.getPosition())) { ctx.core.clipJump (i); return; }
    }
    void refresh() override
    {
        if (++tick % 10 == 0)
        {
            auto n = ctx.core.clips().list();
            bool changed = n.size() != items.size();
            for (size_t i = 0; ! changed && i < n.size(); i++)
                changed = n[i].file != items[i].file || n[i].imported != items[i].imported || n[i].importing != items[i].importing || n[i].failed != items[i].failed;
            if (changed) { items = n; list.updateContent(); list.repaint(); }
        }
        autoB.setOn (ctx.core.clips().autoImport.load());
        ffB.setEnabled (! ctx.core.clips().ffmpegBusy());
        auto c = ctx.core.clip();
        if (c.get() != thumbsFor.get())
        {
            thumbsFor = c;
            thumbs.clear();
            if (c)
            {
                slices.set (c->scenes ? 0 : 1);
                std::vector<uint32_t> px;
                int w, h;
                for (int s : c->slices())
                {
                    juce::Image img;
                    if (c->decode (s, px, w, h))
                    {
                        juce::Image full (juce::Image::ARGB, w, h, false);
                        juce::Image::BitmapData bd (full, juce::Image::BitmapData::writeOnly);
                        for (int y = 0; y < h; y++) memcpy (bd.getLinePointer (y), px.data() + (size_t) y * w, (size_t) w * 4);
                        img = full.rescaled (112, 70, juce::Graphics::mediumResamplingQuality);
                    }
                    thumbs.add (img);
                }
            }
        }
        playing = c ? ctx.core.clipSlice() : -1;
        repaint (500, 340, 768, 300);
        repaint (1024, 140, 244, 100);
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    juce::ListBox list;
    std::vector<ClipLibrary::Item> items;
    std::shared_ptr<const ClipData> thumbsFor;
    juce::Array<juce::Image> thumbs;
    int tick = 0, playing = -1;
    std::unique_ptr<juce::FileChooser> chooser;
    Seg slices { { "SCENES", "EQUAL" }, {} };
    Btn addB { "ADD VIDEO", [this] {
            chooser = std::make_unique<juce::FileChooser> ("A video for JF VIZ", juce::File::getSpecialLocation (juce::File::userMoviesDirectory),
                                                            "*.mp4;*.mov;*.avi;*.mkv;*.webm;*.m4v;*.gif;*.mpg;*.wmv");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) {
                auto f = fc.getResult();
                if (f.existsAsFile()) ctx.core.clips().import (f);
            });
        } },
        folderB { "OPEN FOLDER", [] { clipsDir().createDirectory(); clipsDir().startAsProcess(); } },
        importB { "IMPORT", [this] { int r = list.getSelectedRow(); if (r >= 0 && r < (int) items.size()) ctx.core.clips().import (items[(size_t) r].file); } },
        useB { "USE THIS CLIP", [this] { use (list.getSelectedRow()); } },
        noneB { "NO CLIP", [this] { ctx.core.setClip ({}); } },
        autoB { "AUTO IMPORT", [this] { ctx.core.clips().autoImport = ! ctx.core.clips().autoImport.load(); } },
        ffB { "INSTALL FFMPEG", [this] { ctx.core.clips().installFfmpeg(); } },
        showB { "SHOW CLIP PRESETS", [this] { ctx.core.setCategory ("CLIP"); ctx.showTab (1); } };
    juce::Rectangle<int> thumbRect (int i) const { return { 500 + (i % 8) * 96, 340 + (i / 8) * 64, 92, 60 }; }
    void use (int r)
    {
        if (r < 0 || r >= (int) items.size()) return;
        auto& it = items[(size_t) r];
        if (! it.imported) { ctx.core.clips().import (it.file); return; }
        ctx.core.setClip (ClipLibrary::cacheFor (it.file).exists() ? ClipLibrary::cacheFor (it.file) : juce::File());
        if (! presetNeedsClip (ctx.core.getPreset()))
            for (int i = 0; i < (int) ctx.core.presets().size(); i++)
                if (ctx.core.presets()[(size_t) i].p.name == "CLIP TRAILS") { ctx.core.selectPreset (i); break; }
    }
    int getNumRows() override { return (int) items.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (row < 0 || row >= (int) items.size()) return;
        auto& it = items[(size_t) row];
        bool cur = it.imported && ctx.core.clipDir() == ClipLibrary::cacheFor (it.file);
        if (sel) { g.setColour (col::panel2.brighter (0.2f)); g.fillRoundedRectangle (2, 2, (float) w - 4, (float) h - 4, 6); }
        if (cur) { g.setGradientFill (neon ({ 0, 0, (float) w, (float) h })); g.fillRoundedRectangle (2, 2, 6, (float) h - 4, 3); }
        g.setColour (col::ink);
        g.setFont (bebas (21));
        g.drawText (it.name.toUpperCase(), 16, 0, w - 150, h, juce::Justification::centredLeft);
        juce::String st = it.importing ? "IMPORTING" : it.imported ? "READY" : it.failed ? "FAILED" : "NEW";
        g.setColour (it.imported ? col::green : it.failed ? col::red : col::cyan);
        g.setFont (bebas (17));
        g.drawText (st, w - 130, 0, 120, h, juce::Justification::centredRight);
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { use (row); }
};

/* ================================================================== PADS */
class PadsTab : public Tab
{
public:
    explicit PadsTab (Ctx& c) : Tab (c), view (c.core)
    {
        addAndMakeVisible (view);
        mode.onChange = [this] (int i) { ctx.core.setPadMode (i); };
        addAndMakeVisible (mode);
        for (auto* b : { &learnB, &clearB }) addAndMakeVisible (b);
    }
    void resized() override
    {
        mode.setBounds (660, 8, 608, 48);
        learnB.setBounds (660, 66, 300, 48);
        clearB.setBounds (968, 66, 300, 48);
        view.setBounds (660, 284, 560, 350);
    }
    juce::Rectangle<int> tile (int i) const   // pad 1 bottom left, like the MPC
    {
        int c = i % 4, r = 3 - i / 4;
        return { 12 + c * 158, 8 + r * 158, 150, 150 };
    }
    void paint (juce::Graphics& g) override
    {
        int lp = ctx.core.learning();
        int m = ctx.core.getPadMode();
        auto c = ctx.core.clip();
        for (int i = 0; i < NUM_PADS; i++)
        {
            auto r = tile (i).toFloat();
            float fl = ctx.core.padFlash (i);
            g.setColour (col::panel2);
            g.fillRoundedRectangle (r, 12);
            if (fl > 0) { g.setGradientFill (neon (r)); g.setOpacity (fl); g.fillRoundedRectangle (r, 12); g.setOpacity (1); }
            g.setColour (lp == i ? col::gold : col::line.brighter (0.2f));
            g.drawRoundedRectangle (r.reduced (1), 12, lp == i ? 4.0f : 1.5f);
            g.setColour (juce::Colours::white);
            g.setFont (bebas (34));
            g.drawText (juce::String (i + 1), r.reduced (12, 6).toNearestInt(), juce::Justification::topLeft);
            juce::String what;
            if (m == PM_FX) what = PADFX_NAMES[i];
            else if (m == PM_SLICES) what = c && i < (int) c->slices().size() ? "SLICE " + juce::String (i + 1) : juce::String ("-");
            else if (m == PM_SCENESEQ) what = "NEXT SCENE";
            else
            {
                int k = 0;
                auto cat = ctx.core.getCategory();
                for (auto& e : ctx.core.presets())
                    if (juce::String (e.p.category) == cat || (cat == "USER" && e.user)) { if (k++ == i) { what = e.p.name; break; } }
            }
            g.setColour (col::ink);
            g.setFont (bebas (19));
            g.drawFittedText (lp == i ? "HIT IT NOW" : what, r.reduced (10, 46).toNearestInt(), juce::Justification::centred, 2);
            g.setColour (col::dim);
            g.setFont (bebas (15));
            g.drawText (ctx.core.padLabel (i), r.reduced (10, 8).toNearestInt(), juce::Justification::bottomLeft);
        }
        g.setColour (col::ink);
        g.setFont (bebas (24));
        g.drawFittedText (ctx.core.padStatus(), 660, 124, 608, 60, juce::Justification::topLeft, 2);
        g.setColour (col::dim);
        g.setFont (sans (14));
        g.drawFittedText ("MIDI TO JF VIZ: NOTES 36-51 (C1-D#2) = PADS 1-16 ON ANY CHANNEL, OR LEARN YOUR CONTROLLER.\n"
                          "MPC 2 / DAW: SEND A MIDI TRACK TO THE TRACK WITH JF VIZ. CLICKING A PAD WORKS TOO.\n"
                          "LEARN: HIT PAD 1, 2, 3 ... ONE AFTER THE OTHER. IN LEARN, CLICK A PAD TO LEARN ONLY THAT ONE.",
                          660, 186, 608, 84, juce::Justification::topLeft, 5);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < NUM_PADS; i++)
            if (tile (i).contains (e.getPosition())) { ctx.core.padFromUi (i, 1.0f); repaint(); return; }
    }
    void refresh() override
    {
        mode.set (ctx.core.getPadMode());
        learnB.setOn (ctx.core.learning() >= 0);
        learnB.setButtonText (ctx.core.learning() >= 0 ? "STOP LEARN" : "LEARN 1-16");
        repaint (0, 0, 652, TH);
        repaint (660, 120, 608, 70);
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    Seg mode { { "CLIP SLICES", "SCENE SEQ", "PRESETS", "FX" }, {} };
    Btn learnB { "LEARN 1-16", [this] { if (ctx.core.learning() >= 0) ctx.core.stopLearn(); else ctx.core.startLearn(); } },
        clearB { "CLEAR MAP", [this] { ctx.core.clearMap(); } };
};

/* ================================================================== REC */
class RecTab : public Tab
{
public:
    explicit RecTab (Ctx& c) : Tab (c), view (c.core)
    {
        addAndMakeVisible (view);
        juce::StringArray fm;
        for (auto& f : EXPORT_FORMATS) fm.add (f.name);
        fmt = std::make_unique<Seg> (fm, [] (int) {});
        fmt->set (0);
        addAndMakeVisible (*fmt);
        fpsSeg.set (0);
        addAndMakeVisible (fpsSeg);
        juce::StringArray q;
        for (auto* n : QUALITY_NAMES) q.add (n);
        qual = std::make_unique<Seg> (q, [this] (int i) { ctx.core.setQuality (i); });
        addAndMakeVisible (*qual);
        live.onChange = [this] (int i) { ctx.core.setTargetFps (i == 0 ? 30 : 60); };
        addAndMakeVisible (live);
        for (auto* b : { &recB, &expB, &cancelB, &openB }) addAndMakeVisible (b);
        recB.setAccent (col::red);
    }
    void resized() override
    {
        recB.setBounds (12, 36, 300, 70);
        fmt->setBounds (12, 186, 620, 44);
        fpsSeg.setBounds (12, 262, 200, 44);
        expB.setBounds (222, 262, 200, 44);
        cancelB.setBounds (432, 262, 200, 44);
        openB.setBounds (12, 370, 300, 44);
        qual->setBounds (12, 486, 620, 44);
        live.setBounds (12, 562, 200, 44);
        view.setBounds (660, 8, 608, 380);
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (bebas (20));
        g.setColour (col::mag);
        g.drawText ("REC", 14, 8, 300, 24, juce::Justification::left);
        g.drawText ("EXPORT THE LAST TAKE", 14, 156, 400, 24, juce::Justification::left);
        g.drawText ("LIVE PICTURE", 14, 456, 400, 24, juce::Justification::left);
        g.setColour (col::dim);
        g.setFont (bebas (18));
        g.drawText ("FRAMES PER SECOND", 14, 238, 300, 20, juce::Justification::left);
        g.drawText ("FRAMES PER SECOND", 14, 538, 300, 20, juce::Justification::left);
        auto take = ctx.core.lastTake();
        g.setColour (col::ink);
        g.setFont (bebas (22));
        g.drawText (ctx.core.recording() ? "RECORDING  " + juce::String (ctx.core.recSeconds(), 1) + " S" : take.exists() ? take.getFileName() : juce::String ("NO TAKE YET"),
                    330, 36, 320, 34, juce::Justification::left);
        g.setFont (sans (14));
        g.setColour (col::dim);
        g.drawFittedText ("REC RECORDS THE SOUND AND EVERYTHING YOU DO (PADS, PRESETS, MACROS).\nEXPORT RENDERS IT AGAIN IN FULL QUALITY.", 330, 72, 320, 40, juce::Justification::topLeft, 3);
        auto& ex = ctx.core.exporter();
        auto bar = juce::Rectangle<float> (12, 322, 620, 12);
        g.setColour (col::line);
        g.fillRoundedRectangle (bar, 6);
        g.setGradientFill (neon (bar));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * ex.progress()), 6);
        g.setColour (col::ink);
        g.setFont (bebas (19));
        g.drawFittedText (ex.status(), 12, 338, 620, 26, juce::Justification::left, 1);
        g.setColour (col::dim);
        g.setFont (sans (14));
        g.drawFittedText (juce::String (findFfmpeg().existsAsFile() ? "WITH FFMPEG: MP4 (H.264 + AAC)." : "WITHOUT FFMPEG: AVI (MJPEG + PCM). INSTALL FFMPEG IN THE CLIPS TAB FOR MP4.")
                          + "\nFILES GO TO " + exportsDir().getFullPathName(), 330, 370, 320, 44, juce::Justification::topLeft, 3);
        g.setFont (bebas (19));
        g.setColour (col::ink);
        g.drawText ("RENDER " + juce::String (ctx.core.renderWidth()) + " X " + juce::String (ctx.core.renderWidth() * 10 / 16) + "   "
                        + juce::String (juce::roundToInt (ctx.core.fps())) + " FPS   " + juce::String (ctx.core.renderMs(), 1) + " MS PER FRAME",
                    222, 566, 420, 36, juce::Justification::left);
    }
    void refresh() override
    {
        recB.setOn (ctx.core.recording());
        recB.setButtonText (ctx.core.recording() ? "STOP" : "REC");
        auto& ex = ctx.core.exporter();
        expB.setEnabled (! ex.busy() && ! ctx.core.recording() && ctx.core.lastTake().exists());
        cancelB.setEnabled (ex.busy());
        qual->set (ctx.core.getQuality());
        live.set (ctx.core.getTargetFps() >= 60 ? 1 : 0);
        repaint (0, 0, 652, TH);
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    std::unique_ptr<Seg> fmt, qual;
    Seg fpsSeg { { "30", "60" }, {} }, live { { "30", "60" }, {} };
    Btn recB { "REC", [this] { if (ctx.core.recording()) ctx.core.stopRec(); else ctx.core.startRec(); } },
        expB { "EXPORT", [this] { ctx.core.exporter().start (ctx.core.lastTake(), fmt->get(), fpsSeg.get() == 1 ? 60 : 30); } },
        cancelB { "CANCEL", [this] { ctx.core.exporter().cancel(); } },
        openB { "OPEN EXPORTS FOLDER", [] { exportsDir().createDirectory(); exportsDir().startAsProcess(); } };
};

/* ================================================================== INFO */
class InfoTab : public Tab
{
public:
    explicit InfoTab (Ctx& c) : Tab (c) {}
    void paint (juce::Graphics& g) override
    {
        auto logo = jfLogo();
        if (logo.isValid())
        {
            float h = 400, w = h * logo.getWidth() / logo.getHeight();
            g.drawImage (logo, juce::Rectangle<float> (TW / 2.0f - w / 2, 20, w, h), juce::RectanglePlacement::centred);
        }
        g.setColour (col::ink);
        g.setFont (bebas (40));
        g.drawText (juce::String ("JF VIZ  ") + JucePlugin_VersionString, 0, 440, TW, 46, juce::Justification::centred);
        g.setColour (col::gold);
        g.setFont (bebas (30));
        g.drawText ("CREATOR: JJ DA PLUG", 0, 490, TW, 36, juce::Justification::centred);
        g.setColour (col::dim);
        g.setFont (sans (14));
        g.drawFittedText ("AUDIO-REACTIVE VISUALIZER. PUT IT ON A TRACK OR THE MASTER - THE SOUND PASSES THROUGH UNTOUCHED.\n"
                          "FULL SCREEN: ESC OR DOUBLE-CLICK CLOSES, LEFT/RIGHT = PRESETS, R = RANDOM, H = HOLD, B = BLACK, S = NEXT SCREEN.\n"
                          "FILES: " + dataDir().getFullPathName() + "   (LOG: log.txt)",
                          100, 540, TW - 200, 70, juce::Justification::centredTop, 4);
    }
};

std::unique_ptr<Tab> makeTab (int i, Ctx& c)
{
    switch (i)
    {
        case 0: return std::make_unique<VizTab> (c);
        case 1: return std::make_unique<PresetsTab> (c);
        case 2: return std::make_unique<EditTab> (c);
        case 3: return std::make_unique<FxTab> (c);
        case 4: return std::make_unique<ClipsTab> (c);
        case 5: return std::make_unique<PadsTab> (c);
        case 6: return std::make_unique<RecTab> (c);
        default: return std::make_unique<InfoTab> (c);
    }
}
} // namespace jv
