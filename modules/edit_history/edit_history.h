/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 edit_history
  vendor:             Alex
  version:            0.1.0
  name:               Edit History
  description:        Undo and redo for any model. Only the standard library: usable without JUCE.
  dependencies:
  minimumCppStandard: 20

 END_JUCE_MODULE_DECLARATION
*******************************************************************************/

#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

/** Everything here belongs to one thread, the one that edits. How to use it: docs/EDIT_HISTORY.md. */
namespace edit
{

//==============================================================================
/** Keeps a listener registered for as long as it lives. */
using Connection = std::shared_ptr<void>;

/** Tells listeners that something changed. They may come, go and outlive it at any time. */
class Signal
{
public:
    [[nodiscard]] Connection connect (std::function<void()> f)
    {
        auto slot = std::make_shared<std::function<void()>> (std::move (f));
        slots.push_back (slot);
        return slot;
    }

    void operator()()
    {
        std::erase_if (slots, [] (const auto& s) { return s.expired(); });
        const auto now = slots;                         // a listener may add others, or end this very object
        for (const auto& s : now) if (const auto f = s.lock()) (*f)();
    }

private:
    std::vector<std::weak_ptr<std::function<void()>>> slots;
};

//==============================================================================
/** Something that was done and can be taken back. */
class Change
{
public:
    virtual ~Change() = default;
    virtual void undo() = 0;
    virtual void redo() = 0;
    /** Takes a newer change of the same kind in, so that both are one step. False: can't. */
    virtual bool absorb (Change& newer) { (void) newer; return false; }
    /** Both sides are the same: not worth a step. */
    virtual bool empty() const { return false; }
    /** Roughly what it keeps in memory. */
    virtual std::size_t bytes() const { return 64; }
};

using ChangePtr = std::unique_ptr<Change>;

/** From two functions. */
inline ChangePtr change (std::function<void()> undo, std::function<void()> redo)
{
    struct Pair final : Change
    {
        std::function<void()> back, forth;
        void undo() override { back(); }
        void redo() override { forth(); }
    };
    auto p = std::make_unique<Pair>();
    p->back = std::move (undo);
    p->forth = std::move (redo);
    return p;
}

/** A value that goes from one state to another. `apply` puts one into the model. Good for anything cheap to copy; for big
    documents write a Change that keeps only the difference (med::Clip has an example). */
template <typename T>
ChangePtr assign (T before, T after, std::function<void (const T&)> apply)
{
    struct Value final : Change
    {
        T from, to;
        std::function<void (const T&)> put;
        Value (T a, T b, std::function<void (const T&)> f) : from (std::move (a)), to (std::move (b)), put (std::move (f)) {}
        void undo() override { put (from); }
        void redo() override { put (to); }
        bool empty() const override { return from == to; }
        std::size_t bytes() const override { return sizeof (*this); }
        bool absorb (Change& newer) override
        {
            auto* n = dynamic_cast<Value*> (&newer);
            if (n == nullptr) return false;
            to = std::move (n->to);
            return true;
        }
    };
    return std::make_unique<Value> (std::move (before), std::move (after), std::move (apply));
}

/** Takes a change that has already been made: its name for the user, and a key (may be empty) under which quick repeats join.
    History::recorder() is one, juceRecorder() another. A model that writes to a Recorder works with either. */
using Recorder = std::function<void (const std::string& name, ChangePtr, const std::string& key)>;

//==============================================================================
/** The list of steps. */
class History
{
public:
    struct Limits { std::size_t steps = 200, bytes = 32u << 20; };

    /** After every step, undo, redo, clear or save. */
    Signal changed;

    /** Makes the change and keeps it. If it throws, nothing is kept. */
    void perform (const std::string& name, ChangePtr c, const std::string& key = {})
    {
        if (c == nullptr) return;
        c->redo();
        record (name, std::move (c), key);
    }

    /** Keeps a change that has already been made. While a step is being undone or redone nothing is kept: that is the model
        answering, not the user. */
    void record (const std::string& name, ChangePtr c, const std::string& key = {})
    {
        if (c == nullptr || running || c->empty()) return;
        if (! open.empty())
        {
            open.back().changes.push_back (std::move (c));
            return;
        }
        add (name, std::move (c), key);
        changed();
    }

    Recorder recorder() { return [this] (const std::string& n, ChangePtr c, const std::string& k) { record (n, std::move (c), k); }; }

    //==============================================================================
    /** Use a Group rather than these. Everything between them is one step. */
    void begin (std::string name) { open.push_back ({ std::move (name), {} }); }

    void end()
    {
        if (open.empty()) return;
        auto done = std::move (open.back());
        open.pop_back();
        if (done.changes.empty()) return;
        record (done.name, std::make_unique<Many> (std::move (done.changes)));
    }

    /** Takes back what was done since begin(), as if it had never been. */
    void cancel()
    {
        if (open.empty()) return;
        Many back (std::move (open.back().changes));
        open.pop_back();
        run ([&] { back.undo(); });
    }

