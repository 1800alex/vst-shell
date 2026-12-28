// edit_history on its own: no JUCE here, on purpose.
#include <edit_history/edit_history.h>
#include <catch2/catch_test_macros.hpp>
#include <random>
#include <stdexcept>

using namespace edit;
using Names = std::vector<std::string>;

namespace
{
struct Doc
{
    int value = 0;
    History history;
    double now = 0.0;
    Doc() { history.setClock ([this] { return now; }); }
    void set (int v, const std::string& name = "Set", const std::string& key = {})
    {
        history.perform (name, assign<int> (value, v, [this] (const int& x) { value = x; }), key);
    }
};
}

TEST_CASE ("steps go back and forth, and a new one ends the redo list")
{
    Doc d;
    CHECK_FALSE (d.history.undo());
    CHECK_FALSE (d.history.redo());
    d.set (1, "One"); d.set (2, "Two"); d.set (3, "Three");
    CHECK (d.history.undoName() == "Three");
    CHECK (d.history.undo());
    CHECK (d.history.undo());
    CHECK (d.value == 1);
    CHECK (d.history.redoName() == "Two");
    CHECK (d.history.names() == Names { "One", "Two", "Three" });
    CHECK (d.history.position() == 1);
    d.set (9, "Nine");
    CHECK_FALSE (d.history.canRedo());
    CHECK (d.history.names() == Names { "One", "Nine" });
}

TEST_CASE ("jump goes several steps and stops at the ends")
{
    Doc d;
    for (int i = 1; i <= 5; ++i) d.set (i);
    CHECK (d.history.jump (-3) == -3);
    CHECK (d.value == 2);
    CHECK (d.history.jump (-10) == -2);
    CHECK (d.value == 0);
    CHECK (d.history.jump (99) == 5);
    CHECK (d.value == 5);
}

TEST_CASE ("changes that change nothing leave no step")
{
    Doc d;
    d.set (0);
    CHECK_FALSE (d.history.canUndo());
    d.set (4); d.set (4);
    CHECK (d.history.position() == 1);
}

TEST_CASE ("a group is one step, also when nested, and an empty one is none")
{
    Doc d;
    {
        Group g (d.history, "Outer");
        d.set (1);
        { Group inner (d.history, "Inner"); d.set (2); }
        CHECK_FALSE (d.history.undo());                 // not in the middle of one
        d.set (3);
    }
    CHECK (d.history.names() == Names { "Outer" });
    d.history.undo();
    CHECK (d.value == 0);
    d.history.redo();
    CHECK (d.value == 3);
    { Group g (d.history, "Nothing"); }
    CHECK (d.history.position() == 1);
}

TEST_CASE ("a cancelled group takes everything back and keeps the redo list")
{
    Doc d;
    d.set (1); d.set (2); d.history.undo();
    {
        Group g (d.history, "Drag");
        d.set (7); d.set (8);
        g.cancel();
    }
    CHECK (d.value == 1);
    CHECK (d.history.redo());
    CHECK (d.value == 2);

    {   // the outer one goes with the inner one's work already in it
        Group outer (d.history, "Outer");
        { Group inner (d.history, "Inner"); d.set (5); }
        d.set (6);
        outer.cancel();
    }
    CHECK (d.value == 2);
    {   // and only the inner one's
        Group outer (d.history, "Outer");
        d.set (5);
        { Group inner (d.history, "Inner"); d.set (6); inner.cancel(); }
        CHECK (d.value == 5);
    }
    CHECK (d.history.undoName() == "Outer");
    d.history.undo();
    CHECK (d.value == 2);
}

TEST_CASE ("the same key soon after joins the last step")
{
    Doc d;
    d.set (1, "Nudge", "n"); d.now = 0.3;
    d.set (2, "Nudge", "n"); d.now = 0.6;
    d.set (3, "Nudge", "n");
    CHECK (d.history.position() == 1);
    d.now = 5.0;
    d.set (4, "Nudge", "n");                            // too late
    d.set (5, "Other", "o");                            // another key
    d.set (6, "Plain"); d.set (7, "Plain");             // none
    CHECK (d.history.position() == 5);
    d.history.jump (-4);
    CHECK (d.value == 3);
    d.history.undo();
    CHECK (d.value == 0);
}

TEST_CASE ("no joining across an undo, and a step that ends where it began goes away")
{
    Doc d;
    d.set (1, "N", "n"); d.set (2, "M", "m");
    d.history.undo();
    d.set (5, "N", "n");
    CHECK (d.history.position() == 2);
    d.set (1, "N", "n");
    CHECK (d.history.position() == 1);
    CHECK (d.history.undoName() == "N");
    d.history.undo();
    CHECK (d.value == 0);
}

