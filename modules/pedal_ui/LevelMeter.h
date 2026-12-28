#pragma once
// IN and OUT peak meters: the audio thread writes each block's peaks, the editor take()s
// the largest since its last look. Clips (peaks over 0 dBFS) latch their largest
// overage until clearClips(), so a clip shows even if the editor was closed. No JUCE,
// no allocation.
#include <algorithm>
#include <atomic>
#include <cmath>

namespace ped
{
constexpr float floorDb = -100.0f;

struct Reading
{
    float inDb = floorDb, outDb = floorDb;
};

// How far over 0 dBFS the largest clip went, in dB; 0 = no clip.
struct Clips
{
    float inDb = 0, outDb = 0;
};

inline float toDb (float peak) { return peak > 0.0f ? std::max (floorDb, 20.0f * std::log10 (peak)) : floorDb; }

class LevelMeter
{
public:
    // The block as it arrives, before the plugin runs in place.
    void input (const float* l, const float* r, int n)
    {
        const float p = peak (l, r, n);
        raise (in, p);
        raise (inMax, p);
    }
    // The same block after the plugin.
    void output (const float* l, const float* r, int n)
    {
        const float p = peak (l, r, n);
        raise (out, p);
        raise (outMax, p);
    }
    // The largest peaks since the last take() (message thread).
    Reading take() { return { toDb (in.exchange (0.0f)), toDb (out.exchange (0.0f)) }; }
    // The largest overage over 0 dBFS since the last clearClips().
    Clips clips() const { return { over (inMax.load()), over (outMax.load()) }; }
    void clearClips()
    {
        inMax.store (0.0f);
        outMax.store (0.0f);
    }

private:
    static float over (float peak) { return peak > 1.0f ? toDb (peak) : 0.0f; }
    static float peak (const float* l, const float* r, int n)
    {
        float p = 0.0f;
        for (int i = 0; i < n; ++i)
            p = std::max ({ p, std::abs (l[i]), std::abs (r[i]) });
        return p;
    }
    static void raise (std::atomic<float>& a, float v)
    {
        float old = a.load();
        while (v > old && ! a.compare_exchange_weak (old, v)) {}
    }
    std::atomic<float> in { 0.0f }, out { 0.0f }, inMax { 0.0f }, outMax { 0.0f };
};

// What the editor shows: each new peak, or the last one falling at fallDbPerSecond.
struct Display
{
    void update (Reading r, float timerHz, float fallDbPerSecond = 36.0f)
    {
        const float fall = fallDbPerSecond / std::max (1.0f, timerHz);
        inDb = std::max (r.inDb, inDb - fall);
        outDb = std::max (r.outDb, outDb - fall);
    }
    float inDb = floorDb, outDb = floorDb;
};
} // namespace ped
