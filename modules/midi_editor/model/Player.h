#pragma once
#include "Clip.h"
#include <array>
#include <atomic>

namespace med
{

/** Plays a clip on the audio thread. set() from the message thread at any time; process() neither locks, waits nor allocates. */
class Player
{
public:
    ~Player() { delete pending.exchange (nullptr); delete retired.exchange (nullptr); delete current; }

    /** The notes as they are now. */
    void set (const Content& c)
    {
        auto* s = new Sequence;
        for (const auto& n : c.notes)
            if (! n.muted) s->push_back ({ (double) n.start, (double) n.end(), 0, n.channel, n.pitch, n.velocity });
        for (const auto& p : c.points) s->push_back ({ (double) p.at, 0.0, 1, p.channel, p.controller, p.value });
        std::stable_sort (s->begin(), s->end(), [] (auto& a, auto& b) { return a.at < b.at || (! (b.at < a.at) && a.kind > b.kind); });   // controllers first
        delete pending.exchange (s);                    // one the audio thread hasn't fetched
        delete retired.exchange (nullptr);
    }

    struct Loop { bool on = false; double start = 0.0, end = 0.0; };

    /** One block: `ticks` from `from` on, in `samples`. `emit (sample, status, data1, data2)` gets the MIDI in order.
        Gives the position after it. */
    template <typename Emit> double process (double from, double ticks, int samples, bool playing, Loop loop, Emit&& emit)
    {
        fetch();
        if (! playing || current == nullptr || samples <= 0 || ! (ticks > 0.0)) { silence (0, emit); expected = -1.0; return from; }
        if (expected >= 0.0 && std::abs (from - expected) > 1.0) silence (0, emit);   // somebody moved the playhead
        const bool looping = loop.on && loop.end - loop.start >= 1.0;
        const double perTick = (double) samples / ticks;
        double left = ticks, done = 0.0;
        for (int turns = 0; left > 1.0e-9 && turns < 1000; ++turns)
        {
            const bool wraps = looping && from < loop.end && from + left >= loop.end;
            const double part = wraps ? loop.end - from : left;
            run (from, from + part, [&] (double t) { return std::clamp ((int) ((done + t - from) * perTick), 0, samples - 1); }, emit);
            done += part;
            left -= part;
            from += part;
            if (wraps) { silence (std::clamp ((int) (done * perTick), 0, samples - 1), emit); from = loop.start; }
        }
        expected = from;
        return from;
    }

private:
    struct Event { double at, end; int kind, channel, number, value; };
    using Sequence = std::vector<Event>;
    struct Sounding { double end; int channel, pitch; };

    void fetch()
    {
        if (retired.load() != nullptr) return;          // the message thread hasn't taken the last one away yet
        if (auto* s = pending.exchange (nullptr)) { retired.store (current); current = s; }
    }

    template <typename Emit> void silence (int sample, Emit&& emit)
    {
        for (int i = 0; i < count; ++i) emit (sample, 0x80 | sounding[(std::size_t) i].channel, sounding[(std::size_t) i].pitch, 0);
        count = 0;
    }

    /** Ends what ends up to `until`, earliest first. */
    template <typename Place, typename Emit> void finish (double until, Place&& place, Emit&& emit)
    {
        for (;;)
        {
            int next = -1;
            for (int i = 0; i < count; ++i)
                if (sounding[(std::size_t) i].end <= until && (next < 0 || sounding[(std::size_t) i].end < sounding[(std::size_t) next].end)) next = i;
            if (next < 0) return;
            stop (next, place (sounding[(std::size_t) next].end), emit);
        }
    }

    template <typename Emit> void stop (int i, int sample, Emit&& emit)
    {
        const auto s = sounding[(std::size_t) i];
        sounding[(std::size_t) i] = sounding[(std::size_t) --count];
        emit (sample, 0x80 | s.channel, s.pitch, 0);
    }

    template <typename Place, typename Emit> void run (double a, double b, Place&& place, Emit&& emit)
    {
        const auto first = std::lower_bound (current->begin(), current->end(), a, [] (const Event& e, double t) { return e.at < t; });
        for (auto it = first; it != current->end() && it->at < b; ++it)
        {
            const auto& e = *it;
            finish (e.at, place, emit);
            const int sample = place (e.at);
            if (e.kind == 0)
            {
                for (int i = 0; i < count; ++i)         // the same key again: let go of it first
                    if (sounding[(std::size_t) i].pitch == e.number && sounding[(std::size_t) i].channel == e.channel) { stop (i, sample, emit); break; }
                if (count == (int) sounding.size()) stop (0, sample, emit);
                sounding[(std::size_t) count++] = { e.end, e.channel, e.number };
                emit (sample, 0x90 | e.channel, e.number, e.value);
            }
            else if (e.number == pitchBend) emit (sample, 0xe0 | e.channel, e.value & 127, e.value >> 7);
            else if (e.number == channelPressure) emit (sample, 0xd0 | e.channel, e.value, 0);
            else emit (sample, 0xb0 | e.channel, e.number, e.value);
        }
        finish (std::nextafter (b, a), place, emit);    // what ends exactly at b belongs to the next block
    }

    std::atomic<Sequence*> pending { nullptr }, retired { nullptr };
    Sequence* current = nullptr;
    std::array<Sounding, 256> sounding {};
    int count = 0;
    double expected = -1.0;
};

} // namespace med