TEST_CASE ("limits drop the oldest steps, but never the newest")
{
    Doc d;
    d.history.setLimits ({ 3, 1u << 20 });
    for (int i = 1; i <= 10; ++i) d.set (i);
    CHECK (d.history.position() == 3);
    d.history.jump (-10);
    CHECK (d.value == 7);

    struct Fat : Change { void undo() override {} void redo() override {} std::size_t bytes() const override { return 1000; } };
    History h;
    h.setLimits ({ 100, 2500 });
    for (int i = 0; i < 9; ++i) h.record ("Fat", std::make_unique<Fat>());
    CHECK (h.position() == 2);
    h.setLimits ({ 100, 10 });
    CHECK (h.position() == 1);
    CHECK (h.bytes() == 1000);
}

TEST_CASE ("the saved marker follows the state, not the count")
{
    Doc d;
    CHECK (d.history.isSaved());
    d.set (1);
    CHECK_FALSE (d.history.isSaved());
    d.history.markSaved();
    d.set (2, "S", "s");
    CHECK_FALSE (d.history.isSaved());
    d.history.undo();
    CHECK (d.history.isSaved());
    d.history.undo();
    CHECK_FALSE (d.history.isSaved());
    d.set (9);                                          // same count as when saved, another state
    CHECK_FALSE (d.history.isSaved());
    d.history.markSaved();
    d.set (10, "K", "k"); d.history.markSaved(); d.set (11, "K", "k");
    CHECK_FALSE (d.history.isSaved());                  // a saved step takes nothing more in
    d.history.undo();
    CHECK (d.history.isSaved());
    d.history.setLimits ({ 1, 1000 });
    d.set (12); d.set (13); d.set (14);
    d.history.jump (-9);
    CHECK_FALSE (d.history.isSaved());                  // that state can't be reached any more
}

TEST_CASE ("what a model writes back while a step runs is not recorded")
{
    Doc d;
    int echo = 0;
    d.set (1);
    d.history.record ("Echo", change ([&] { ++echo; d.set (50); }, [&] { ++echo; d.set (60); }));
    d.history.undo();
    CHECK (echo == 1);
    CHECK (d.value == 50);                              // done, but it is the model's own business
    CHECK (d.history.position() == 1);
    CHECK (d.history.canRedo());
}

TEST_CASE ("a step that throws leaves things as they were")
{
    Doc d;
    bool fail = false;
    {
        Group g (d.history, "Both");
        d.history.perform ("Risky", change ([&] { if (fail) throw std::runtime_error ("no"); }, [] {}));
        d.set (5);
    }
    fail = true;
    CHECK_THROWS_AS (d.history.undo(), std::runtime_error);
    CHECK (d.value == 5);                               // the half that had been undone is back
    CHECK (d.history.position() == 1);
    fail = false;
    CHECK (d.history.undo());
    CHECK (d.value == 0);
    CHECK_THROWS (d.history.perform ("Bad", change ([] {}, [] { throw std::runtime_error ("no"); })));
    CHECK (d.history.position() == 0);
}

TEST_CASE ("changed is told once per step, and a connection ends with its owner")
{
    Doc d;
    int told = 0;
    auto c = d.history.changed.connect ([&] { ++told; });
    d.set (1); CHECK (told == 1);
    { Group g (d.history, "G"); d.set (2); d.set (3); }
    CHECK (told == 2);
    d.history.jump (-2);
    CHECK (told == 3);
    d.history.undo();                                   // nothing there
    CHECK (told == 3);
    c.reset();
    d.set (4);
    CHECK (told == 3);

    Signal s;                                           // listeners may leave while being told, and outlive the signal
    int a = 0;
    Connection x, y;
    x = s.connect ([&] { ++a; y.reset(); });
    y = s.connect ([&] { a += 100; });
    s();
    CHECK (a == 1);
    { Signal shorter; x = shorter.connect ([] {}); }
    x.reset();
}

TEST_CASE ("random edits: undoing everything and redoing everything always arrives")
{
    std::mt19937 random (5);
    for (int run = 0; run < 200; ++run)
    {
        Doc d;
        for (int i = 0; i < 60; ++i)
        {
            const int what = (int) (random() % 8);
            if (what < 4) d.set ((int) (random() % 5), "S", random() % 2 ? "k" : "");
            else if (what == 4) d.history.undo();
            else if (what == 5) d.history.redo();
            else { Group g (d.history, "G"); d.set ((int) (random() % 5)); d.set ((int) (random() % 5)); if (random() % 3 == 0) g.cancel(); }
            d.now += (double) (random() % 100) * 0.01;
        }
        d.history.jump (1000);
        const int end = d.value;
        const auto steps = d.history.position();
        d.history.jump (-1000);
        REQUIRE (d.value == 0);
        REQUIRE (d.history.jump (1000) == (int) steps);
        REQUIRE (d.value == end);
    }
}
