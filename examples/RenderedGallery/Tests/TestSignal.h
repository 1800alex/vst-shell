#pragma once
#include "Processor.h"

/** Runs a chord with noise and a slow beat through the plug-in, so that meters and spectrum have something to show. */
struct TestSignal
{
    juce::Random random { 7 };
    int t = 0;
    float pink = 0.0f;
    void run (GalleryProcessor& p, int blocks)
    {
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i, ++t)
            {
                const float s = (float) t / 48000.0f;
                float x = 0.0f, a = 0.10f;
                for (float hz : { 55.0f, 110.0f, 165.0f, 330.0f, 660.0f, 1480.0f, 3300.0f, 7040.0f }) { x += a * std::sin (juce::MathConstants<float>::twoPi * hz * s); a *= 0.72f; }
                pink = 0.985f * pink + 0.12f * (random.nextFloat() - 0.5f);
                const float n = 40.0f * pink + 6.0f * (random.nextFloat() - 0.5f);
                b.setSample (0, i, 0.45f * x + 0.012f * n);
                b.setSample (1, i, 0.36f * x - 0.012f * n);
            }
            p.processBlock (b, midi);
        }
    }
};
