/* JF VIZ Desktop (JJ DA PLUG): the plug-in. MIT (JUCE under its own licence). */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Log.h"

static const std::vector<std::string>& presetNames()
{
    static const std::vector<std::string> n = [] {
        std::vector<std::string> v { "INIT" };
        preset_t p;
        for (int i = 0; i < preset_factory_count(); i++) { preset_factory (i, &p); v.push_back (p.name); }
        return v;
    }();
    return n;
}

juce::AudioProcessorValueTreeState::ParameterLayout JFVizProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int h = 0; h < jv::NUM_MACROS; h++)   /* host order: Q-Links 1-8 macros, 9-16 effects, then the rest */
    {
        const int i = jv::HOST_ORDER[h];
        auto attr = juce::AudioParameterFloatAttributes();
        if (i == jv::M_PRESET)
            attr = attr.withStringFromValueFunction ([] (float v, int) {
                auto& n = presetNames();
                return juce::String (n[(size_t) juce::jlimit (0, (int) n.size() - 1, (int) std::lround (v * (float) (n.size() - 1)))]);
            });
        else
            attr = attr.withStringFromValueFunction ([i] (float v, int) { return juce::String::fromUTF8 (jv::macroText (i, v).c_str()); });
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { jv::MACRO_IDS[i], 1 }, jv::MACRO_NAMES[i],
                                                            juce::NormalisableRange<float> (0.0f, 1.0f), jv::macroDefault (i), attr));
    }
    return l;
}

JFVizProcessor::JFVizProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "JFViz", layout())
{
    jv::installCrashNote();
    jv::logStep ("--- JF VIZ %s: new instance in %s (%s)", JucePlugin_VersionString,
                 juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toRawUTF8(),
                 juce::AudioProcessor::getWrapperTypeDescription (wrapperType));
    std::atomic<float>* raw[jv::NUM_MACROS];
    for (int i = 0; i < jv::NUM_MACROS; i++) raw[i] = params.getRawParameterValue (jv::MACRO_IDS[i]);
    vc = std::make_unique<jv::Core> (raw, [this] (float v) {
        if (auto* p = params.getParameter (jv::MACRO_IDS[jv::M_PRESET])) p->setValueNotifyingHost (v);
    });
    jv::logStep ("core ready");
}

JFVizProcessor::~JFVizProcessor()
{
    jv::logStep ("instance closing");
    vc.reset();
    jv::logStep ("instance closed");
    jv::removeCrashNote();
}

void JFVizProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    jv::logStep ("prepareToPlay %.0f Hz, %d samples", sampleRate, samplesPerBlock);
    vc->prepare (sampleRate);
}

bool JFVizProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet(), in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return in == out || in.isDisabled();
}

void JFVizProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    if (! firstBlock) { firstBlock = true; jv::logStep ("first audio block: %d samples, %d channels, %d MIDI events", n, buffer.getNumChannels(), midi.getNumEvents()); }
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); c++) buffer.clear (c, 0, n);
    const int ch = juce::jmin (2, buffer.getNumChannels());
    if (ch > 0) vc->audio (buffer.getArrayOfReadPointers(), ch, n);   /* the sound passes through untouched */
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) vc->midiNote (m.getChannel(), m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff()) vc->midiNote (m.getChannel(), m.getNoteNumber(), 0.0f);
    }
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            vc->transport (pos->getPpqPosition().orFallback (0.0), pos->getBpm().orFallback (0.0), pos->getIsPlaying());
}

juce::AudioProcessorEditor* JFVizProcessor::createEditor()
{
    jv::logStep ("open editor");
    auto* e = new JFVizEditor (*this);
    jv::logStep ("editor open");
    return e;
}

int JFVizProcessor::getNumPrograms() { return (int) presetNames().size(); }
int JFVizProcessor::getCurrentProgram()
{
    int i = vc->currentIndex();
    return i < vc->numFactory() ? i : 0;
}
void JFVizProcessor::setCurrentProgram (int i)
{
    /* any thread: only move the parameter, the render thread loads the preset */
    if (auto* p = params.getParameter (jv::MACRO_IDS[jv::M_PRESET]))
        p->setValueNotifyingHost ((float) juce::jlimit (0, getNumPrograms() - 1, i) / (float) juce::jmax (1, getNumPrograms() - 1));
}
const juce::String JFVizProcessor::getProgramName (int i)
{
    auto& n = presetNames();
    return i >= 0 && i < (int) n.size() ? juce::String (n[(size_t) i]) : juce::String();
}

void JFVizProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    jv::logStep ("save state");
    juce::ValueTree t ("JFViz");
    t.setProperty ("version", 1, nullptr);
    t.setProperty ("tab", lastTab, nullptr);
    t.setProperty ("scale", uiScale, nullptr);
    t.setProperty ("core", juce::JSON::toString (vc->getState(), true), nullptr);
    t.appendChild (params.copyState(), nullptr);
    if (auto xml = t.createXml()) copyXmlToBinary (*xml, destData);
}

void JFVizProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    jv::logStep ("load state: %d bytes", sizeInBytes);
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) { jv::logStep ("load state: not ours, ignored"); return; }
    auto t = juce::ValueTree::fromXml (*xml);
    if (! t.hasType ("JFViz")) return;
    lastTab = t.getProperty ("tab", 0);
    uiScale = (float) (double) t.getProperty ("scale", 1.0);
    auto p = t.getChildWithName (params.state.getType());
    if (p.isValid()) params.replaceState (p);
    vc->setState (juce::JSON::parse (t.getProperty ("core", "").toString()));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new JFVizProcessor(); }
