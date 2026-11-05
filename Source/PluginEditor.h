/* JF VIZ Desktop (JJ DA PLUG): the editor. 1280 x 800 design, scales freely (50-200 %). */
#pragma once
#include "PluginProcessor.h"
#include "Tabs.h"

class JFVizEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit JFVizEditor (JFVizProcessor&);
    ~JFVizEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showTab (int i);
    void toggleFullScreen();
    void tick() { timerCallback(); }   // for the screenshot test
    static constexpr int W = 1280, H = 800;

private:
    class Content;
    JFVizProcessor& proc;
    jv::Look look;
    std::unique_ptr<Content> content;
    std::unique_ptr<jv::FullScreen> full;
    juce::ComponentBoundsConstrainer cons;
    int lastDisplay = 0, ticks = 0;
    void timerCallback() override;
};
