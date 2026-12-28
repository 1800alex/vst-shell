#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

/** A plain eight-voice synth, so that the MIDI page can be heard and the saturator has something to chew on. */
class Synth
{
public:
    void prepare (double rate) { sampleRate = rate; for (auto& v : voices) v = {}; }

    void midi (int status, int a, int b)
    {
        const int kind = status & 0xf0;
        if (kind == 0x90 && b > 0) start (a, b);
        else if (kind == 0x80 || kind == 0x90) { for (auto& v : voices) if (v.pitch == a) v.held = false; }
        else if (kind == 0xe0) bend = std::exp2 ((float) ((a | (b << 7)) - 8192) / 8192.0f / 6.0f);
        else if (kind == 0xb0 && a == 74) cutoff = (float) b / 127.0f;
        else if (kind == 0xb0 && a == 1) wheel = (float) b / 127.0f;
    }

    /** Adds `count` samples from `from` on. */
    void render (juce::AudioBuffer<float>& out, int from, int count)
    {
        const float rate = (float) sampleRate;
        for (auto& v : voices)
        {
            if (! v.held && v.level < 1.0e-4f) continue;
            const float hz = 440.0f * std::exp2 ((float) (v.pitch - 69) / 12.0f) * bend;
            const float up = 1.0f - std::exp (-1.0f / (0.004f * rate)), down = std::exp (-1.0f / (0.12f * rate)), fade = std::exp (-1.0f / (0.35f * rate));
            for (int i = 0; i < count; ++i)
            {
                v.level = v.held ? v.level + (v.velocity - v.level) * up : v.level * down;
                v.pluck *= fade;
                float x = 0.0f;
                for (int k = 0; k < 2; ++k)
                {
                    auto& p = v.phase[k];
                    const float step = juce::jmin (0.45f, hz * (k == 0 ? 1.0f : 1.005f + 0.01f * wheel) / rate);
                    p += step;
                    if (p >= 1.0f) p -= 1.0f;
                    x += 2.0f * p - 1.0f - blep (p, step);
                }
                const float f = juce::jmin (0.9f, 6.2832f * juce::jmin (0.4f * rate, hz * (1.5f + 9.0f * v.pluck * v.velocity) + 5000.0f * cutoff) / rate / 2.0f);
                v.low += f * (x - v.low);
                v.lower += f * (v.low - v.lower);
                const float y = v.lower * v.level * 0.045f;
                for (int c = 0; c < out.getNumChannels(); ++c) out.addSample (c, from + i, y);
            }
        }
    }

private:
    struct Voice { int pitch = -1; bool held = false; float velocity = 0.0f, level = 0.0f, pluck = 0.0f, phase[2] {}, low = 0.0f, lower = 0.0f; juce::uint32 age = 0; };
    static float blep (float p, float d)                // rounds the edge of the saw, against aliasing
    {
        if (p < d) { p /= d; return p + p - p * p - 1.0f; }
        if (p > 1.0f - d) { p = (p - 1.0f) / d; return p * p + p + p + 1.0f; }
        return 0.0f;
    }
    void start (int pitch, int velocity)
    {
        Voice* best = &voices[0];
        for (auto& v : voices) if (v.pitch == pitch) { best = &v; break; } else if (std::pair (v.held, v.age) < std::pair (best->held, best->age)) best = &v;
        best->pitch = pitch;
        best->held = true;
        best->velocity = (float) velocity / 127.0f;
        best->pluck = 1.0f;
        best->age = ++started;
    }

    std::array<Voice, 8> voices;
    double sampleRate = 48000.0;
    float bend = 1.0f, cutoff = 0.0f, wheel = 0.0f;
    juce::uint32 started = 0;
};