    //==============================================================================
    bool canUndo() const noexcept { return at > 0 && open.empty() && ! running; }
    bool canRedo() const noexcept { return at < steps.size() && open.empty() && ! running; }
    bool undo() { return jump (-1) != 0; }
    bool redo() { return jump (1) != 0; }

    /** Several steps back (below 0) or forth. Gives how many it went. */
    int jump (int count)
    {
        int went = 0;
        const auto tell = [&] { if (went != 0) { joinable = false; changed(); } };
        try
        {
            for (; count < 0 && canUndo(); ++count) { run ([this] { steps[at - 1].change->undo(); }); --at; --went; }
            for (; count > 0 && canRedo(); --count) { run ([this] { steps[at].change->redo(); }); ++at; ++went; }
        }
        catch (...) { tell(); throw; }
        tell();
        return went;
    }

    std::string undoName() const { return at > 0 ? steps[at - 1].name : std::string(); }
    std::string redoName() const { return at < steps.size() ? steps[at].name : std::string(); }
    /** All steps, oldest first. The first position() of them are done, the rest can be redone. */
    std::vector<std::string> names() const
    {
        std::vector<std::string> n;
        for (const auto& s : steps) n.push_back (s.name);
        return n;
    }
    std::size_t position() const noexcept { return at; }
    std::size_t bytes() const { std::size_t n = 0; for (const auto& s : steps) n += s.change->bytes(); return n; }

    /** For a document that has been replaced as a whole. */
    void clear()
    {
        steps.clear();
        open.clear();
        at = 0;
        start = ++lastId;
        joinable = false;
        changed();
    }

    //==============================================================================
    /** Remembers the present state as the one on disk. */
    void markSaved() { saved = state(); joinable = false; changed(); }
    bool isSaved() const noexcept { return saved == state(); }

    void setLimits (Limits l) { limits = l; trim(); }
    /** How soon a change with the same key has to follow to join the last step. */
    void setJoinTime (double seconds) { joinTime = seconds; }
    /** For tests: seconds from anywhere. */
    void setClock (std::function<double()> c) { clock = std::move (c); }

private:
    struct Many final : Change
    {
        std::vector<ChangePtr> parts;
        explicit Many (std::vector<ChangePtr> p) : parts (std::move (p)) {}

        // if one fails, those before it are put back: a step happens as a whole or not at all
        void undo() override
        {
            std::size_t i = parts.size();
            try { for (; i > 0; --i) parts[i - 1]->undo(); }
            catch (...) { for (; i < parts.size(); ++i) parts[i]->redo(); throw; }
        }
        void redo() override
        {
            std::size_t i = 0;
            try { for (; i < parts.size(); ++i) parts[i]->redo(); }
            catch (...) { while (i > 0) parts[--i]->undo(); throw; }
        }
        std::size_t bytes() const override { std::size_t n = 64; for (const auto& p : parts) n += p->bytes(); return n; }
    };
    struct Step { std::string name, key; ChangePtr change; double time = 0.0; std::uint64_t id = 0; };
    struct Open { std::string name; std::vector<ChangePtr> changes; };

    template <typename F> void run (F&& f)
    {
        struct Flag { bool& b; bool was; ~Flag() { b = was; } } flag { running, std::exchange (running, true) };
        f();
    }

    std::uint64_t state() const noexcept { return at == 0 ? start : steps[at - 1].id; }

    void add (const std::string& name, ChangePtr c, const std::string& key)
    {
        const double now = clock();
        steps.erase (steps.begin() + (std::ptrdiff_t) at, steps.end());
        if (joinable && ! key.empty() && at > 0 && steps.back().key == key && now - steps.back().time <= joinTime
            && steps.back().change->absorb (*c))
        {
            steps.back().time = now;
            steps.back().name = name;
            steps.back().id = ++lastId;
            if (steps.back().change->empty()) { steps.pop_back(); --at; joinable = false; }
            return;
        }
        steps.push_back ({ name, key, std::move (c), now, ++lastId });
        ++at;
        joinable = true;
        trim();
    }

    void trim()
    {
        auto size = bytes();
        while (at > 1 && (steps.size() > limits.steps || size > limits.bytes))
        {
            size -= steps.front().change->bytes();
            start = steps.front().id;
            steps.erase (steps.begin());
            --at;
        }
    }

    std::vector<Step> steps;
    std::vector<Open> open;
    std::size_t at = 0;
    std::uint64_t start = 0, saved = 0, lastId = 0;
    Limits limits;
    double joinTime = 0.8;
    bool running = false, joinable = false;
    std::function<double()> clock = [] { return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count(); };
};

/** Makes one step of everything that happens while it exists. */
class Group
{
public:
    Group (History& h, std::string name) : history (&h) { h.begin (std::move (name)); }
    ~Group() { if (history != nullptr) history->end(); }
    void cancel() { if (auto* h = std::exchange (history, nullptr)) h->cancel(); }
    Group (const Group&) = delete;
    Group& operator= (const Group&) = delete;

private:
    History* history;
};

} // namespace edit
