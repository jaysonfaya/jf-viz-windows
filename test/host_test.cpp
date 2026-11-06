/* JF VIZ Desktop: host test. Loads the built VST3 like a DAW does and checks: description (effect, JJ DA PLUG), 16 macro
 * parameters, audio passes through bit-exact at three sample rates and block sizes, the editor opens and renders, MIDI pads,
 * the PRESET parameter, programs, state round trip. Usage: jv_host_test <path of JF VIZ.vst3> */
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include <cstdio>

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (! (c)) { fails++; printf ("FAIL %d  ", __LINE__); printf (__VA_ARGS__); printf ("\n"); } } while (0)

static std::unique_ptr<juce::XmlElement> unwrap (const juce::MemoryBlock& outer)
{
    auto x = juce::AudioProcessor::getXmlFromBinary (outer.getData(), (int) outer.getSize());
    if (! x || ! x->getChildByName ("IComponent")) return {};
    juce::MemoryBlock in;
    in.fromBase64Encoding (x->getChildByName ("IComponent")->getAllSubText());
    return juce::AudioProcessor::getXmlFromBinary (in.getData(), (int) in.getSize());
}

int main (int argc, char** argv)
{
    if (argc < 2) { printf ("usage: jv_host_test <plugin.vst3>\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI init;
    auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("jv_host_test");
    root.deleteRecursively();
    root.createDirectory();
    setenv ("JFVIZ_DATA", root.getFullPathName().toRawUTF8(), 1);

    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> descs;
    fmt.findAllTypesForFile (descs, argv[1]);
    CHECK (descs.size() == 1, "%d descriptions", descs.size());
    if (descs.isEmpty()) return 1;
    auto& d = *descs[0];
    CHECK (d.name == "JF VIZ" && d.manufacturerName == "JJ DA PLUG" && ! d.isInstrument, "description: %s / %s / %d", d.name.toRawUTF8(), d.manufacturerName.toRawUTF8(), (int) d.isInstrument);
    CHECK (d.category.contains ("Fx"), "category %s", d.category.toRawUTF8());

    const struct { double sr; int bs; } cfgs[] = { { 48000, 512 }, { 96000, 333 }, { 44100, 64 } };
    for (auto cfg : cfgs)
    {
        juce::String err;
        auto inst = fmt.createInstanceFromDescription (d, cfg.sr, cfg.bs, err);
        CHECK (inst != nullptr, "instance: %s", err.toRawUTF8());
        if (! inst) return 1;
        CHECK (inst->getTotalNumOutputChannels() == 2 && inst->getTotalNumInputChannels() == 2, "busses %d/%d", inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels());
        CHECK (inst->acceptsMidi(), "accepts MIDI");
        auto& ps = inst->getParameters();
        juce::StringArray names;
        for (auto* p : ps) names.add (p->getName (40));
        CHECK (ps.size() >= 16 && names.contains ("INTENSITY") && names.contains ("PRESET") && names.contains ("BEAT SENS"), "parameters (%d): %s", ps.size(), names.joinIntoString (",").toRawUTF8());
        CHECK (inst->getNumPrograms() >= 61, "programs %d", inst->getNumPrograms());
        inst->prepareToPlay (cfg.sr, cfg.bs);
        /* the editor (a viewer: the render thread runs) */
        std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
        CHECK (ed != nullptr, "editor");
        if (ed) ed->setVisible (true);

        /* audio passes through untouched, while MIDI pads arrive */
        juce::AudioBuffer<float> buf (2, cfg.bs), ref (2, cfg.bs);
        juce::MidiBuffer midi;
        double maxDiff = 0;
        uint32_t seed = 7;
        for (int k = 0; k < (int) (cfg.sr * 1.0) / cfg.bs; k++)
        {
            for (int c = 0; c < 2; c++)
                for (int i = 0; i < cfg.bs; i++) { seed = seed * 1664525u + 1013904223u; float v = ((seed >> 9) & 0xffff) / 65536.0f - 0.5f; buf.setSample (c, i, v); ref.setSample (c, i, v); }
            midi.clear();
            if (k % 20 == 0) midi.addEvent (juce::MidiMessage::noteOn (10, 36 + (k / 20) % 16, (juce::uint8) 110), 3);
            inst->processBlock (buf, midi);
            for (int c = 0; c < 2; c++)
                for (int i = 0; i < cfg.bs; i++) maxDiff = std::max (maxDiff, (double) std::abs (buf.getSample (c, i) - ref.getSample (c, i)));
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
        CHECK (maxDiff == 0, "%.0f/%d: audio passes through (max diff %g)", cfg.sr, cfg.bs, maxDiff);
        /* programs move the PRESET parameter */
        inst->setCurrentProgram (12);
        float pv = 0;
        for (auto* p : ps) if (p->getName (40) == "PRESET") pv = p->getValue();
        CHECK (std::abs (pv - 12.0f / (inst->getNumPrograms() - 1)) < 1e-4f, "program -> preset parameter %f", pv);
        juce::Thread::sleep (200);
        CHECK (inst->getCurrentProgram() == 12, "current program %d", inst->getCurrentProgram());
        CHECK (inst->getProgramName (0) == "INIT", "program 0 %s", inst->getProgramName (0).toRawUTF8());
        /* state round trip */
        juce::MemoryBlock st;
        inst->getStateInformation (st);
        auto x = unwrap (st);
        CHECK (x && x->hasTagName ("JFViz") && x->getStringAttribute ("core").contains ("JF VIZ preset"), "state");
        inst->setCurrentProgram (0);
        juce::Thread::sleep (150);
        inst->setStateInformation (st.getData(), (int) st.getSize());
        juce::Thread::sleep (150);
        for (auto* p : ps) if (p->getName (40) == "PRESET") printf ("after setState: preset param %f, program %d\n", p->getValue(), inst->getCurrentProgram());
        CHECK (inst->getCurrentProgram() == 12, "state brings the preset back (%d)", inst->getCurrentProgram());
        ed.reset();
        inst->releaseResources();
    }
    /* JF VIZ PADS (an instrument, separate DLL) gets the MIDI and passes it to JF VIZ: like MPC 2 */
    if (argc >= 3)
    {
        juce::OwnedArray<juce::PluginDescription> pd;
        fmt.findAllTypesForFile (pd, argv[2]);
        CHECK (pd.size() == 1 && pd[0]->isInstrument && pd[0]->name == "JF VIZ PADS", "JF VIZ PADS description");
        juce::String err;
        auto viz = fmt.createInstanceFromDescription (d, 48000, 512, err);
        auto pads = pd.isEmpty() ? nullptr : fmt.createInstanceFromDescription (*pd[0], 48000, 512, err);
        CHECK (viz && pads, "both instances: %s", err.toRawUTF8());
        if (viz && pads)
        {
            viz->prepareToPlay (48000, 512);
            pads->prepareToPlay (48000, 512);
            juce::AudioBuffer<float> b (2, 512);
            juce::MidiBuffer none, m;
            for (int k = 0; k < 40; k++)
            {
                b.clear();
                m.clear();
                if (k == 20) m.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100), 10);
                if (k == 22) m.addEvent (juce::MidiMessage::noteOff (1, 37), 10);
                pads->processBlock (b, m);
                CHECK (b.getMagnitude (0, 512) == 0.0f || k != 21, "PADS is silent");
                juce::AudioBuffer<float> v (2, 512);
                v.clear();
                viz->processBlock (v, none);
                juce::Thread::sleep (30);
            }
            juce::Thread::sleep (300);
        }
    }
    auto log = root.getChildFile ("log.txt");
    if (argc >= 3) CHECK (log.loadFileAsString().contains ("pad bus: first note from JF VIZ PADS (ch 1 note 37)"), "JF VIZ got the pad from JF VIZ PADS");
    CHECK (log.loadFileAsString().contains ("first audio block"), "log.txt written");
    printf ("%s: %d checks, %d failed\n", fails ? "FAILED" : "PASSED", checks, fails);
    return fails ? 1 : 0;
}
