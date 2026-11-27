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
        for (int h = 0; h < NUM_MACROS; h++)   /* host order: Q-Links 1-8 left, 9-16 (effects) right, the rest under the picture */
        {
            const int i = HOST_ORDER[h];
            auto* k = knobs.add (new Knob (h < NUM_QLINKS ? juce::String (h + 1) + " " + MACRO_NAMES[i] : juce::String (MACRO_NAMES[i])));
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
        for (int h = 0; h < NUM_QLINKS; h++)
        {
            int side = h < 8 ? 0 : 1, k = h % 8, colm = k % 2, row = k / 2;
            int x = side == 0 ? 12 + colm * 104 : TW - 12 - 208 + colm * 104;
            knobs[h]->setBounds (x, 30 + row * 136, 104, 132);
        }
        view.setBounds (232, 8, 816, 440);
        int extra = NUM_MACROS - NUM_QLINKS, kw = 816 / extra;
        for (int h = NUM_QLINKS; h < NUM_MACROS; h++) knobs[h]->setBounds (232 + (h - NUM_QLINKS) * kw, 452, kw, 104);
        int y = 562, w = 816 / 7;
        Btn* bs[] = { &prev, &next, &rnd, &hold, &black, &full, &recB };
        for (int i = 0; i < 7; i++) bs[i]->setBounds (232 + i * w, y, w - 6, 46);
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (bebas (18));
        g.setColour (col::cyan);
        g.drawText ("Q-LINKS 1-8: MACROS", 12, 6, 208, 22, juce::Justification::centred);
        g.setColour (col::gold);
        g.drawText ("Q-LINKS 9-16: EFFECTS", TW - 220, 6, 208, 22, juce::Justification::centred);
        g.setColour (col::dim);
        g.setFont (sans (13));
        g.drawText ("HOST PARAMETERS 1-16 = Q-LINKS (MPC 2: Q-LINKS > PLUGIN)   -   DOUBLE-CLICK THE PICTURE FOR FULL SCREEN", 232, 614, 816, 20, juce::Justification::centred);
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
        for (auto* b : { &addB, &folderB, &importB, &useB, &noneB, &autoB, &ffB, &showB, &pickB, &toPadsB, &clearPickB }) addAndMakeVisible (b);
        toPadsB.setAccent (col::gold);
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
        pickB.setBounds (1024, 520, 244, 40);
        toPadsB.setBounds (1024, 566, 160, 40); clearPickB.setBounds (1190, 566, 78, 40);
    }
    void paint (juce::Graphics& g) override
    {
        g.setFont (bebas (18));
        g.setColour (col::dim);
        g.drawText ("CHOP PAD 1'S CLIP ON 16", 1026, 72, 240, 20, juce::Justification::left);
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
            g.drawText (juce::String (c->seconds(), 1) + " S   " + juce::String (c->frames()) + " FRAMES   " + juce::String (nsl) + " PADS",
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
        pickB.setOn (picking);
        pickB.setButtonText (picking ? "PICK MANY: CLICK CLIPS" : "PICK MANY");
        toPadsB.setButtonText (picks.isEmpty() ? "PICKS TO PADS" : juce::String (picks.size()) + " TO PADS 1-" + juce::String (picks.size()));
        toPadsB.setEnabled (! picks.isEmpty());
        ffB.setEnabled (! ctx.core.clips().ffmpegBusy());
        auto c = ctx.core.clip();
        auto vs = ctx.core.stateCopy();
        nsl = vs.nslices;
        slices.set (vs.chop);
        mode.set (vs.cl_mode);
        over.set (vs.cl_over);
        speed.set (vs.cl_speed);
        opac.set (vs.cl_opacity);
        revB.setOn (vs.cl_rev != 0);
        bool padsChanged = false;
        for (int p = 0; p < NUM_PADS; p++) { padsChanged |= padBank[p] != vs.pclip[p]; padBank[p] = vs.pclip[p]; }
        if (padsChanged) list.repaint();
        int sig = nsl;
        for (int p = 0; p < NUM_PADS; p++) sig = sig * 31 + vs.pclip[p] * 7 + vs.st[p];
        if (c.get() != thumbsFor.get() || sig != thumbSig || padsChanged)
        {
            thumbsFor = c;
            thumbSig = sig;
            thumbs.clear();
            std::vector<uint32_t> px;
            int w, h;
            for (int k = 0; k < NUM_PADS; k++)   /* every pad: its own clip at its start */
            {
                juce::Image img;
                auto pc = vs.pclip[k] >= 0 ? ctx.core.bankClip (vs.pclip[k]) : nullptr;
                if (pc && pc->decode (vs.st[k], px, w, h))
                {
                    juce::Image full (juce::Image::ARGB, w, h, false);
                    juce::Image::BitmapData bd (full, juce::Image::BitmapData::writeOnly);
                    for (int y = 0; y < h; y++) memcpy (bd.getLinePointer (y), px.data() + (size_t) y * w, (size_t) w * 4);
                    img = full.rescaled (96, 60, juce::Graphics::mediumResamplingQuality);
                }
                thumbs.add (img);
            }
        }
        playing = ctx.core.clipSlice();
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
    int padBank[NUM_PADS] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    bool picking = false;
    juce::Array<juce::File> picks;
    Btn pickB { "PICK MANY", [this] { picking = ! picking; if (! picking) picks.clear(); list.repaint(); } },
        toPadsB { "PICKS TO PADS", [this] { sendPicks(); } },
        clearPickB { "CLEAR", [this] { picks.clear(); list.repaint(); } };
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
        if (picking && sel) sel = false;
        if (sel) { g.setColour (col::panel2.brighter (0.2f)); g.fillRoundedRectangle (2, 2, (float) w - 4, (float) h - 4, 6); }
        if (cur) { g.setGradientFill (neon ({ 0, 0, (float) w, (float) h })); g.fillRoundedRectangle (2, 2, 6, (float) h - 4, 3); }
        auto d = ClipLibrary::cacheFor (it.file);
        int pk = picks.indexOf (d);
        juce::String pre;
        if (pk >= 0) pre = "#" + juce::String (pk + 1) + " > PAD " + juce::String (pk + 1) + "   ";
        else
        {
            juce::String on;
            for (int b = 0; b < NSLICE; b++)
                if (it.imported && ctx.core.bankDir (b) == d)
                    for (int p = 0; p < NUM_PADS; p++) if (padBank[p] == b) on << (on.isEmpty() ? "" : ",") << (p + 1);
            if (on.isNotEmpty()) pre = "[PAD " + on + "]  ";
        }
        g.setColour (pk >= 0 ? col::gold : col::ink);
        g.setFont (bebas (21));
        g.drawText (pre + it.name.toUpperCase(), 16, 0, w - 150, h, juce::Justification::centredLeft);
        juce::String st = it.importing ? "IMPORTING" : it.imported ? "READY" : it.failed ? "FAILED" : "NEW";
        g.setColour (it.imported ? col::green : it.failed ? col::red : col::cyan);
        g.setFont (bebas (17));
        g.drawText (st, w - 130, 0, 120, h, juce::Justification::centredRight);
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { if (! picking) use (row); }
    void listBoxItemClicked (int row, const juce::MouseEvent&) override
    {
        if (! picking || row < 0 || row >= (int) items.size()) return;
        auto& it = items[(size_t) row];
        if (! it.imported) { ctx.core.clips().import (it.file); return; }
        auto d = ClipLibrary::cacheFor (it.file);
        if (picks.contains (d)) picks.removeFirstMatchingValue (d);
        else if (picks.size() < NUM_PADS) picks.add (d);
        list.repaint();
    }
    void sendPicks()
    {
        if (picks.isEmpty()) return;
        ctx.core.picksToPads (picks, 0);
        picks.clear();
        picking = false;
        list.repaint();
    }
};

/* ================================================================== PADS */
class PadsTab : public Tab, public juce::DragAndDropContainer, public juce::DragAndDropTarget, public juce::FileDragAndDropTarget,
                private juce::ListBoxModel
{
public:
    explicit PadsTab (Ctx& c) : Tab (c), view (c.core)
    {
        addAndMakeVisible (view);
        mode.onChange = [this] (int i) { ctx.core.setPadMode (i); };
        addAndMakeVisible (mode);
        for (auto* b : { &learnB, &clearB, &stM, &stP, &enM, &enP, &playB, &clearPadB }) addAndMakeVisible (b);
        list.setModel (this);
        list.setRowHeight (30);
        list.setMultipleSelectionEnabled (false);
        addAndMakeVisible (list);
        addAndMakeVisible (clipBox);
        addAndMakeVisible (stRow);
        addAndMakeVisible (enRow);
        for (auto* fb : { &fx1, &fx2 })
        {
            fb->addItem ("NO EFFECT", 1);
            for (int k = 0; k < NPFX; k++) fb->addItem (PFX_NAMES[k], k + 2);
            addAndMakeVisible (fb);
        }
        fx1.onChange = [this] { if (! loadingEd) ctx.core.setPadFx (edPad, 0, fx1.getSelectedId() - 2); };
        fx2.onChange = [this] { if (! loadingEd) ctx.core.setPadFx (edPad, 1, fx2.getSelectedId() - 2); };
        clipBox.onChange = [this] {
            if (loadingEd) return;
            int id = clipBox.getSelectedId();
            if (id == 1) ctx.core.setPadClip (edPad, {});
            else if (id >= 2 && id - 2 < boxDirs.size()) putClip (edPad, boxDirs[id - 2]);
        };
        items = ctx.core.clips().list();
    }
    void resized() override
    {
        mode.setBounds (660, 8, 608, 44);
        learnB.setBounds (660, 58, 300, 40);
        clearB.setBounds (968, 58, 300, 40);
        list.setBounds (660, 156, 608, 196);
        clipBox.setBounds (660, 392, 380, 32);
        stRow.setBounds (660, 430, 284, 32); stM.setBounds (948, 430, 44, 32); stP.setBounds (996, 430, 44, 32);
        enRow.setBounds (660, 468, 284, 32); enM.setBounds (948, 468, 44, 32); enP.setBounds (996, 468, 44, 32);
        fx1.setBounds (754, 506, 141, 32); fx2.setBounds (899, 506, 141, 32);
        playB.setBounds (660, 546, 186, 38); clearPadB.setBounds (854, 546, 186, 38);
        view.setBounds (1048, 392, 220, 138);
    }
    juce::Rectangle<int> tile (int i) const   // pad 1 bottom left, like the MPC
    {
        int c = i % 4, r = 3 - i / 4;
        return { 12 + c * 158, 8 + r * 158, 150, 150 };
    }
    int padAt (juce::Point<int> p) const
    {
        for (int i = 0; i < NUM_PADS; i++) if (tile (i).contains (p)) return i;
        return -1;
    }
    void paint (juce::Graphics& g) override
    {
        int lp = ctx.core.learning();
        int m = ctx.core.getPadMode();
        auto vs = ctx.core.stateCopy();
        for (int i = 0; i < NUM_PADS; i++)
        {
            auto r = tile (i).toFloat();
            float fl = ctx.core.padFlash (i);
            g.setColour (col::panel2);
            g.fillRoundedRectangle (r, 12);
            bool clipPad = (m == PM_CLIP || m == PM_SEQ) && vs.pclip[i] >= 0;
            if (clipPad && thumb[i].isValid())
            {
                g.saveState();
                juce::Path clip;
                clip.addRoundedRectangle (r.reduced (2), 11);
                g.reduceClipRegion (clip);
                g.setOpacity (0.75f);
                g.drawImage (thumb[i], r.reduced (2), juce::RectanglePlacement::fillDestination);
                g.restoreState();
                g.setColour (juce::Colours::black.withAlpha (0.45f));
                g.fillRoundedRectangle (r.withTop (r.getBottom() - 56).reduced (2, 2), 10);
            }
            if (fl > 0) { g.setGradientFill (neon (r)); g.setOpacity (fl * 0.8f); g.fillRoundedRectangle (r, 12); g.setOpacity (1); }
            bool hot = dropPad == i;
            g.setColour (hot ? col::green : lp == i ? col::gold : i == edPad ? col::cyan : col::line.brighter (0.2f));
            g.drawRoundedRectangle (r.reduced (1), 12, hot ? 5.0f : lp == i || i == edPad ? 3.5f : 1.5f);
            g.setColour (juce::Colours::white);
            g.setFont (bebas (34));
            g.drawText (juce::String (i + 1), r.reduced (12, 6).toNearestInt(), juce::Justification::topLeft);
            juce::String what, fxs;
            if (m == PM_FX) what = FX_NAMES[i];
            else if (m == PM_CLIP || m == PM_SEQ)
            {
                auto pc = vs.pclip[i] >= 0 ? ctx.core.bankClip (vs.pclip[i]) : nullptr;
                what = pc ? pc->name.toUpperCase() : juce::String ("DROP A CLIP");
                for (int k = 0; k < 2; k++) if (vs.pfx[i][k] >= 0) fxs << (fxs.isEmpty() ? "+ " : " + ") << PFX_NAMES[vs.pfx[i][k]];
            }
            else
            {
                int k = 0;
                auto cat = ctx.core.getCategory();
                for (auto& e : ctx.core.presets())
                    if (e.category() == cat) { if (k++ == i) { what = e.name(); break; } }
            }
            g.setColour (clipPad || m != PM_CLIP ? col::ink : col::dim);
            g.setFont (bebas (19));
            auto tr = clipPad ? r.withTop (r.getBottom() - 58).reduced (8, 2) : r.reduced (10, 46);
            g.drawFittedText (lp == i ? "HIT IT NOW" : hot ? "DROP HERE" : what, tr.withTrimmedBottom (clipPad && fxs.isNotEmpty() ? 18 : 0).toNearestInt(),
                              juce::Justification::centred, 2);
            if (fxs.isNotEmpty())
            {
                g.setColour (col::gold);
                g.setFont (bebas (14));
                g.drawFittedText (fxs, tr.withTop (tr.getBottom() - 18).toNearestInt(), juce::Justification::centred, 1);
            }
            if (! clipPad)
            {
                g.setColour (col::dim);
                g.setFont (bebas (15));
                g.drawText (ctx.core.padLabel (i), r.reduced (10, 8).toNearestInt(), juce::Justification::bottomLeft);
            }
        }
        g.setColour (col::ink);
        g.setFont (bebas (20));
        g.drawFittedText (ctx.core.padStatus(), 660, 104, 608, 22, juce::Justification::left, 1);
        g.setColour (col::cyan);
        g.setFont (bebas (18));
        g.drawText ("YOUR CLIPS: DRAG ONE ONTO A PAD (OR DROP VIDEOS FROM YOUR PC STRAIGHT ONTO A PAD)", 660, 132, 608, 22, juce::Justification::left);
        g.drawText ("PAD " + juce::String (edPad + 1) + " (CLICK A PAD TO EDIT IT)", 660, 366, 380, 24, juce::Justification::left);
        g.setColour (col::dim);
        g.setFont (bebas (17));
        g.drawText ("FX ON HIT", 660, 506, 92, 32, juce::Justification::left);
        g.setFont (sans (12));
        g.drawFittedText ("MIDI: NOTES 36-51 = PADS 1-16 (ANY CHANNEL) OR LEARN. MPC 2: LOAD \"JF VIZ PADS\" ON THE PAD TRACK. "
                          "DROPPING A CLIP SWITCHES THE PADS TO CLIPS. -1/+1 = ONE FRAME.",
                          1048, 536, 220, 100, juce::Justification::topLeft, 7);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        int i = padAt (e.getPosition());
        if (i < 0) return;
        down = i; edPad = i; edSig = -1;
        ctx.core.padFromUi (i, 1.0f);
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { if (down >= 0) ctx.core.padFromUi (down, 0.0f); down = -1; }

    /* drag from the clip list */
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("clip:"); }
    void itemDragMove (const SourceDetails& d) override { setDrop (padAt (d.localPosition)); }
    void itemDragExit (const SourceDetails&) override { setDrop (-1); }
    void itemDropped (const SourceDetails& d) override
    {
        setDrop (-1);
        int p = padAt (d.localPosition);
        if (p >= 0) putClip (p, juce::File (d.description.toString().fromFirstOccurrenceOf ("clip:", false, false)));
    }
    /* drop videos from Explorer / Finder: one per pad, starting at the pad under the mouse */
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (auto& f : files) if (isVideoFile (juce::File (f))) return true;
        return false;
    }
    void fileDragMove (const juce::StringArray&, int x, int y) override { setDrop (padAt ({ x, y })); }
    void fileDragExit (const juce::StringArray&) override { setDrop (-1); }
    void filesDropped (const juce::StringArray& files, int x, int y) override
    {
        setDrop (-1);
        int p = padAt ({ x, y });
        if (p < 0) p = edPad;
        for (auto& fn : files)
        {
            juce::File f (fn);
            if (! isVideoFile (f)) continue;
            auto dir = ClipLibrary::cacheFor (f);
            if (ClipData::open (dir)) putClip (p, dir);
            else { ctx.core.clips().import (f); waiting.push_back ({ p, f }); }
            p = (p + 1) % NUM_PADS;
        }
        edSig = -1;
        repaint();
    }

    void refresh() override
    {
        mode.set (ctx.core.getPadMode());
        learnB.setOn (ctx.core.learning() >= 0);
        learnB.setButtonText (ctx.core.learning() >= 0 ? "STOP LEARN" : "LEARN 1-16");
        if (++tick % 10 == 0)
        {
            auto n = ctx.core.clips().list();
            bool changed = n.size() != items.size();
            for (size_t i = 0; ! changed && i < n.size(); i++)
                changed = n[i].file != items[i].file || n[i].imported != items[i].imported || n[i].importing != items[i].importing;
            if (changed) { items = n; list.updateContent(); list.repaint(); }
            /* videos dropped before they were imported: on the pad as soon as they are ready */
            for (auto it = waiting.begin(); it != waiting.end();)
            {
                bool done = false, failed = false;
                for (auto& li : items)
                    if (li.file == it->second) { done = li.imported; failed = li.failed; }
                if (done) putClip (it->first, ClipLibrary::cacheFor (it->second));
                if (done || failed) it = waiting.erase (it); else ++it;
            }
        }
        auto vs = ctx.core.stateCopy();
        for (int p = 0; p < NUM_PADS; p++)   /* tile pictures: the pad's clip at its start */
        {
            auto pc = vs.pclip[p] >= 0 ? ctx.core.bankClip (vs.pclip[p]) : nullptr;
            if (pc.get() == thumbFor[p] && vs.st[p] == thumbAt[p]) continue;
            thumbFor[p] = pc.get(); thumbAt[p] = vs.st[p];
            thumb[p] = {};
            std::vector<uint32_t> px;
            int w, h;
            if (pc && pc->decode (vs.st[p], px, w, h))
            {
                juce::Image full (juce::Image::ARGB, w, h, false);
                juce::Image::BitmapData bd (full, juce::Image::BitmapData::writeOnly);
                for (int y = 0; y < h; y++) memcpy (bd.getLinePointer (y), px.data() + (size_t) y * w, (size_t) w * 4);
                thumb[p] = full.rescaled (150, 94, juce::Graphics::mediumResamplingQuality);
            }
        }
        repaint (0, 0, 652, TH);
        repaint (660, 100, 608, 30);
        refreshEditor (vs);
    }
    void syncViews() override { view.sync(); }
private:
    VizView view;
    juce::ListBox list;
    std::vector<ClipLibrary::Item> items;
    std::vector<std::pair<int, juce::File>> waiting;
    juce::Image thumb[NUM_PADS];
    const void* thumbFor[NUM_PADS] = {};
    int thumbAt[NUM_PADS] = {};
    int down = -1, tick = 0, dropPad = -1;
    Seg mode { { "CLIPS", "SCENE SEQ", "PRESETS", "FX" }, {} };
    Btn learnB { "LEARN 1-16", [this] { if (ctx.core.learning() >= 0) ctx.core.stopLearn(); else ctx.core.startLearn(); } },
        clearB { "CLEAR MAP", [this] { ctx.core.clearMap(); } };
    int edPad = 0, edSig = -1, edTick = 0, edFrames = -1;
    bool loadingEd = false, boxInit = false;
    juce::ComboBox clipBox, fx1, fx2;
    juce::Array<juce::File> boxDirs;

    void setDrop (int p) { if (p != dropPad) { dropPad = p; repaint (0, 0, 652, TH); } }
    void putClip (int pad, const juce::File& dir)
    {
        ctx.core.setPadClip (pad, dir);
        int m = ctx.core.getPadMode();
        if (m != PM_CLIP && m != PM_SEQ) ctx.core.setPadMode (PM_CLIP);   /* so the pad fires its clip */
        edPad = pad; edSig = -1;
    }
    /* the clip list: a drag source */
    int getNumRows() override { return (int) items.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (row < 0 || row >= (int) items.size()) return;
        auto& it = items[(size_t) row];
        if (sel) { g.setColour (col::panel2.brighter (0.2f)); g.fillRoundedRectangle (2, 2, (float) w - 4, (float) h - 4, 6); }
        g.setColour (it.imported ? col::ink : col::dim);
        g.setFont (bebas (19));
        g.drawText ((it.imported ? juce::String ("::  ") : juce::String ("    ")) + it.name.toUpperCase(), 10, 0, w - 130, h, juce::Justification::centredLeft);
        juce::String st = it.importing ? "IMPORTING" : it.imported ? "DRAG ME" : it.failed ? "FAILED" : "NEW";
        g.setColour (it.imported ? col::green : it.failed ? col::red : col::cyan);
        g.setFont (bebas (15));
        g.drawText (st, w - 120, 0, 110, h, juce::Justification::centredRight);
    }
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override
    {
        if (rows.isEmpty()) return {};
        int r = rows[0];
        if (r < 0 || r >= (int) items.size()) return {};
        if (! items[(size_t) r].imported) { ctx.core.clips().import (items[(size_t) r].file); return {}; }
        return "clip:" + ClipLibrary::cacheFor (items[(size_t) r].file).getFullPathName();
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override   /* double-click: onto the pad being edited */
    {
        if (row < 0 || row >= (int) items.size()) return;
        auto& it = items[(size_t) row];
        if (! it.imported) { ctx.core.clips().import (it.file); return; }
        putClip (edPad, ClipLibrary::cacheFor (it.file));
    }

    void refreshEditor (const vstate_t& vs)
    {
        int b = vs.pclip[edPad];
        auto pc = b >= 0 ? ctx.core.bankClip (b) : nullptr;
        int n = pc ? pc->frames() : 0;
        if (++edTick % 15 == 0 || ! boxInit)
        {
            juce::Array<juce::File> dirs;
            juce::StringArray names;
            for (auto& it : items)
                if (it.imported) { dirs.add (ClipLibrary::cacheFor (it.file)); names.add (it.name.toUpperCase()); }
            for (int k = 0; k < NSLICE; k++)   /* clips on pads that are not in the folder list */
                if (ctx.core.bankDir (k) != juce::File() && ! dirs.contains (ctx.core.bankDir (k)))
                    if (auto bc = ctx.core.bankClip (k)) { dirs.add (ctx.core.bankDir (k)); names.add (bc->name.toUpperCase()); }
            if (dirs != boxDirs || ! boxInit)
            {
                boxInit = true;
                boxDirs = dirs;
                loadingEd = true;
                clipBox.clear (juce::dontSendNotification);
                clipBox.addItem ("NO CLIP ON THIS PAD", 1);
                for (int k = 0; k < names.size(); k++) clipBox.addItem (names[k], k + 2);
                loadingEd = false;
                edSig = -1;
            }
        }
        int sig = b * 1000003 + vs.st[edPad] * 7919 + vs.en[edPad] + n * 31 + edPad * 977 + vs.pfx[edPad][0] * 13 + vs.pfx[edPad][1] * 17;
        if (sig == edSig) return;
        edSig = sig;
        loadingEd = true;
        int id = 1;
        if (b >= 0) { int k = boxDirs.indexOf (ctx.core.bankDir (b)); if (k >= 0) id = k + 2; }
        clipBox.setSelectedId (id, juce::dontSendNotification);
        fx1.setSelectedId (vs.pfx[edPad][0] + 2, juce::dontSendNotification);
        fx2.setSelectedId (vs.pfx[edPad][1] + 2, juce::dontSendNotification);
        if (n != edFrames)
        {
            edFrames = n;
            stRow.s.setRange (0, juce::jmax (1, n - 1), 1);
            enRow.s.setRange (1, juce::jmax (2, n), 1);
        }
        stRow.set (vs.st[edPad]);
        enRow.set (vs.en[edPad]);
        for (auto* c : { (juce::Component*) &stRow, (juce::Component*) &enRow, (juce::Component*) &stM, (juce::Component*) &stP,
                         (juce::Component*) &enM, (juce::Component*) &enP, (juce::Component*) &clearPadB })
            c->setEnabled (n > 0);
        loadingEd = false;
        repaint (660, 360, 380, 30);
    }
    void moveRange (int dSt, int dEn)
    {
        auto vs = ctx.core.stateCopy();
        if (vs.pclip[edPad] < 0) return;
        ctx.core.setPadRange (edPad, vs.st[edPad] + dSt, vs.en[edPad] + dEn);
    }
    static juce::String secs (double f) { return juce::String (f / CLIP_FPS, 2) + " S"; }
    Row stRow { "START", 0, 1, 1, [this] (double v) {
                    if (loadingEd) return;
                    auto vs = ctx.core.stateCopy();
                    ctx.core.setPadRange (edPad, (int) v, juce::jmax ((int) v + 1, vs.en[edPad]));
                }, [] (double v) { return secs (v); } },
        enRow { "END", 1, 2, 1, [this] (double v) {
                    if (loadingEd) return;
                    auto vs = ctx.core.stateCopy();
                    ctx.core.setPadRange (edPad, juce::jmin (vs.st[edPad], (int) v - 1), (int) v);
                }, [] (double v) { return secs (v); } };
    Btn stM { "-1", [this] { moveRange (-1, 0); } }, stP { "+1", [this] { moveRange (1, 0); } },
        enM { "-1", [this] { moveRange (0, -1); } }, enP { "+1", [this] { moveRange (0, 1); } },
        playB { "PLAY THIS PAD", [this] {
            ctx.core.padFromUi (edPad, 1.0f);
            juce::Component::SafePointer<PadsTab> sp (this);
            int p = edPad;
            juce::Timer::callAfterDelay (250, [sp, p] { if (sp) sp->ctx.core.padFromUi (p, 0.0f); });
        } },
        clearPadB { "CLEAR PAD", [this] { ctx.core.setPadClip (edPad, {}); ctx.core.setPadFx (edPad, 0, -1); ctx.core.setPadFx (edPad, 1, -1); edSig = -1; } };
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
