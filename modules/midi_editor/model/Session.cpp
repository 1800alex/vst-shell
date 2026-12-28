#include "Session.h"

namespace med
{

int Viewport::rowOf (int pitch) const noexcept
{
    // from high to low
    const auto it = std::lower_bound (rows.begin(), rows.end(), pitch, std::greater<>());
    return it != rows.end() && *it == pitch ? (int) (it - rows.begin()) : -1;
}

int Viewport::pitchAt (double py) const noexcept
{
    if (rows.empty()) return 60;
    return rows[(std::size_t) std::clamp ((int) std::floor (row (py)), 0, (int) rows.size() - 1)];
}

void Viewport::clamp (Tick length)
{
    const double longest = std::max (1.0, (double) length * 1.25);
    ticksPerPixel = std::clamp (ticksPerPixel, 0.25, std::max (0.25, longest / std::max (1.0, width)));
    rowHeight = std::clamp (rowHeight, 3.0, 48.0);
    left = std::clamp (left, 0.0, std::max (0.0, longest - width * ticksPerPixel));
    const double shown = height / rowHeight, all = (double) rows.size();
    top = all <= shown ? (all - shown) * 0.5 : std::clamp (top, 0.0, all - shown);   // a few rows stand in the middle
}

void Viewport::zoomTime (double factor, double atX, Tick length)
{
    const double held = tick (atX);
    ticksPerPixel *= factor;
    clamp (length);
    left = held - atX * ticksPerPixel;
    clamp (length);
}

void Viewport::zoomRows (double factor, double atY, Tick length)
{
    const double held = row (atY);
    rowHeight /= factor;
    clamp (length);
    top = held - atY / rowHeight;
    clamp (length);
}

//==============================================================================
Session::Session (Clip& c) : clip (c)
{
    updateRows();
    listening = clip.changed().connect ([this]
    {
        const auto before = selected.size();
        Ids there;
        for (const auto& n : clip.get().notes) if (selected.contains (n.id)) there.insert (n.id);
        selected = std::move (there);
        if (! clip.isEditing()) updateRows();           // rows must not jump away under a drag
        if (selected.size() != before) changed();
    });
}

void Session::select (Ids ids) { if (ids != selected) { selected = std::move (ids); changed(); } }

void Session::selectAll()
{
    Ids all;
    for (const auto& n : clip.get().notes) all.insert (n.id);
    select (std::move (all));
}

void Session::updateRows()
{
    // what is in the middle stays there
    const int middle = view.pitchAt (view.height * 0.5);
    std::array<bool, 128> there {};
    if (options.rows == Rows::all) there.fill (true);
    if (options.rows == Rows::inKey) for (int p = 0; p < 128; ++p) there[(std::size_t) p] = options.key.contains (p);
    if (options.rows == Rows::named) for (const auto& [p, name] : options.rowNames) if (p >= 0 && p < 128) there[(std::size_t) p] = true;
    for (const auto& n : clip.get().notes) there[(std::size_t) n.pitch] = true;     // no note may be out of sight
    std::vector<int> rows;
    for (int p = 127; p >= 0; --p) if (there[(std::size_t) p]) rows.push_back (p);
    if (rows.empty()) for (int p = 72; p >= 48; --p) rows.push_back (p);
    if (rows == view.rows) return;
    view.rows = std::move (rows);
    int nearest = 0;
    for (int i = 0; i < (int) view.rows.size(); ++i)
        if (std::abs (view.rows[(std::size_t) i] - middle) < std::abs (view.rows[(std::size_t) nearest] - middle)) nearest = i;
    view.top = nearest + 0.5 - view.height * 0.5 / view.rowHeight;
    view.clamp (clip.get().length);
    changed();
}

template <typename F> void Session::apply (const std::string& name, F&& f, const std::string& key)
{
    if (selected.empty() || clip.isEditing()) return;
    clip.edit (name, [&] (Content& c) { f (c); edits::clearOverlaps (c, selected); }, key);
}

namespace { std::string count (const std::string& what, std::size_t n) { return n == 1 ? what + " note" : what + " " + std::to_string (n) + " notes"; } }

void Session::erase()
{
    if (! clip.isEditing()) clip.edit (count ("Delete", selected.size()), [&] (Content& c) { edits::erase (c, selected); });
}

void Session::copy() const
{
    if (selected.empty()) return;
    Content c;
    for (const auto& n : clip.get().notes) if (selected.contains (n.id)) c.notes.push_back (n);
    const auto from = options.grid.floor (c.notes.front().start);       // so that upbeats keep their place on the grid
    for (auto& n : c.notes) n.start -= from;
    clipboard() = std::move (c);
}

void Session::cut() { copy(); erase(); }

void Session::paste()
{
    if (! canPaste() || clip.isEditing()) return;
    Ids made;
    Tick end = 0;
    clip.edit (count ("Paste", clipboard().notes.size()), [&] (Content& c)
    {
        Id last = 0;
        for (const auto& n : c.notes) last = std::max (last, n.id);
        for (auto n : clipboard().notes)
        {
            n.id = ++last;
            n.start += cursorAt;
            end = std::max (end, n.end());
            made.insert (n.id);
            c.notes.push_back (n);
        }
        c.length = std::max (c.length, end);
        edits::clearOverlaps (c, made);
    });
    selected = std::move (made);
    const auto step = std::max<Tick> (1, options.grid.step);
    setCursor ((end + step - 1) / step * step);         // the next paste goes on from here
}

void Session::duplicate()
{
    const auto e = extent (clip.get(), selected);
    if (! e || clip.isEditing()) return;
    const auto step = std::max<Tick> (1, options.grid.step);
    const Tick first = options.grid.floor (e->first), by = std::max (step, (e->second - first + step - 1) / step * step);
    Ids made;
    clip.edit (count ("Duplicate", selected.size()), [&] (Content& c)
    {
        Id last = 0;
        made = edits::duplicate (c, selected, by, last);
        c.length = std::max (c.length, e->second + by);
        edits::clearOverlaps (c, made);
    });
    select (std::move (made));
}

void Session::nudge (int steps, int semitones)
{
    const Tick by = steps * (options.grid.on ? options.grid.step : ppq / 32);
    apply (steps != 0 ? "Nudge" : "Transpose", [&] (Content& c) { edits::move (c, selected, by, semitones); }, steps != 0 ? "nudge" : "transpose");
}

void Session::nudgeInKey (int steps) { apply ("Transpose in key", [&] (Content& c) { edits::moveInKey (c, selected, steps, options.key); }, "in key"); }
void Session::nudgeLength (int steps) { apply ("Length", [&] (Content& c) { edits::resizeEnds (c, selected, steps * (options.grid.on ? options.grid.step : ppq / 32)); }, "length"); }
void Session::quantize (double strength, bool ends) { apply ("Quantize", [&] (Content& c) { edits::quantize (c, selected, options.grid, strength, ends); }); }
void Session::humanize() { static unsigned seed = 1; ++seed; apply ("Humanize", [&] (Content& c) { edits::humanize (c, selected, ppq / 64, 8, seed); }); }
void Session::legato()     { apply ("Legato", [&] (Content& c) { edits::legato (c, selected); }); }
void Session::join()       { apply ("Join", [&] (Content& c) { edits::join (c, selected); }); }
void Session::reverse()    { apply ("Reverse", [&] (Content& c) { edits::reverse (c, selected); }); }
void Session::invert()     { apply ("Invert", [&] (Content& c) { edits::invert (c, selected); }); }
void Session::stretch (double f) { apply (f < 1.0 ? "Double speed" : "Half speed", [&] (Content& c) { edits::stretch (c, selected, f); }); }
void Session::fitToKey()   { apply ("Fit to key", [&] (Content& c) { edits::fitToKey (c, selected, options.key); }); }
void Session::toggleMute() { apply ("Mute", [&] (Content& c) { edits::toggleMute (c, selected); }); }
void Session::splitAt (Tick t) { apply ("Split", [&] (Content& c) { edits::split (c, selected, t); }); }
void Session::addVelocity (int by) { apply ("Velocity", [&] (Content& c) { edits::addVelocity (c, selected, by); }, "velocity"); }

void Session::zoomToFit (bool selectionOnly)
{
    Ids ids = selected;
    if (! selectionOnly) for (const auto& n : clip.get().notes) ids.insert (n.id);
    const auto e = extent (clip.get(), ids);
    double from = 0.0, to = (double) clip.get().length;
    if (selectionOnly && e) { from = (double) e->first; to = (double) e->second; }
    view.ticksPerPixel = (to - from) * 1.02 / std::max (1.0, view.width);
    view.left = from;
    int low = 127, high = 0;
    for (const auto& n : clip.get().notes) if (ids.contains (n.id)) { low = std::min (low, n.pitch); high = std::max (high, n.pitch); }
    if (low <= high)
    {
        const int first = view.rowOf (high), last = view.rowOf (low);
        view.rowHeight = std::clamp (view.height / (last - first + 3.0), 3.0, 26.0);
        view.top = (first + last + 1) * 0.5 - view.height * 0.5 / view.rowHeight;
    }
    view.clamp (clip.get().length);
    changed();
}

std::string Session::describe() const
{
    if (selected.empty()) return {};
    std::vector<int> pitches;
    const Note* one = nullptr;
    for (const auto& n : clip.get().notes) if (selected.contains (n.id)) { one = &n; pitches.push_back (n.pitch); }
    if (one == nullptr) return {};
    if (pitches.size() == 1) return pitchName (one->pitch) + "   vel " + std::to_string (one->velocity);
    auto s = std::to_string (pitches.size()) + " notes";
    if (const auto chord = chordName (pitches); ! chord.empty()) s += "   " + chord;
    return s;
}

} // namespace med
