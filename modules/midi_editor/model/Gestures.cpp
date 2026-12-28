#include "Gestures.h"

namespace med
{

const Note* Gestures::noteAt (double x, double y) const
{
    const auto& v = session.view;
    const double row = std::floor (v.row (y));
    if (row < 0 || row >= (double) v.rows.size()) return nullptr;
    const int pitch = v.rows[(std::size_t) row];
    const Note* found = nullptr;
    for (const auto& n : session.clip.get().notes)      // the last one is on top
    {
        const double a = v.x ((double) n.start), b = std::max (a + 4.0, v.x ((double) n.end()));     // tiny ones can be hit as well
        if (n.pitch == pitch && x >= a && x < b) found = &n;
    }
    return found;
}

Gestures::Edge Gestures::edgeAt (const Note& n, double x) const
{
    const auto& v = session.view;
    const double a = v.x ((double) n.start), b = v.x ((double) n.end()), zone = std::min (7.0, (b - a) * 0.25);
    return x >= b - zone ? Edge::end : x < a + zone ? Edge::start : Edge::none;
}

Tick Gestures::snapped (double x, bool free) const
{
    const auto t = (Tick) std::llround (session.view.tick (x));
    return free ? t : session.settings().grid.snap (t);
}

std::optional<Gestures::Box> Gestures::marquee() const { return box; }

void Gestures::sound (int pitch, int velocity, int channel)
{
    if (! session.audition) return;
    if (sounding >= 0) session.audition (sounding, 0, soundingChannel);
    sounding = velocity > 0 ? pitch : -1;
    soundingChannel = channel;
    if (velocity > 0) session.audition (pitch, velocity, channel);
}

void Gestures::select (const Note& n, bool keep)
{
    Ids ids = keep ? session.selection() : Ids {};
    ids.insert (n.id);
    session.select (std::move (ids));
}

void Gestures::addNote (Content& c, Tick start, Tick length, int pitch)
{
    const auto& o = session.settings();
    Note n { 0, std::max<Tick> (0, start), length, pitch, o.brushVelocity, o.channel };
    for (const auto& x : c.notes) n.id = std::max (n.id, x.id);
    n.id = std::max (n.id, made) + 1;                   // never the number of one that was drawn a moment ago
    made = n.id;
    painted.insert (n.id);
    c.length = std::max (c.length, n.end());
    c.notes.push_back (n);
}

//==============================================================================
Cursor Gestures::cursorAt (const Pointer& p) const
{
    const auto tool = session.settings().tool;
    const auto* n = noteAt (p.x, p.y);
    if (p.alt || tool == Tool::erase) return Cursor::eraser;
    if (n == nullptr) return tool == Tool::draw || p.shift ? Cursor::pencil : Cursor::normal;
    if (tool == Tool::split) return Cursor::knife;
    if (p.shift && ! p.command) return Cursor::level;
    const auto e = edgeAt (*n, p.x);
    return e == Edge::start ? Cursor::start : e == Edge::end ? Cursor::end : Cursor::move;
}

void Gestures::down (const Pointer& p)
{
    if (isActive()) cancel();
    first = last = p;
    firstTick = session.view.tick (p.x);
    firstRow = session.view.row (p.y);
    moved = menu = false;
    painted.clear();
    erased.clear();
    grabbed.clear();
    pressed.reset();
    before = session.selection();
    const auto tool = session.settings().tool;
    const auto* n = noteAt (p.x, p.y);
    if (n != nullptr) pressed = *n;

    if (p.right)
    {
        if (n != nullptr && ! session.isSelected (n->id)) select (*n, false);
        mode = Mode::press;
        return;
    }
    if (p.alt || tool == Tool::erase)
    {
        session.clip.begin();
        mode = Mode::erase;
        eraseAlong (p);
        return;
    }
    if (n != nullptr && p.clicks >= 2 && tool != Tool::split)
    {
        if (n->id == made) { made = 0; return; }        // the first click has just put it there
        const auto id = n->id;
        session.clip.edit ("Delete note", [&] (Content& c) { edits::erase (c, { id }); });
        return;
    }
    if (n != nullptr && tool == Tool::split)
    {
        const auto at = snapped (p.x, p.command);
        const Ids which = session.isSelected (n->id) ? session.selection() : Ids { n->id };
        session.clip.edit ("Split", [&] (Content& c) { edits::split (c, which, at); });
        return;
    }
    if (n == nullptr && (p.shift || tool == Tool::draw))
    {
        session.clip.begin();
        const int pitch = session.view.pitchAt (p.y);
        const auto& grid = session.settings().grid;
        const Tick at = p.command ? snapped (p.x, true) : grid.floor ((Tick) firstTick);
        session.clip.preview ([&] (Content& c) { addNote (c, at, session.brushLength(), pitch); });
        pressed = *session.clip.get().note (made);
        session.select ({ made });
        sound (pitch, pressed->velocity, pressed->channel);
        mode = p.shift ? Mode::paint : Mode::draw;
        words = p.shift ? "Painting notes" : "Drawing a note";
        return;
    }
    mode = Mode::press;
    if (n == nullptr) return;
    if (! session.isSelected (n->id)) { if (! p.command) select (*n, false); }
    grabbed = session.isSelected (n->id) ? session.selection() : Ids { n->id };
    sound (n->pitch, n->velocity, n->channel);
}

void Gestures::drag (const Pointer& p)
{
    if (mode == Mode::none) return;
    if (mode == Mode::press)
    {
        if (std::hypot (p.x - first.x, p.y - first.y) < 3.0) return;
        if (! pressed || first.right) mode = Mode::marquee;
        else
        {
            const auto edge = edgeAt (*pressed, first.x);
            if (! session.isSelected (pressed->id)) { select (*pressed, true); grabbed = session.selection(); }
            session.clip.begin();
            mode = first.shift && first.command ? Mode::copy : first.shift ? Mode::velocity
                 : edge == Edge::start ? Mode::start : edge == Edge::end ? Mode::end : Mode::move;
            if (mode == Mode::copy)
            {
                Id fresh = made;
                session.clip.preview ([&] (Content& c) { painted = edits::duplicate (c, grabbed, 0, fresh); });
            }
        }
    }
    moved = true;
    auto& clip = session.clip;
    const auto tick = session.view.tick (p.x);

    switch (mode)
    {
        case Mode::marquee:
        {
            const double row = session.view.row (p.y);
            box = Box { std::min (firstTick, tick), std::max (firstTick, tick), std::min (firstRow, row), std::max (firstRow, row) };
            Ids ids = p.command ? before : Ids {};
            for (const auto& n : clip.get().notes)
            {
                const int r = session.view.rowOf (n.pitch);
                if (r >= 0 && (double) n.start < box->to && (double) n.end() > box->from && r < box->bottom && r + 1 > box->top) ids.insert (n.id);
            }
            words = "Selecting " + std::to_string (ids.size());
            session.select (std::move (ids));
            session.changed();                          // the frame has moved, whatever is in it
            break;
        }
        case Mode::move:
        case Mode::copy:
            moveBy (p);
            break;

        case Mode::start:
        case Mode::end:
        {
            const Tick edge = mode == Mode::start ? pressed->start : pressed->end();
            const Tick to = (Tick) std::llround ((double) edge + tick - firstTick);
            const Tick by = (p.command ? to : session.settings().grid.snap (to)) - edge;
            const Tick shortest = p.command ? ppq / 32 : std::max<Tick> (ppq / 32, std::min (session.settings().grid.step, pressed->length));
            clip.preview ([&] (Content& c)
            {
                if (mode == Mode::start) edits::resizeStarts (c, grabbed, by, shortest);
                else edits::resizeEnds (c, grabbed, by, shortest);
            });
            const auto length = clip.get().note (pressed->id)->length;
            words = "Length " + std::to_string ((double) length / (double) session.settings().meter.beat()).substr (0, 5) + " beats";
            break;
        }
        case Mode::velocity:
        {
            const int by = (int) std::lround ((first.y - p.y) * 0.5);
            clip.preview ([&] (Content& c) { edits::addVelocity (c, grabbed, by); });
            words = "Velocity " + std::to_string (clip.get().note (pressed->id)->velocity);
            break;
        }
        case Mode::paint:
        {
            const auto& grid = session.settings().grid;
            const Tick length = session.brushLength(), step = std::max (length, std::max<Tick> (grid.step, 1));
            const Tick to = (Tick) tick, from = pressed->start;
            const Tick steps = to >= from ? (to - from) / step : -((from - to + step - 1) / step);
            painted.clear();
            made = pressed->id - 1;
            clip.preview ([&] (Content& c)
            {
                addNote (c, from, length, pressed->pitch);
                for (Tick i = steps; i != 0; i += i > 0 ? -1 : 1) if (from + i * step >= 0) addNote (c, grid.snap (from + i * step), length, pressed->pitch);
            });
            session.select (painted);
            words = "Painting " + std::to_string (painted.size()) + " notes";
            break;
        }
        case Mode::draw:
        {
            const Tick end = std::max (snapped (p.x, p.command), pressed->start + (p.command ? ppq / 32 : std::min (session.settings().grid.step, session.brushLength())));
            const int pitch = session.view.pitchAt (p.y);
            const auto was = clip.get().note (pressed->id)->pitch;
            auto n = *pressed;
            n.length = end - n.start;
            n.pitch = pitch;
            clip.preview ([&] (Content& c) { c.notes.push_back (n); c.length = std::max (c.length, n.end()); });
            if (pitch != was) sound (pitch, n.velocity, n.channel);
            words = pitchName (pitch);
            break;
        }
        case Mode::erase:
            eraseAlong (p);
            break;
        default: break;
    }
    last = p;
}

void Gestures::moveBy (const Pointer& p)
{
    auto& clip = session.clip;
    const auto& v = session.view;
    const Tick to = (Tick) std::llround ((double) pressed->start + v.tick (p.x) - firstTick);
    const bool sideways = std::abs (p.x - first.x) >= 3.0 || std::abs (v.tick (p.x) - firstTick) >= (double) session.settings().grid.step;
    const Tick by = ! sideways ? 0 : (p.command && ! first.shift ? to : session.settings().grid.snap (to)) - pressed->start;    // straight up: the time stays, on the grid or not
    // by rows, so that in a folded view the note stays under the pointer
    const int row = std::clamp (v.rowOf (pressed->pitch) + (int) (std::floor (v.row (p.y)) - std::floor (firstRow)), 0, (int) v.rows.size() - 1);
    const int semitones = v.rows[(std::size_t) row] - pressed->pitch;
    const int was = clip.get().note (pressed->id)->pitch;
    int now = was;
    clip.preview ([&] (Content& c)
    {
        Ids moving = grabbed;
        if (mode == Mode::copy)
        {
            Id fresh = painted.empty() ? 0 : *painted.begin() - 1;
            moving = edits::duplicate (c, grabbed, 0, fresh);
            painted = moving;
        }
        edits::move (c, moving, by, semitones);
        for (const auto& n : c.notes) if (moving.contains (n.id)) { c.length = std::max (c.length, n.end()); }
    });
    if (mode == Mode::move) now = clip.get().note (pressed->id)->pitch;
    if (now != was) sound (now, pressed->velocity, pressed->channel);
    words = (mode == Mode::copy ? "Copy to " : "Move to ") + pitchName (std::clamp (pressed->pitch + semitones, 0, 127));
}

void Gestures::eraseAlong (const Pointer& p)
{
    // every note the way from the last place to this one crosses, however fast the mouse was
    const int steps = std::max (1, (int) (std::hypot (p.x - last.x, p.y - last.y) / 2.0));
    for (int i = 0; i <= steps; ++i)
    {
        const double f = (double) i / steps;
        if (const auto* n = noteAt (last.x + f * (p.x - last.x), last.y + f * (p.y - last.y))) erased.insert (n->id);
    }
    session.clip.preview ([&] (Content& c) { edits::erase (c, erased); });
    words = "Erasing";
}

void Gestures::finish (const std::string& name)
{
    auto& clip = session.clip;
    const Ids keep = mode == Mode::copy || mode == Mode::paint ? painted : mode == Mode::draw ? Ids { pressed->id } : grabbed;
    if (mode != Mode::erase && mode != Mode::velocity)
    {
        const auto now = clip.get();
        clip.preview ([&] (Content& c) { c = now; edits::clearOverlaps (c, keep); });
    }
    mode = Mode::none;
    clip.commit (name);
    if (! painted.empty()) session.select (painted);
}

void Gestures::up (const Pointer& p)
{
    if (sounding >= 0) sound (sounding, 0, soundingChannel);
    words.clear();
    const auto was = std::exchange (mode, Mode::none);
    switch (was)
    {
        case Mode::none: return;
        case Mode::marquee: box.reset(); session.changed(); return;
        case Mode::press:
            if (p.right || first.right) { menu = true; return; }
            if (pressed)
            {
                if (first.command)
                {
                    auto ids = session.selection();
                    if (! ids.erase (pressed->id)) ids.insert (pressed->id);
                    session.select (std::move (ids));
                }
                else select (*pressed, false);
                return;
            }
            else
            {
                const Tick at = first.command ? snapped (first.x, true) : session.settings().grid.floor ((Tick) firstTick);
                const int pitch = session.view.pitchAt (first.y);
                if (firstTick < 0 || firstRow < 0 || firstRow >= (double) session.view.rows.size()) return;
                session.clip.edit ("Add " + pitchName (pitch), [&] (Content& c) { addNote (c, at, session.brushLength(), pitch); edits::clearOverlaps (c, { made }); });
                session.select ({ made });
                if (session.audition) { session.audition (pitch, session.settings().brushVelocity, session.settings().channel); session.audition (pitch, 0, session.settings().channel); }
                return;
            }
        default: break;
    }
    mode = was;
    static const std::map<Mode, const char*> names { { Mode::move, "Move" }, { Mode::copy, "Copy" }, { Mode::start, "Length" }, { Mode::end, "Length" },
        { Mode::velocity, "Velocity" }, { Mode::paint, "Paint" }, { Mode::draw, "Draw" }, { Mode::erase, "Erase" } };
    if (was == Mode::draw && ! moved) painted = { pressed->id };
    finish (names.at (was));
}

void Gestures::cancel()
{
    if (sounding >= 0) sound (sounding, 0, soundingChannel);
    words.clear();
    box.reset();
    if (mode == Mode::none) return;
    mode = Mode::none;
    session.clip.cancel();
    session.select (before);
    session.changed();
}

//==============================================================================
int Gestures::laneValue (double y, double height) const
{
    const int lane = session.settings().lane, most = lane < 0 ? 127 : controllerMax (lane);
    return std::clamp ((int) std::lround ((1.0 - y / std::max (1.0, height)) * most), lane < 0 ? 1 : 0, most);
}

void Gestures::laneDown (const Pointer& p, double height)
{
    if (isActive()) cancel();
    first = last = p;
    firstTick = session.view.tick (p.x);
    before = session.selection();
    drawnValues.clear();
    pressed.reset();
    painted.clear();
    mode = Mode::laneFree;
    if (session.settings().lane < 0 && ! p.alt && ! p.shift)
    {
        // on the head of a selected note's stem: all selected ones go along
        for (const auto& n : session.clip.get().notes)
            if (session.isSelected (n.id) && std::abs (session.view.x ((double) n.start) - p.x) <= 6.0
                && std::abs ((1.0 - n.velocity / 127.0) * height - p.y) <= 7.0) { pressed = n; mode = Mode::laneMove; }
    }
    else if (p.shift) mode = Mode::laneLine;
    session.clip.begin();
    laneDrag (p, height);
}

void Gestures::laneDrag (const Pointer& p, double height)
{
    auto& clip = session.clip;
    if (mode == Mode::laneMove)
    {
        const int by = laneValue (p.y, height) - laneValue (first.y, height);
        clip.preview ([&] (Content& c) { edits::addVelocity (c, session.selection(), by); });
        words = "Velocity " + std::to_string (clip.get().note (pressed->id)->velocity);
    }
    else if (mode == Mode::laneFree || mode == Mode::laneLine) freehand (p, height);
    last = p;
}

void Gestures::freehand (const Pointer& p, double height)
{
    auto& clip = session.clip;
    const int lane = session.settings().lane;
    const auto& from = mode == Mode::laneLine ? first : last;
    if (mode == Mode::laneLine) drawnValues.clear();
    const auto value = [&] (double tick)
    {
        const double a = session.view.tick (from.x), b = session.view.tick (p.x);
        const double f = std::abs (b - a) < 1.0 ? 1.0 : std::clamp ((tick - a) / (b - a), 0.0, 1.0);
        return laneValue (from.y + f * (p.y - from.y), height);
    };
    const double a = session.view.tick (std::min (from.x, p.x)), b = session.view.tick (std::max (from.x, p.x));
    if (lane < 0)
    {
        const double reach = 5.0 * session.view.ticksPerPixel;
        for (const auto& n : clip.original().notes)
            if ((before.empty() || before.contains (n.id)) && (double) n.start >= a - reach && (double) n.start <= b + reach)
                drawnValues[(Tick) n.id] = value ((double) n.start);
        clip.preview ([&] (Content& c)
        {
            for (auto& n : c.notes) if (const auto it = drawnValues.find ((Tick) n.id); it != drawnValues.end()) n.velocity = it->second;
        });
    }
    else
    {
        // a point every few pixels, on round ticks
        Tick step = 15;
        while ((double) step < 3.0 * session.view.ticksPerPixel) step *= 2;
        for (Tick t = std::max<Tick> (0, (Tick) std::floor (a / (double) step)) * step; (double) t <= b; t += step) drawnValues[t] = value ((double) t);
        clip.preview ([&] (Content& c)
        {
            if (drawnValues.empty()) return;
            const Tick begin = drawnValues.begin()->first, end = drawnValues.rbegin()->first + step;
            const int after = edits::valueAt (c, lane, end);
            const bool hasNext = std::any_of (c.points.begin(), c.points.end(), [&] (auto& q) { return q.controller == lane && q.at == end; });
            edits::erasePoints (c, lane, begin, end);
            if (first.alt) return;
            int old = -1;
            for (const auto& [t, v] : drawnValues) { if (v != old) c.points.push_back ({ 0, t, lane, v, session.settings().channel }); old = v; }
            if (! hasNext && after != old) c.points.push_back ({ 0, end, lane, after, session.settings().channel });    // what follows stays as it was
        });
    }
    words = (lane < 0 ? "Velocity " : first.alt ? "Erasing " : "Value ") + (first.alt && lane >= 0 ? std::string() : std::to_string (laneValue (p.y, height)));
}

void Gestures::laneUp()
{
    if (mode != Mode::laneFree && mode != Mode::laneMove && mode != Mode::laneLine) return;
    mode = Mode::none;
    words.clear();
    session.clip.commit (session.settings().lane < 0 ? "Velocity" : session.settings().lane == pitchBend ? "Pitch bend" : session.settings().lane == channelPressure ? "Pressure" : "CC " + std::to_string (session.settings().lane));
}

} // namespace med
