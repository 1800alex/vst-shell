#include "Edits.h"
#include <map>
#include <random>

namespace med
{

Tick Grid::floorIndex (Tick t) const noexcept
{
    if (step <= 0) return 0;
    Tick i = (Tick) std::floor ((double) t / (double) step);
    if (line (i) > t) --i;                              // before a late line
    return i;
}

Tick Grid::snap (Tick t) const noexcept
{
    if (! on || step <= 0) return t;
    const auto i = floorIndex (t);
    const auto a = line (i), b = line (i + 1);
    return t - a < b - t ? a : b;
}

const std::vector<Scale>& scales()
{
    static const std::vector<Scale> all {
        { "Chromatic", 0xfff }, { "Major", 0xab5 }, { "Minor", 0x5ad }, { "Harmonic minor", 0x9ad }, { "Melodic minor", 0xaad },
        { "Dorian", 0x6ad }, { "Phrygian", 0x5ab }, { "Phrygian dominant", 0x5b3 }, { "Lydian", 0xad5 }, { "Mixolydian", 0x6b5 },
        { "Locrian", 0x56b }, { "Major pentatonic", 0x295 }, { "Minor pentatonic", 0x4a9 }, { "Blues", 0x4e9 },
        { "Diminished", 0xb6d }, { "Whole tone", 0x555 } };
    return all;
}

bool Key::contains (int pitch) const noexcept
{
    const auto& all = scales();
    const unsigned mask = scale >= 0 && scale < (int) all.size() ? all[(std::size_t) scale].mask : 0xfffu;
    return ((mask >> ((pitch + 120 - root) % 12)) & 1u) != 0;
}

int Key::nearest (int pitch) const noexcept
{
    for (int d = 0; d < 12; ++d)
    {
        if (pitch - d >= 0 && contains (pitch - d)) return pitch - d;
        if (pitch + d <= 127 && contains (pitch + d)) return pitch + d;
    }
    return pitch;
}

int Key::step (int pitch, int steps) const noexcept
{
    pitch = nearest (pitch);
    const int way = steps < 0 ? -1 : 1;
    for (int left = std::abs (steps); left > 0; --left)
    {
        int next = pitch + way;
        while (next >= 0 && next <= 127 && ! contains (next)) next += way;
        if (next < 0 || next > 127) break;
        pitch = next;
    }
    return pitch;
}

std::string pitchName (int pitch)
{
    static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return std::string (names[(pitch % 12 + 12) % 12]) + std::to_string (pitch / 12 - 1);
}

std::optional<std::pair<Tick, Tick>> extent (const Content& c, const Ids& ids)
{
    std::optional<std::pair<Tick, Tick>> r;
    for (const auto& n : c.notes)
        if (ids.contains (n.id))
            r = r ? std::pair (std::min (r->first, n.start), std::max (r->second, n.end())) : std::pair (n.start, n.end());
    return r;
}

std::string chordName (std::vector<int> pitches)
{
    if (pitches.size() < 3) return {};
    std::sort (pitches.begin(), pitches.end());
    unsigned set = 0;
    for (int p : pitches) set |= 1u << (p % 12);
    static const std::vector<std::pair<unsigned, const char*>> kinds {
        { 0x091, "" }, { 0x089, "m" }, { 0x049, "dim" }, { 0x111, "aug" }, { 0x0a1, "sus4" }, { 0x085, "sus2" },
        { 0x891, "maj7" }, { 0x491, "7" }, { 0x489, "m7" }, { 0x889, "m(maj7)" }, { 0x449, "m7b5" }, { 0x249, "dim7" },
        { 0x291, "6" }, { 0x289, "m6" }, { 0x095, "add9" }, { 0x08d, "m(add9)" }, { 0x895, "maj9" }, { 0x495, "9" }, { 0x48d, "m9" } };
    const int bass = pitches.front() % 12;
    const auto rooted = [&] (int root) -> std::string
    {
        const unsigned turned = ((set >> root) | (set << (12 - root))) & 0xfff;
        for (const auto& [mask, name] : kinds)
            if (mask == turned)
            {
                auto s = pitchName (root);
                s = s.substr (0, s.find_first_of ("-0123456789")) + name;
                if (root != bass) { auto b = pitchName (bass); s += "/" + b.substr (0, b.find_first_of ("-0123456789")); }
                return s;
            }
        return {};
    };
    for (int i = 0; i < 12; ++i)                        // the bass note first: C6 rather than Am7/C
        if (const int root = (bass + i) % 12; ((set >> root) & 1u) != 0)
            if (auto s = rooted (root); ! s.empty()) return s;
    return {};
}

//==============================================================================
namespace edits
{
namespace
{
template <typename F> void each (Content& c, const Ids& ids, F&& f) { for (auto& n : c.notes) if (ids.contains (n.id)) f (n); }

struct Range { int low = 127, high = 0; Tick first = std::numeric_limits<Tick>::max(); bool any = false; };
Range rangeOf (Content& c, const Ids& ids)
{
    Range r;
    each (c, ids, [&] (Note& n) { r.low = std::min (r.low, n.pitch); r.high = std::max (r.high, n.pitch); r.first = std::min (r.first, n.start); r.any = true; });
    return r;
}
}

void move (Content& c, const Ids& ids, Tick ticks, int semitones)
{
    const auto r = rangeOf (c, ids);
    if (! r.any) return;
    ticks = std::max (ticks, -r.first);
    semitones = std::clamp (semitones, -r.low, 127 - r.high);
    each (c, ids, [&] (Note& n) { n.start += ticks; n.pitch += semitones; });
}

void moveInKey (Content& c, const Ids& ids, int steps, const Key& key) { each (c, ids, [&] (Note& n) { n.pitch = key.step (n.pitch, steps); }); }
void fitToKey (Content& c, const Ids& ids, const Key& key) { each (c, ids, [&] (Note& n) { n.pitch = key.nearest (n.pitch); }); }

void resizeEnds (Content& c, const Ids& ids, Tick by, Tick shortest)
{
    each (c, ids, [&] (Note& n) { n.length = std::max (std::min (shortest, n.length), n.length + by); });
}

void resizeStarts (Content& c, const Ids& ids, Tick by, Tick shortest)
{
    each (c, ids, [&] (Note& n)
    {
        const auto end = n.end();
        n.start = std::clamp<Tick> (n.start + by, 0, end - std::min (shortest, n.length));
        n.length = end - n.start;
    });
}

void setVelocity (Content& c, const Ids& ids, int v) { each (c, ids, [&] (Note& n) { n.velocity = std::clamp (v, 1, 127); }); }
void addVelocity (Content& c, const Ids& ids, int by) { each (c, ids, [&] (Note& n) { n.velocity = std::clamp (n.velocity + by, 1, 127); }); }
void erase (Content& c, const Ids& ids) { std::erase_if (c.notes, [&] (const Note& n) { return ids.contains (n.id); }); }

void toggleMute (Content& c, const Ids& ids)
{
    bool allMuted = true;
    each (c, ids, [&] (Note& n) { allMuted = allMuted && n.muted; });
    each (c, ids, [&] (Note& n) { n.muted = ! allMuted; });
}

void quantize (Content& c, const Ids& ids, Grid grid, double strength, bool ends)
{
    grid.on = true;
    if (grid.step <= 0) return;
    const auto towards = [&] (Tick t) { return t + (Tick) std::llround (strength * (double) (grid.snap (t) - t)); };
    each (c, ids, [&] (Note& n)
    {
        const auto end = n.end();
        n.start = std::max<Tick> (0, towards (n.start));
        if (ends) n.length = std::max (towards (end) - n.start, std::min (grid.step, n.length));
    });
}

void humanize (Content& c, const Ids& ids, Tick time, int velocity, unsigned seed)
{
    std::mt19937 random (seed);
    const auto upTo = [&] (Tick most) { return (Tick) std::llround (((double) (random() % 20001) / 10000.0 - 1.0) * (double) most); };
    each (c, ids, [&] (Note& n)
    {
        n.start = std::max<Tick> (0, n.start + upTo (time));
        n.velocity = std::clamp (n.velocity + (int) upTo (velocity), 1, 127);
    });
}

void legato (Content& c, const Ids& ids)
{
    std::set<Tick> starts;
    each (c, ids, [&] (Note& n) { starts.insert (n.start); });
    each (c, ids, [&] (Note& n) { if (const auto next = starts.upper_bound (n.start); next != starts.end()) n.length = *next - n.start; });
}

void split (Content& c, const Ids& ids, Tick at)
{
    std::vector<Note> rest;
    each (c, ids, [&] (Note& n)
    {
        if (at <= n.start || at >= n.end()) return;
        auto r = n;
        r.id = 0;
        r.start = at;
        r.length = n.end() - at;
        n.length = at - n.start;
        rest.push_back (r);
    });
    c.notes.insert (c.notes.end(), rest.begin(), rest.end());
}

void join (Content& c, const Ids& ids)
{
    std::map<std::pair<int, int>, Note*> last;
    Ids gone;
    std::stable_sort (c.notes.begin(), c.notes.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    each (c, ids, [&] (Note& n)
    {
        auto*& before = last[{ n.channel, n.pitch }];
        if (before != nullptr && n.start <= before->end())
        {
            before->length = std::max (before->end(), n.end()) - before->start;
            gone.insert (n.id);
        }
        else before = &n;
    });
    erase (c, gone);
}

void reverse (Content& c, const Ids& ids)
{
    const auto e = extent (c, ids);
    if (e) each (c, ids, [&] (Note& n) { n.start = e->first + e->second - n.end(); });
}

void invert (Content& c, const Ids& ids)
{
    const auto r = rangeOf (c, ids);
    each (c, ids, [&] (Note& n) { n.pitch = r.low + r.high - n.pitch; });
}

void stretch (Content& c, const Ids& ids, double factor)
{
    const auto r = rangeOf (c, ids);
    if (! (factor > 0.0)) return;
    each (c, ids, [&] (Note& n)
    {
        n.start = r.first + (Tick) std::llround ((double) (n.start - r.first) * factor);
        n.length = std::max<Tick> (1, (Tick) std::llround ((double) n.length * factor));
    });
}

void clearOverlaps (Content& c, const Ids& keep)
{
    std::map<std::pair<int, int>, std::pair<std::vector<Note*>, std::vector<Note*>>> rows;      // those to keep, and the others
    for (auto& n : c.notes) if (keep.contains (n.id)) rows[{ n.channel, n.pitch }].first.push_back (&n);
    for (auto& n : c.notes) if (! keep.contains (n.id)) if (const auto r = rows.find ({ n.channel, n.pitch }); r != rows.end()) r->second.second.push_back (&n);
    Ids gone;
    for (auto& [row, both] : rows)
    {
        auto& [kept, others] = both;
        std::stable_sort (kept.begin(), kept.end(), [] (auto* a, auto* b) { return a->start < b->start; });
        Note* before = nullptr;
        for (auto* n : kept)                            // among themselves the later one cuts the earlier one
        {
            if (before != nullptr && n->start < before->end())
            {
                if (n->start == before->start) gone.insert (before->id);
                else before->length = n->start - before->start;
            }
            before = n;
        }
        for (const auto* k : kept)
        {
            if (gone.contains (k->id)) continue;
            for (auto* o : others)
            {
                if (o->start >= k->end() || o->end() <= k->start || gone.contains (o->id)) continue;
                if (o->start < k->start) o->length = k->start - o->start;
                else if (o->end() <= k->end()) gone.insert (o->id);
                else { o->length = o->end() - k->end(); o->start = k->end(); }      // loses its head
            }
        }
    }
    erase (c, gone);
}

Ids duplicate (Content& c, const Ids& ids, Tick by, Id& lastId)
{
    std::vector<Note> copies;
    Ids made;
    for (const auto& n : c.notes) lastId = std::max (lastId, n.id);
    for (const auto& p : c.points) lastId = std::max (lastId, p.id);
    each (c, ids, [&] (Note& n) { auto k = n; k.id = ++lastId; k.start += by; made.insert (k.id); copies.push_back (k); });
    c.notes.insert (c.notes.end(), copies.begin(), copies.end());
    return made;
}

//==============================================================================
void erasePoints (Content& c, int controller, Tick a, Tick b)
{
    if (a > b) std::swap (a, b);
    std::erase_if (c.points, [&] (const Point& p) { return p.controller == controller && p.at >= a && p.at < b; });
}

void drawPoints (Content& c, int controller, Tick a, int from, Tick b, int to, Tick step)
{
    if (a > b) { std::swap (a, b); std::swap (from, to); }
    step = std::max<Tick> (1, step);
    a = std::max<Tick> (0, a) / step * step;
    b = std::max<Tick> (0, b) / step * step;
    erasePoints (c, controller, a, b + step);
    int last = -1;
    for (Tick t = a; t <= b; t += step)
    {
        const double f = b > a ? (double) (t - a) / (double) (b - a) : 1.0;
        const int v = std::clamp ((int) std::lround (from + f * (to - from)), 0, controllerMax (controller));
        if (v != last) c.points.push_back ({ 0, t, controller, v, 0 });
        last = v;
    }
}

int valueAt (const Content& c, int controller, Tick t)
{
    int v = controllerRest (controller);
    Tick best = -1;
    for (const auto& p : c.points) if (p.controller == controller && p.at <= t && p.at >= best) { v = p.value; best = p.at; }
    return v;
}
}

} // namespace med
