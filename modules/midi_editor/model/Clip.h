#pragma once
#include <edit_history/edit_history.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

/** Notes and controllers. Only the standard library in model/. */
namespace med
{

using Tick = std::int64_t;
inline constexpr Tick ppq = 960;                        // per quarter note, as REAPER has it: thirds and 1/128 come out even
using Id = std::uint32_t;
using Ids = std::set<Id>;

struct Note
{
    Id id = 0;                                          // 0: the clip gives it one
    Tick start = 0, length = ppq;
    int pitch = 60, velocity = 100, channel = 0;
    bool muted = false;
    int tag = 0;                                        // yours: it goes with the note through every edit, and Theme::tags can colour it

    Tick end() const noexcept { return start + length; }
    bool operator== (const Note&) const = default;
};

/** Controller numbers above the 128 of MIDI. */
inline constexpr int pitchBend = 128, channelPressure = 129, controllerCount = 130;
constexpr int controllerMax (int controller) noexcept { return controller == pitchBend ? 16383 : 127; }
constexpr int controllerRest (int controller) noexcept { return controller == pitchBend ? 8192 : 0; }

/** A controller takes this value here and keeps it until the next point. */
struct Point
{
    Id id = 0;
    Tick at = 0;
    int controller = 1, value = 0, channel = 0;
    bool operator== (const Point&) const = default;
};

struct Content
{
    std::vector<Note> notes;                            // sorted by start, then pitch
    std::vector<Point> points;                          // sorted by time, then controller
    Tick length = 16 * ppq;

    const Note* note (Id id) const { for (const auto& n : notes) if (n.id == id) return &n; return nullptr; }
    bool operator== (const Content&) const = default;
};

/** Sorts, brings everything into range and gives ids to what is new. */
void normalise (Content&, Id& lastId);

//==============================================================================
/** A piece of MIDI that can be edited. Every edit goes to `record` as one change that keeps only what differs. Message thread. */
class Clip
{
public:
    Clip();
    Clip (const Clip&) = delete;
    Clip& operator= (const Clip&) = delete;

    const Content& get() const noexcept { return state->content; }
    /** After every change, also from undo and while something is being dragged, and once more when an edit is complete. */
    edit::Signal& changed() noexcept { return state->changed; }
    /** Where edits go: edit::History::recorder(), edit::juceRecorder(), or nowhere. */
    edit::Recorder record;

    /** One edit. Quick repeats with the same key are one step. False: nothing was different. */
    template <typename F> bool edit (const std::string& name, F&& f, const std::string& key = {})
    {
        begin();
        preview (std::forward<F> (f));
        return commit (name, key);
    }

    /** An edit that is seen while it goes on: preview() as often as you like, each time from what there was at begin(). */
    void begin();
    template <typename F> void preview (F&& f)
    {
        Content c = before ? *before : get();
        f (c);
        put (std::move (c));
    }
    bool commit (const std::string& name, const std::string& key = {});
    void cancel();
    bool isEditing() const noexcept { return before.has_value(); }
    /** What there was at begin(). */
    const Content& original() const noexcept { return before ? *before : get(); }

    /** Another document. No step: clear the history yourself. */
    void replace (Content);

private:
    struct State { Content content; Id lastId = 0; edit::Signal changed; };
    class Patch;
    void put (Content);

    std::shared_ptr<State> state;                       // the history's changes hold it weakly: they may outlive the clip
    std::optional<Content> before;
};

} // namespace med
