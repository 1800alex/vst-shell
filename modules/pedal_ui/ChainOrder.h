// The pedal order: which pedal runs first. No JUCE; used by the plugin (the Order
// parameter) and the GUI (the arrows, dragging, and where each pedal is drawn).
//
// An order lists the pedals in signal order, by the number they were built with
// (0 = the leftmost as built). Order 0 is the pedals as built. The orders are in
// lexicographic order, so a saved Order value always means the same thing.
// orders() allocates: call it when setting up, never on the audio thread.
#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace ped::chain
{
using Order = std::vector<int>;

inline std::vector<Order> orders (int n)
{
    Order o ((size_t) n);
    for (int i = 0; i < n; ++i)
        o[(size_t) i] = i;
    std::vector<Order> all;
    do
        all.push_back (o);
    while (std::next_permutation (o.begin(), o.end()));
    return all;
}

inline int indexOf (const Order& order)
{
    const auto all = orders ((int) order.size());
    return (int) (std::find (all.begin(), all.end(), order) - all.begin());
}

inline Order order (int n, int index)
{
    const auto all = orders (n);
    return all[(size_t) (index >= 0 && index < (int) all.size() ? index : 0)];
}

inline int slotOf (int n, int index, int pedal)
{
    const auto o = order (n, index);
    return (int) (std::find (o.begin(), o.end(), pedal) - o.begin());
}

// The order with pedal taken out and put in at slot (0 = first); the others keep
// their order. A slot past either end is that end.
inline int moved (int n, int index, int pedal, int slot)
{
    auto o = order (n, index);
    o.erase (std::find (o.begin(), o.end(), pedal));
    slot = std::clamp (slot, 0, n - 1);
    o.insert (o.begin() + slot, pedal);
    return indexOf (o);
}

// One arrow: dir -1 = one slot earlier (left), +1 = later. Nothing at the ends.
inline int step (int n, int index, int pedal, int dir)
{
    const int to = slotOf (n, index, pedal) + dir;
    return to < 0 || to >= n ? index : moved (n, index, pedal, to);
}

inline std::string name (int index, const std::vector<std::string>& pedals)
{
    std::string s;
    for (int p : order ((int) pedals.size(), index))
        s += (s.empty() ? "" : " > ") + pedals[(size_t) p];
    return s;
}

inline std::vector<std::string> names (const std::vector<std::string>& pedals)
{
    std::vector<std::string> all;
    for (int i = 0; i < (int) orders ((int) pedals.size()).size(); ++i)
        all.push_back (name (i, pedals));
    return all;
}

// Left edge of each pedal (by pedal number), laid out in order from x0 with gap between.
inline std::vector<float> lefts (const std::vector<float>& widths, int index, float x0, float gap)
{
    std::vector<float> x (widths.size());
    float at = x0;
    for (int p : order ((int) widths.size(), index))
    {
        x[(size_t) p] = at;
        at += widths[(size_t) p] + gap;
    }
    return x;
}

// Where a dragged pedal lands when let go at x: after every other pedal whose
// centre is left of x.
inline int dropSlot (const std::vector<float>& widths, int index, int pedal, float x, float x0, float gap)
{
    const auto left = lefts (widths, index, x0, gap);
    int slot = 0;
    for (int p = 0; p < (int) widths.size(); ++p)
        if (p != pedal && left[(size_t) p] + 0.5f * widths[(size_t) p] < x)
            ++slot;
    return slot;
}

// Where to draw the drop marker for a slot: in the gap before it, as laid out now.
inline float gapX (const std::vector<float>& widths, int index, int pedal, int slot, float x0, float gap)
{
    const auto left = lefts (widths, index, x0, gap);
    float x = x0 - 0.5f * gap;
    int seen = 0;
    for (int p : order ((int) widths.size(), index))
        if (p != pedal && seen++ < slot)
            x = left[(size_t) p] + widths[(size_t) p] + 0.5f * gap;
    return x;
}
} // namespace ped::chain
