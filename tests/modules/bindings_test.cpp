// Which controller moves which target: learning, several targets for one controller, and what the audio thread hands over.
#include <midi_learn/Bindings.h>
#include <catch2/catch_test_macros.hpp>
#include <atomic>
#include <thread>

using learn::Bindings;

namespace
{
std::vector<std::pair<int, int>> taken (Bindings& b)
{
    std::vector<std::pair<int, int>> all;
    b.take ([&] (int target, int value) { all.push_back ({ target, value }); });
    return all;
}
using List = std::vector<std::pair<int, int>>;
}

TEST_CASE ("nothing is bound at first")
{
    Bindings b (3);
    CHECK_FALSE (b.controller (7, 100));
    CHECK (b.controllerOf (0) == -1);
    CHECK (taken (b).empty());
}

TEST_CASE ("the first controller after arm() is learnt, and moves its target at once")
{
    Bindings b (3);
    b.arm (1);
    CHECK (b.armed() == 1);
    CHECK (b.controller (74, 30));
    CHECK (b.armed() == -1);
    CHECK (b.controllerOf (1) == 74);
    CHECK (taken (b) == List { { 1, 30 } });
    CHECK (b.controller (75, 31) == false);              // no longer learning
    b.controller (74, 40);
    b.controller (74, 50);
    CHECK (taken (b) == List { { 1, 50 } });             // the latest only, once
    CHECK (taken (b).empty());
}

TEST_CASE ("one controller may move several targets, and a new one takes the old one's place")
{
    Bindings b (3);
    b.bind (0, 4);
    b.bind (2, 4);
    b.controller (4, 127);
    CHECK (taken (b) == List { { 0, 127 }, { 2, 127 } });
    b.arm (0);
    b.controller (5, 1);
    taken (b);
    CHECK (b.controllerOf (0) == 5);
    CHECK (b.controllerOf (2) == 4);
    b.bind (0, -1);
    CHECK_FALSE (b.controller (5, 9));
}

TEST_CASE ("channel mode messages and nonsense are never learnt")
{
    Bindings b (1);
    b.arm (0);
    for (int cc : { 120, 121, 123, 127, 128, -1 }) CHECK_FALSE (b.controller (cc, 0));
    CHECK (b.armed() == 0);
    b.arm (-1);
    CHECK_FALSE (b.controller (10, 0));
    b.arm (5);                                           // no such target
    CHECK (b.armed() == -1);
    b.bind (0, 500);
    CHECK (b.controllerOf (0) == -1);
}

TEST_CASE ("the last value always arrives, also from another thread")
{
    Bindings b (1);
    b.bind (0, 1);
    std::atomic<bool> done { false };
    std::thread audio ([&] { for (int i = 0; i < 200000; ++i) b.controller (1, i % 127); b.controller (1, 127); done = true; });
    int last = -1;
    while (! done) b.take ([&] (int, int v) { last = v; });
    audio.join();
    b.take ([&] (int, int v) { last = v; });
    CHECK (last == 127);
}
