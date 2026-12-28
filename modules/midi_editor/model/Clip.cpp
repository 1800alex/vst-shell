#include "Clip.h"
#include <unordered_map>
#include <unordered_set>

namespace med
{

namespace
{
bool earlier (const Note& a, const Note& b) { return std::tie (a.start, a.pitch, a.id) < std::tie (b.start, b.pitch, b.id); }
bool earlier (const Point& a, const Point& b) { return std::tie (a.at, a.controller, a.channel, a.id) < std::tie (b.at, b.controller, b.channel, b.id); }

template <typename T> void identify (std::vector<T>& v, Id& last)
{
    std::unordered_set<Id> seen;
    for (const auto& x : v) last = std::max (last, x.id);
    for (auto& x : v) if (x.id == 0 || ! seen.insert (x.id).second) { x.id = ++last; seen.insert (x.id); }   // copies come with the id of the original
}
}

void normalise (Content& c, Id& last)
{
    c.length = std::max<Tick> (c.length, 1);
    for (auto& n : c.notes)
    {
        n.length = std::max<Tick> (n.length, 1);
        n.start = std::max<Tick> (n.start, 0);
        n.pitch = std::clamp (n.pitch, 0, 127);
        n.velocity = std::clamp (n.velocity, 1, 127);   // 0 would be a note-off
        n.channel = std::clamp (n.channel, 0, 15);
        n.tag = std::max (n.tag, 0);
    }
    for (auto& p : c.points)
    {
        p.at = std::max<Tick> (p.at, 0);
        p.controller = std::clamp (p.controller, 0, controllerCount - 1);
        p.value = std::clamp (p.value, 0, controllerMax (p.controller));
        p.channel = std::clamp (p.channel, 0, 15);
    }
    identify (c.notes, last);
    identify (c.points, last);
    std::sort (c.notes.begin(), c.notes.end(), [] (auto& a, auto& b) { return earlier (a, b); });
    std::sort (c.points.begin(), c.points.end(), [] (auto& a, auto& b) { return earlier (a, b); });
}

//==============================================================================
/** The notes and points that differ, each as it was and as it is. */
class Clip::Patch final : public edit::Change
{
public:
    Patch (const std::shared_ptr<State>& s, const Content& a, const Content& b) : state (s), from (a.length), to (b.length)
    {
        compare (a.notes, b.notes, notes);
        compare (a.points, b.points, points);
    }

    void undo() override { apply (true); }
    void redo() override { apply (false); }
    bool empty() const override { return from == to && notes.empty() && points.empty(); }
    std::size_t bytes() const override { return sizeof (*this) + notes.size() * sizeof (notes[0]) + points.size() * sizeof (points[0]); }

    bool absorb (Change& newer) override
    {
        auto* n = dynamic_cast<Patch*> (&newer);
        if (n == nullptr || n->state.lock() != state.lock()) return false;
        join (notes, n->notes);
        join (points, n->points);
        to = n->to;
        return true;
    }

private:
    template <typename T> struct Difference { std::optional<T> was, is; Id id() const { return was ? was->id : is->id; } };
    template <typename T> using Differences = std::vector<Difference<T>>;

    template <typename T> static void compare (const std::vector<T>& a, const std::vector<T>& b, Differences<T>& out)
    {
        std::unordered_map<Id, const T*> old;
        for (const auto& x : a) old[x.id] = &x;
        for (const auto& x : b)
        {
            const auto it = old.find (x.id);
            if (it == old.end()) { out.push_back ({ {}, x }); continue; }
            if (! (*it->second == x)) out.push_back ({ *it->second, x });
            old.erase (it);
        }
        for (const auto& [id, x] : old) out.push_back ({ *x, {} });
    }

    template <typename T> static void join (Differences<T>& mine, Differences<T>& newer)
    {
        std::unordered_map<Id, std::size_t> place;
        for (std::size_t i = 0; i < mine.size(); ++i) place[mine[i].id()] = i;
        for (auto& d : newer)
        {
            if (const auto it = place.find (d.id()); it != place.end()) mine[it->second].is = d.is;
            else mine.push_back (d);
        }
        std::erase_if (mine, [] (const auto& d) { return d.was == d.is; });
    }

    template <typename T> static void put (std::vector<T>& v, const Differences<T>& all, bool back)
    {
        std::unordered_set<Id> ids;
        for (const auto& d : all) ids.insert (d.id());
        std::erase_if (v, [&] (const T& x) { return ids.contains (x.id); });
        for (const auto& d : all) if (const auto& x = back ? d.was : d.is) v.push_back (*x);
    }

    void apply (bool back)
    {
        const auto s = state.lock();
        if (s == nullptr) return;
        put (s->content.notes, notes, back);
        put (s->content.points, points, back);
        s->content.length = back ? from : to;
        normalise (s->content, s->lastId);
        s->changed();
    }

    std::weak_ptr<State> state;
    Differences<Note> notes;
    Differences<Point> points;
    Tick from, to;
};

//==============================================================================
Clip::Clip() : state (std::make_shared<State>()) {}

void Clip::begin() { if (! before) before = get(); }

void Clip::put (Content c)
{
    normalise (c, state->lastId);
    if (c == state->content) return;
    state->content = std::move (c);
    state->changed();
}

bool Clip::commit (const std::string& name, const std::string& key)
{
    if (! before) return false;
    const auto was = std::move (*before);
    before.reset();
    auto patch = std::make_unique<Patch> (state, was, get());
    if (patch->empty()) return false;
    if (record) record (name, std::move (patch), key);
    state->changed();
    return true;
}

void Clip::cancel()
{
    if (! before) return;
    auto was = std::move (*before);
    before.reset();
    put (std::move (was));
}

void Clip::replace (Content c)
{
    before.reset();
    put (std::move (c));
}

} // namespace med
