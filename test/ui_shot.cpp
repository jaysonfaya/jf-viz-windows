/* JF VIZ Desktop: renders every tab to a PNG (no window needed) while a beat plays. Usage: jv_ui_shot <out dir> [clip cache dir] */
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cmath>
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File out (argc > 1 ? argv[1] : "/tmp/jv_shots");
    out.createDirectory();
    if (! getenv ("JFVIZ_DATA")) setenv ("JFVIZ_DATA", "/tmp/jv_shot_data", 1);
    auto proc = std::make_unique<JFVizProcessor>();
    proc->prepareToPlay (48000, 512);
    auto& core = proc->core();
    if (argc > 2) core.setClip (juce::File (argv[2]));
    if (argc > 3)   /* a second clip: pads 1 and 2 get different clips, pad 2 fires STROBE too */
    {
        juce::Array<juce::File> picks { juce::File (argv[2]), juce::File (argv[3]) };
        core.picksToPads (picks, 0);
        core.setPadRange (0, 0, 60);
        core.setPadFx (1, 0, 2);
        core.setPadMode (PM_CLIP);
    }
    std::atomic<bool> stop { false };
    std::thread audio ([&] {
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        double t = 0, beat = 60.0 / 92;
        while (! stop)
        {
            for (int i = 0; i < 512; i++, t += 1.0 / 48000)
            {
                double ph = std::fmod (t, beat);
                float s = (float) (std::sin (2 * M_PI * (50 + 100 * std::exp (-ph * 30)) * ph) * std::exp (-ph * 8) * 0.8 + std::sin (t * 2 * M_PI * 220) * 0.05);
                double ph2 = std::fmod (t + beat / 2, beat * 2);
                if (ph2 < 0.15) s += (float) ((std::rand() / (double) RAND_MAX - 0.5) * std::exp (-ph2 * 25) * 0.6);
                b.setSample (0, i, s); b.setSample (1, i, s);
            }
            proc->processBlock (b, m);
            std::this_thread::sleep_for (std::chrono::microseconds (10600));
        }
    });
    auto* ed = dynamic_cast<JFVizEditor*> (proc->createEditor());
    ed->setVisible (true);
    core.addViewer();   // off screen, the views do not count themselves
    const char* names[] = { "viz", "presets", "edit", "fx", "clips", "pads", "rec", "info" };
    int presetFor[] = { 5, 39, 21, 47, 55, 0, 60, 0 };
    for (int t = 0; t < 8; t++)
    {
        core.selectPreset (argc > 2 && t == 4 ? 55 : presetFor[t]);
        ed->showTab (t);
        if (t == 5) core.midiNote (1, 40, 1.0f);
        for (int k = 0; k < 90; k++) { ed->tick(); juce::MessageManager::getInstance()->runDispatchLoopUntil (16); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        auto f = out.getChildFile (juce::String (t) + "_" + names[t] + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        png.writeImageToStream (img, os);
    }
    delete ed;
    stop = true;
    audio.join();
    juce::MemoryBlock st;
    proc->getStateInformation (st);
    proc->setStateInformation (st.getData(), (int) st.getSize());
    printf ("shots in %s\n", out.getFullPathName().toRawUTF8());
    return 0;
}
