/* JF VIZ Desktop (JJ DA PLUG): the plug-in. An insert effect: the sound passes through untouched, the visual listens.
 * MIDI notes play the pads. 16 automatable macros (the MPC version's Q-Link macros). */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "VizCore.h"

class JFVizProcessor : public juce::AudioProcessor
{
public:
    JFVizProcessor();
    ~JFVizProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "JF VIZ"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    jv::Core& core() { return *vc; }
    juce::AudioProcessorValueTreeState params;
    int lastTab = 0;
    float uiScale = 1.0f;

private:
    std::unique_ptr<jv::Core> vc;
    bool firstBlock = false;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JFVizProcessor)
};
