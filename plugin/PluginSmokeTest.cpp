// Headless smoke test: instantiate the plugin, run audio through every
// oversampling setting and check that the output is finite and non-silent.
#include "PluginProcessor.h"
#include <cmath>
#include <cstdio>

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    auto& p = dynamic_cast<StandelProcessor&> (*proc);
    const double fs = 48000.0;
    const int bs = 256;
    p.setPlayConfigDetails (2, 2, fs, bs);
    p.prepareToPlay (fs, bs);
    juce::MidiBuffer midi;
    int failures = 0;
    for (int q = 0; q < 3; ++q)
    {
        p.apvts.getParameter ("quality")->setValueNotifyingHost ((float) q / 2.0f);
        p.apvts.getParameter ("volume1")->setValueNotifyingHost (0.7f);
        juce::AudioBuffer<float> buf (2, bs);
        double energy = 0; bool finite = true;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int blocks = (int) (fs * 2.0 / bs);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < bs; ++i)
            {
                const float x = 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * (b * bs + i) / fs);
                buf.setSample (0, i, x); buf.setSample (1, i, x);
            }
            p.processBlock (buf, midi);
            for (int i = 0; i < bs; ++i)
            {
                const float y = buf.getSample (0, i);
                finite &= std::isfinite (y);
                if (b > blocks / 2) energy += (double) y * y;
            }
        }
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const double rms = std::sqrt (energy / (blocks / 2 * bs));
        std::printf ("oversampling %dx: rms %.4f finite %d latency %d  cpu %.1f%%\n", 1 << q, rms, (int) finite,
                     p.getLatencySamples(), ms / 2000.0 * 100.0);
        if (! finite || rms < 1e-4 || rms > 4.0) ++failures;
    }
    juce::MemoryBlock state;
    p.getStateInformation (state);
    p.setStateInformation (state.getData(), (int) state.getSize());
    std::printf (failures ? "FAILED\n" : "OK\n");
    return failures;
}
