#pragma once
#include <atomic>
#include <vector>

namespace learn
{

/** Which MIDI controller moves which target (numbered from 0). The audio thread calls controller(), which neither locks nor
    allocates; everything else belongs to other threads. Only the standard library. */
class Bindings
{
public:
    explicit Bindings (int targets) : slots ((std::size_t) targets) {}

    static constexpr bool canLearn (int cc) noexcept { return cc >= 0 && cc < 120; }    // from 120 on: all notes off and the like

    /** A controller has moved. True: it has moved a target, or has been learnt. */
    bool controller (int cc, int value) noexcept
    {
        if (! canLearn (cc)) return false;
        if (int target = waiting.load(); target >= 0 && waiting.compare_exchange_strong (target, -1)) slots[(std::size_t) target].cc = cc;
        bool used = false;
        for (auto& s : slots)
        {
            if (s.cc.load() != cc) continue;
            s.value = value;
            used = true;
        }
        return used;
    }

    /** The next controller to move will be this target's; -1: stop waiting. */
    void arm (int target) noexcept { waiting = has (target) ? target : -1; }
    int armed() const noexcept { return waiting.load(); }
    /** -1: none. */
    void bind (int target, int cc) noexcept { if (has (target)) slots[(std::size_t) target].cc = canLearn (cc) ? cc : -1; }
    int controllerOf (int target) const noexcept { return has (target) ? slots[(std::size_t) target].cc.load() : -1; }

    /** f (target, value) with the latest value, 0..127, of each target that has been moved since the last call. */
    template <typename F> void take (F&& f)
    {
        for (std::size_t i = 0; i < slots.size(); ++i)
            if (const int v = slots[i].value.exchange (-1); v >= 0) f ((int) i, v);
    }

private:
    struct Slot { std::atomic<int> cc { -1 }, value { -1 }; };
    bool has (int target) const noexcept { return target >= 0 && target < (int) slots.size(); }
    std::vector<Slot> slots;
    std::atomic<int> waiting { -1 };
};

} // namespace learn
