// The pedal order: which pedal runs first, how the arrows and a drag move one,
// and where each pedal is drawn.
#include <pedal_ui/ChainOrder.h>
#include <catch2/catch_test_macros.hpp>
#include <set>

namespace chain = ped::chain;
using chain::Order;

TEST_CASE ("order 0 is the pedals as built, and every order appears once")
{
    for (int n : { 1, 2, 3 })
    {
        const auto all = chain::orders (n);
        CHECK ((int) all.size() == (n == 3 ? 6 : n));
        CHECK (all[0] == (n == 1 ? Order { 0 } : n == 2 ? Order { 0, 1 } : Order { 0, 1, 2 }));
        CHECK (std::set<Order> (all.begin(), all.end()).size() == all.size());
        for (int i = 0; i < (int) all.size(); ++i)
            CHECK (chain::indexOf (all[i]) == i);
    }
    // The values never change meaning: saved projects depend on them.
    CHECK (chain::orders (3) == std::vector<Order> { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } });
    CHECK (chain::orders (2) == std::vector<Order> { { 0, 1 }, { 1, 0 } });
}

TEST_CASE ("an index out of range is the first order")
{
    CHECK (chain::order (3, -1) == Order { 0, 1, 2 });
    CHECK (chain::order (3, 6) == Order { 0, 1, 2 });
    CHECK (chain::order (3, 7) == Order { 0, 1, 2 });
    CHECK (chain::order (3, 4) == Order { 2, 0, 1 });
}

TEST_CASE ("slotOf says where a pedal is")
{
    // { 2, 0, 1 }: pedal 2 first, then 0, then 1
    CHECK (chain::slotOf (3, 4, 2) == 0);
    CHECK (chain::slotOf (3, 4, 0) == 1);
    CHECK (chain::slotOf (3, 4, 1) == 2);
}

TEST_CASE ("moving a pedal shifts the others along")
{
    const int start = chain::indexOf ({ 0, 1, 2 });
    CHECK (chain::order (3, chain::moved (3, start, 2, 0)) == Order { 2, 0, 1 });
    CHECK (chain::order (3, chain::moved (3, start, 0, 2)) == Order { 1, 2, 0 });
    CHECK (chain::order (3, chain::moved (3, start, 1, 0)) == Order { 1, 0, 2 });
    CHECK (chain::moved (3, start, 1, 1) == start);
    // past either end: stays at the end
    CHECK (chain::order (3, chain::moved (3, start, 0, 7)) == Order { 1, 2, 0 });
    CHECK (chain::order (3, chain::moved (3, start, 2, -3)) == Order { 2, 0, 1 });
}

TEST_CASE ("the arrows swap a pedal with its neighbour, and do nothing at the ends")
{
    const int start = chain::indexOf ({ 0, 1, 2 });
    CHECK (chain::order (3, chain::step (3, start, 1, -1)) == Order { 1, 0, 2 });
    CHECK (chain::order (3, chain::step (3, start, 1, +1)) == Order { 0, 2, 1 });
    CHECK (chain::step (3, start, 0, -1) == start);
    CHECK (chain::step (3, start, 2, +1) == start);
    CHECK (chain::order (2, chain::step (2, 0, 0, +1)) == Order { 1, 0 });
    CHECK (chain::order (2, chain::step (2, 1, 0, -1)) == Order { 0, 1 });
    // every arrow that moves something is undone by the other arrow, and from the
    // start every order can be reached
    std::set<int> reached { start };
    for (int round = 0; round < 3; ++round)
        for (int i : std::set<int> (reached))
            for (int pedal = 0; pedal < 3; ++pedal)
                for (int dir : { -1, 1 })
                {
                    const int next = chain::step (3, i, pedal, dir);
                    if (next != i)
                        CHECK (chain::step (3, next, pedal, -dir) == i);
                    reached.insert (next);
                }
    CHECK (reached.size() == 6);
}

TEST_CASE ("names read in signal order")
{
    const std::vector<std::string> names { "Comp", "Oct", "Fuzz" };
    CHECK (chain::name (0, names) == "Comp > Oct > Fuzz");
    CHECK (chain::name (5, names) == "Fuzz > Oct > Comp");
    CHECK (chain::names (names).size() == 6);
    CHECK (chain::names (names)[3] == "Oct > Fuzz > Comp");
}

TEST_CASE ("pedals are laid out left to right in order, gaps between")
{
    const std::vector<float> widths { 400, 300, 200 };
    CHECK (chain::lefts (widths, 0, 30, 30) == std::vector<float> { 30, 460, 790 });
    // { 2, 0, 1 }: the 200 one first
    CHECK (chain::lefts (widths, 4, 30, 30) == std::vector<float> { 260, 690, 30 });
    // the total width never changes
    for (int i = 0; i < 6; ++i)
    {
        const auto x = chain::lefts (widths, i, 30, 30);
        float right = 0;
        for (int p = 0; p < 3; ++p)
            right = std::max (right, x[(size_t) p] + widths[(size_t) p]);
        CHECK (right == 990);
    }
}

TEST_CASE ("a dropped pedal lands among the others by where it's let go")
{
    const std::vector<float> widths { 400, 300, 200 };
    // Laid out as built, centres at 230, 610, 890. Drag pedal 0:
    CHECK (chain::dropSlot (widths, 0, 0, 100, 30, 30) == 0);
    CHECK (chain::dropSlot (widths, 0, 0, 700, 30, 30) == 1);   // past 610 only
    CHECK (chain::dropSlot (widths, 0, 0, 950, 30, 30) == 2);
    // Drag pedal 2 to the far left, and to just after pedal 0
    CHECK (chain::dropSlot (widths, 0, 2, 50, 30, 30) == 0);
    CHECK (chain::dropSlot (widths, 0, 2, 300, 30, 30) == 1);
    // where the marker goes: the gap before the slot
    CHECK (chain::gapX (widths, 0, 2, 0, 30, 30) == 15);
    CHECK (chain::gapX (widths, 0, 2, 1, 30, 30) == 445);
    CHECK (chain::gapX (widths, 0, 0, 2, 30, 30) == 1005);
}
