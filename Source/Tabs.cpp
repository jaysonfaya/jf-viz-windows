/* JF VIZ Desktop (JJ DA PLUG): the tabs. MIT. */
#include "Tabs.h"
#include "PluginProcessor.h"
#include <cmath>
#include <map>

namespace jv
{
const char* const TAB_NAMES[NUM_TABS] = { "VIZ", "PRESETS", "EDIT", "FX", "CLIPS", "PADS", "REC", "INFO" };
static constexpr int TW = 1280, TH = 642;   // the tab area

static bool presetNeedsClip (const preset_t& p)
{
    for (auto& l : p.L) if (l.type == LT_CLIP) return true;
    return false;
}

/* readable names for the engine's field keys */
static juce::String fieldLabel (const juce::String& k)
{
    static const std::map<juce::String, juce::String> M = {
        { "decay", "TRAILS" }, { "zoom", "ZOOM" }, { "rot", "ROTATE" }, { "warp", "WARP" }, { "warp_scale", "WARP SCALE" },
        { "warp_speed", "WARP SPEED" }, { "swirl", "SWIRL" }, { "dx", "DRIFT X" }, { "dy", "DRIFT Y" }, { "ripple", "RIPPLE" },
        { "hue_drift", "COLOUR DRIFT" }, { "zoom_react", "ZOOM ON BEAT" }, { "rot_react", "TURN ON BEAT" }, { "warp_react", "WARP ON BEAT" },
        { "edge", "EDGES" }, { "fb_src", "BEAT FROM" }, { "kaleido", "KALEIDO" }, { "mirror", "MIRROR" }, { "flash_src", "FLASH ON" },
        { "kal_spin", "KALEIDO SPIN" }, { "rgb_split", "RGB SPLIT" }, { "strobe", "STROBE" }, { "invert", "INVERT" }, { "bright", "BRIGHTNESS" },
        { "contrast", "CONTRAST" }, { "sat", "SATURATION" }, { "vignette", "VIGNETTE" }, { "shake", "SHAKE" }, { "punch", "PUNCH" },
        { "echo", "ECHO" }, { "pixelate", "PIXEL" }, { "scan", "SCANLINES" }, { "posterize", "POSTERIZE" },
        { "type", "SHAPE" }, { "src", "REACTS TO" }, { "target", "MOVES" }, { "color", "COLOURS" }, { "blend", "BLEND" },
        { "trails", "IN THE TRAILS" }, { "size", "SIZE" }, { "count", "COUNT" }, { "react", "REACTION" }, { "hue", "COLOUR" },
        { "hue2", "COLOUR 2" }, { "spin", "SPIN" }, { "x", "POSITION X" }, { "y", "POSITION Y" }, { "thick", "LINE WIDTH" },
        { "speed", "SPEED" }, { "shape", "FORM" } };
    auto it = M.find (k);
    return it != M.end() ? it->second : k.toUpperCase().replaceCharacter ('_', ' ');
}

/* all fields of the preset (layer = false) or of one layer, built from the engine's field table */
class FieldEditor : public juce::Component
{
public:
    FieldEditor (Core& c, bool isLayer, int columns) : core (c), layerMode (isLayer), cols (columns)
    {
        int n = preset_field_count (isLayer ? 1 : 0);
        for (int i = 0; i < n; i++)
        {
            F f;
            const char* const* names = nullptr;
            int nn = 0;
            f.key = preset_field_info (isLayer ? 1 : 0, i, &f.type, &f.lo, &f.hi, &names, &nn);
            if (f.type == 2 || (f.type == 1 && f.hi - f.lo <= 1))
            {
                f.combo = std::make_unique<juce::ComboBox>();
                if (f.type == 2) for (int k = 0; k < nn; k++) f.combo->addItem (juce::String (names[k]).toUpperCase(), k + 1);
                else { f.combo->addItem ("OFF", 1); f.combo->addItem ("ON", 2); }
                auto* cb = f.combo.get();
                auto key = f.key;
                cb->onChange = [this, cb, key] { if (! loading) send (key, juce::String (cb->getSelectedId() - 1)); };
                addAndMakeVisible (*cb);
            }
            else
            {
                double step = f.type == 1 ? 1.0 : (f.hi - f.lo) / 400.0;
                auto key = f.key;
                bool isInt = f.type == 1;
                f.row = std::make_unique<Row> (fieldLabel (f.key), f.lo, f.hi, step,
                    [this, key, isInt] (double v) { if (! loading) send (key, isInt ? juce::String ((int) std::lround (v)) : juce::String (v, 4)); },
                    [isInt, key] (double v) {
                        if (isInt) return juce::String ((int) std::lround (v));
                        if (juce::String (key) == "zoom") return juce::String (v, 3);
                        return juce::String (v, 2);
                    });
                addAndMakeVisible (*f.row);
            }
            fields.push_back (std::move (f));
        }
    }
    void setLayer (int l) { layer = l; }
    void load (const preset_t& p)
    {
        loading = true;
        for (auto& f : fields)
        {
            float v = preset_get_num (&p, fullKey (f.key).toRawUTF8());
            if (f.combo) f.combo->setSelectedId ((int) std::lround (v) + 1, juce::dontSendNotification);
            else f.row->set (v);
        }
        loading = false;
    }
    void resized() override
    {
        /* combos first (label above), then the sliders in columns */
        int nc = 0;
        for (auto& f : fields) if (f.combo) nc++;
        int cw = getWidth() / juce::jmax (1, juce::jmin (nc, cols * 2)), x = 0, y = 22, k = 0;
        int perRow = juce::jmin (nc, cols * 2);
        for (auto& f : fields)
            if (f.combo)
            {
                f.combo->setBounds ((k % perRow) * cw, y + (k / perRow) * 66, cw - 10, 38);
                k++;
            }
        int rowsTop = nc ? y + ((nc + perRow - 1) / perRow) * 66 : 0;
        int nr = (int) fields.size() - nc, per = (nr + cols - 1) / cols, colW = getWidth() / cols;
        k = 0;
        for (auto& f : fields)
            if (f.row) { f.row->setBounds ((k / per) * colW, rowsTop + (k % per) * 44, colW - 14, 40); k++; }
        (void) x;
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (bebas (17));
        g.setColour (col::dim);
        for (auto& f : fields)
            if (f.combo) g.drawText (fieldLabel (f.key), f.combo->getX() + 2, f.combo->getY() - 20, f.combo->getWidth(), 18, juce::Justification::left);
    }
    int preferredHeight() const
    {
        int nc = 0;
        for (auto& f : fields) if (f.combo) nc++;
        int perRow = juce::jmax (1, juce::jmin (nc, cols * 2));
        int nr = (int) fields.size() - nc;
        return 22 + ((nc + perRow - 1) / perRow) * 66 + ((nr + cols - 1) / cols) * 44;
    }
private:
    struct F
    {
        const char* key = nullptr;
        int type = 0;
        float lo = 0, hi = 1;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<Row> row;
    };
    Core& core;
    bool layerMode, loading = false;
    int cols, layer = 0;
    std::vector<F> fields;
    juce::String fullKey (const char* k) const { return layerMode ? "L" + juce::String (layer + 1) + "." + k : juce::String (k); }
    void send (const char* k, const juce::String& v) { core.editField (fullKey (k).toRawUTF8(), v); }
};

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
            else k->text = [i] (double v) { return juce::String::fromUTF8 (macroText (i, (float) v).c_str()); };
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
        for (int i = 0; i < numCategories(); i++) cats.add (categoryName (i));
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
            if (ps[(size_t) i].category() == cur) rows.push_back (i);
        for (int i = 0; i < cats.size(); i++) catBtns[i]->setOn (cats[i] == cur);
        list.updateContent();
        list.repaint();
    }
    void resized() override
    {
        for (int i = 0; i < catBtns.size(); i++) catBtns[i]->setBounds (12, 8 + i * 55, 200, 50);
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
            juce::String c = e.category();
            if (c != cur && ctx.core.getPadMode() != PM_PRESET) setCat (c);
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
        g.drawText (e.name(), 14, 0, w - 90, h, juce::Justification::centredLeft);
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
    explicit EditTab (Ctx& c) : Tab (c), view (c.core), fe (c.core, true, 2)
    {
        addAndMakeVisible (view);
        addAndMakeVisible (fe);
        for (int i = 0; i < NLAYERS; i++)
        {
            auto* b = layerBtns.add (new Btn ("LAYER " + juce::String (i + 1), [this, i] { layer = i; fe.setLayer (i); load(); }));
            addAndMakeVisible (b);
        }
        for (auto* b : { &copyB, &pasteB, &clearB }) addAndMakeVisible (b);
        load();
    }
    void resized() override
    {
        for (int i = 0; i < NLAYERS; i++) layerBtns[i]->setBounds (12 + i * 114, 8, 108, 44);
        fe.setBounds (16, 60, 680, 520);
        copyB.setBounds (12, 588, 160, 44); pasteB.setBounds (178, 588, 160, 44); clearB.setBounds (344, 588, 160, 44);
        view.setBounds (712, 8, 556, 348);
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (sans (14));
        g.setColour (col::dim);
        g.drawFittedText ("EVERY PRESET HAS 6 LAYERS. A LAYER IS A SHAPE THAT REACTS TO THE MUSIC.\n"
                          "\"MOVES\" IS WHAT THE BEAT CHANGES (SIZE, GLOW, SPIN, MOVE, COLOUR OR ALL).\n"
                          "\"IN THE TRAILS\" ON: THE LAYER LEAVES TRAILS; OFF: IT SITS CLEAN ON TOP.\n"
                          "FORM, COUNT AND SPEED MEAN SOMETHING DIFFERENT FOR EACH SHAPE - TRY THEM.\n"
                          "PRESETS USE THE SAME FORMAT AS JF VIZ ON THE MPC: .JFV FILES CAN BE COPIED BOTH WAYS.",
                          712, 372, 556, 110, juce::Justification::topLeft, 6);
    }
    void refresh() override
    {
        int ci = ctx.core.currentIndex();
        bool ed = ctx.core.presetEdited();
        if (ci != lastIdx || (lastEdited && ! ed)) { lastIdx = ci; load(); }
        else if (++tick % 4 == 0) loadButtons (ctx.core.getPreset());
        lastEdited = ed;
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    FieldEditor fe;
    int layer = 0, lastIdx = -1, tick = 0;
    bool lastEdited = false;
    juce::OwnedArray<Btn> layerBtns;
    layer_t copied {};
    bool hasCopy = false;
    Btn copyB { "COPY LAYER", [this] { copied = ctx.core.getPreset().L[layer]; hasCopy = true; } },
        pasteB { "PASTE LAYER", [this] { if (hasCopy) { ctx.core.editLayer (layer, [this] (layer_t& l) { l = copied; }); load(); } } },
        clearB { "CLEAR LAYER", [this] { ctx.core.editLayer (layer, [] (layer_t& l) { layer_default (&l, LT_OFF); }); load(); } };
    void loadButtons (const preset_t& p)
    {
        for (int i = 0; i < NLAYERS; i++)
        {
            layerBtns[i]->setOn (i == layer);
            layerBtns[i]->setButtonText (juce::String (i + 1) + ": " + juce::String (LT_NAMES[juce::jlimit (0, LT_COUNT - 1, p.L[i].type)]).toUpperCase());
        }
    }
    void load()
    {
        auto p = ctx.core.getPreset();
        fe.load (p);
        loadButtons (p);
    }
};

/* ================================================================== FX */
class FxTab : public Tab
{
public:
    explicit FxTab (Ctx& c) : Tab (c), view (c.core), fe (c.core, false, 3)
    {
        addAndMakeVisible (view);
        addAndMakeVisible (fe);
        load();
    }
    void resized() override
    {
        fe.setBounds (12, 0, 860, 640);
        view.setBounds (884, 8, 384, 240);
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (sans (14));
        g.setColour (col::dim);
        g.drawFittedText ("THE WHOLE PICTURE:\nTRAILS = HOW LONG IT STAYS. ZOOM ABOVE 1 FLIES IN, BELOW 1 OUT.\n"
                          "WARP BENDS THE TRAILS LIKE LIQUID, SWIRL TURNS THE MIDDLE.\nEDGES: WHAT HAPPENS AT THE BORDER (WRAP, MIRROR ...).\n"
                          "BEAT FROM / FLASH ON: WHICH PART OF THE MUSIC DRIVES THE MOTION AND THE FLASH.\n"
                          "THE MACROS (VIZ TAB) WORK ON TOP OF THESE SETTINGS.", 884, 262, 384, 150, juce::Justification::topLeft, 8);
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
    FieldEditor fe;
    int lastIdx = -1;
    bool lastEdited = false;
    void load() { fe.load (ctx.core.getPreset()); }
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
        slices.onChange = [this] (int i) { ctx.core.setChop (i); thumbsFor = {}; thumbSig = -1; };
        addAndMakeVisible (slices);
        mode.onChange = [this] (int i) { ctx.core.clipSetting ("cl_mode", juce::String (i)); };
        over.onChange = [this] (int i) { ctx.core.clipSetting ("cl_over", juce::String (i)); };
        for (auto* c : { (juce::Component*) &mode, (juce::Component*) &over, (juce::Component*) &speed, (juce::Component*) &opac, (juce::Component*) &revB })
            addAndMakeVisible (c);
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
        mode.setBounds (1024, 254, 244, 40);
        over.setBounds (1024, 320, 244, 40);
        speed.setBounds (1024, 376, 244, 40);
        opac.setBounds (1024, 422, 244, 40);
        revB.setBounds (1024, 470, 244, 40);
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (bebas (18));
        g.setColour (col::dim);
        g.drawText ("SLICES", 1026, 72, 200, 20, juce::Justification::left);
        g.drawText ("PAD PLAYS A SLICE", 1026, 232, 240, 20, juce::Justification::left);
        g.drawText ("OVER THE PRESET", 1026, 298, 240, 20, juce::Justification::left);
        auto c = ctx.core.clip();
        if (c)
        {
            g.setColour (col::ink);
            g.setFont (bebas (22));
            g.drawFittedText (c->name.toUpperCase(), 1026, 150, 240, 50, juce::Justification::topLeft, 2);
            g.setFont (bebas (18));
            g.setColour (col::dim);
            g.drawText (juce::String (c->seconds(), 1) + " S   " + juce::String (c->frames()) + " FRAMES   " + juce::String (nsl) + " SLICES",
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
        auto vs = ctx.core.stateCopy();
        nsl = c ? vs.nslices : 0;
        slices.set (vs.chop);
        mode.set (vs.cl_mode);
        over.set (vs.cl_over);
        speed.set (vs.cl_speed);
        opac.set (vs.cl_opacity);
        revB.setOn (vs.cl_rev != 0);
        int sig = nsl * 100000 + (nsl > 0 ? vs.st[nsl - 1] : 0);
        if (c.get() != thumbsFor.get() || sig != thumbSig)
        {
            thumbsFor = c;
            thumbSig = sig;
            thumbs.clear();
            if (c)
            {
                std::vector<uint32_t> px;
                int w, h;
                for (int k = 0; k < nsl; k++)
                {
                    int s = vs.st[k];
                    juce::Image img;
                    if (c->decode (s, px, w, h))
                    {
                        juce::Image full (juce::Image::ARGB, w, h, false);
                        juce::Image::BitmapData bd (full, juce::Image::BitmapData::writeOnly);
                        for (int y = 0; y < h; y++) memcpy (bd.getLinePointer (y), px.data() + (size_t) y * w, (size_t) w * 4);
                        img = full.rescaled (96, 60, juce::Graphics::mediumResamplingQuality);
                    }
                    thumbs.add (img);
                }
            }
        }
        playing = c ? ctx.core.clipSlice() : -1;
        repaint (500, 340, 520, 300);
        repaint (1024, 140, 244, 100);
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    juce::ListBox list;
    std::vector<ClipLibrary::Item> items;
    std::shared_ptr<const ClipData> thumbsFor;
    juce::Array<juce::Image> thumbs;
    int tick = 0, playing = -1, nsl = 0, thumbSig = -1;
    Seg mode { { "ONE SHOT", "LOOP", "GATE" }, {} }, over { { "OFF", "MIX", "ADD", "SCREEN", "KEY" }, {} };
    Row speed { "SPEED", 0.25, 4, 0.01, [this] (double v) { ctx.core.clipSetting ("cl_speed", juce::String (v, 3)); }, [] (double v) { return juce::String (v, 2) + "X"; } },
        opac { "OPACITY", 0, 1, 0.01, [this] (double v) { ctx.core.clipSetting ("cl_opacity", juce::String (v, 3)); }, [] (double v) { return juce::String (juce::roundToInt (v * 100)) + " %"; } };
    Btn revB { "REVERSE", [this] { ctx.core.clipSetting ("cl_rev", ctx.core.stateCopy().cl_rev ? "0" : "1"); } };
    std::unique_ptr<juce::FileChooser> chooser;
    Seg slices { { "SCENES", "16", "8", "4" }, {} };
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
    juce::Rectangle<int> thumbRect (int i) const { return { 500 + (i % 8) * 64, 340 + (i / 8) * 46, 60, 42 }; }
    void use (int r)
    {
        if (r < 0 || r >= (int) items.size()) return;
        auto& it = items[(size_t) r];
        if (! it.imported) { ctx.core.clips().import (it.file); return; }
        ctx.core.setClip (ClipLibrary::cacheFor (it.file).exists() ? ClipLibrary::cacheFor (it.file) : juce::File());
        ctx.core.clipJump (0);   /* show it right away: slice 1 */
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
        int nslices = c ? ctx.core.numSlices() : 0;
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
            if (m == PM_FX) what = FX_NAMES[i];
            else if (m == PM_CLIP) what = i < nslices ? "SLICE " + juce::String (i + 1) : juce::String (c ? "-" : "NO CLIP");
            else if (m == PM_SEQ) what = c ? "NEXT SLICE" : "NO CLIP";
            else
            {
                int k = 0;
                auto cat = ctx.core.getCategory();
                for (auto& e : ctx.core.presets())
                    if (e.category() == cat) { if (k++ == i) { what = e.name(); break; } }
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
        g.drawFittedText ("MIDI TO JF VIZ: NOTES 36-51 (C1-D#2) = PADS 1-16 ON ANY CHANNEL, OR LEARN YOUR CONTROLLER. FX 15 = FREEZE, 16 = BLACKOUT (ON/OFF).\n"
                          "MPC 2: LOAD \"JF VIZ PADS\" AS A PLUG-IN PROGRAM ON THE TRACK WITH YOUR PADS - IT PASSES THEM TO JF VIZ. CLICKING A PAD WORKS TOO.\n"
                          "LEARN: HIT PAD 1, 2, 3 ... ONE AFTER THE OTHER. IN LEARN, CLICK A PAD TO LEARN ONLY THAT ONE.",
                          660, 186, 608, 84, juce::Justification::topLeft, 5);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < NUM_PADS; i++)
            if (tile (i).contains (e.getPosition())) { down = i; ctx.core.padFromUi (i, 1.0f); repaint(); return; }
    }
    void mouseUp (const juce::MouseEvent&) override { if (down >= 0) ctx.core.padFromUi (down, 0.0f); down = -1; }
    int down = -1;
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
