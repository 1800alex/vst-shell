// What the mouse and the commands do, without a window: no JUCE.
#include <midi_editor/model/Gestures.h>
#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace med;

namespace
{
/** 1 pixel = 4 ticks, so a 1/16 is 60 px; 16 px per row; the top row is C5 (72). */
struct Desk
{
    edit::History history;
    Clip clip;
    Session session { clip };
    Gestures mouse { session };
    std::vector<int> heard;
    Desk()
    {
        clip.record = history.recorder();
        session.view.width = 1000; session.view.height = 400;
        session.view.top = session.view.rowOf (72);
        session.audition = [this] (int p, int v, int) { heard.push_back (v > 0 ? p : -p); };
    }
    double y (int pitch) const { return session.view.y (session.view.rowOf (pitch)) + 8; }
    Pointer at (double x, int pitch) const { return { x, y (pitch) }; }
    void click (Pointer p) { mouse.down (p); mouse.up (p); }
    void drag (Pointer a, Pointer b) { mouse.down (a); mouse.drag ({ (a.x + b.x) / 2, (a.y + b.y) / 2, b.command, b.shift, b.alt, a.right }); mouse.drag (b); mouse.up (b); }
    Id add (Tick start, int pitch, Tick length = 240) { Id id = 0; clip.edit ("Add", [&] (Content& c) { c.notes.push_back ({ 0, start, length, pitch }); }); for (auto& n : clip.get().notes) id = std::max (id, n.id); return id; }
    const Note& operator[] (Id id) const { const auto* n = clip.get().note (id); REQUIRE (n != nullptr); return *n; }
    std::size_t count() const { return clip.get().notes.size(); }
    const Note& only() const { REQUIRE (count() == 1); return clip.get().notes[0]; }
};
Pointer with (Pointer p, bool command, bool shift = false, bool alt = false) { p.command = command; p.shift = shift; p.alt = alt; return p; }
}

TEST_CASE ("a click on empty space adds a note in that cell, a second click there keeps it")
{
    Desk d;
    d.click (d.at (115, 60));                           // tick 460: the cell from 240 on, not the nearer line at 480
    CHECK (d.only().start == 240);
    CHECK (d.only().length == 240);
    CHECK (d.only().pitch == 60);
    CHECK (d.session.isSelected (d.only().id));
    CHECK (d.heard == std::vector<int> { 60, -60 });
    CHECK (d.history.undoName() == "Add C4");
    auto twice = d.at (115, 60); twice.clicks = 2;
    d.click (twice);
    CHECK (d.count() == 1);
    d.click (d.at (115, 60));
    d.click (twice);                                    // now it is one that was there
    CHECK (d.count() == 0);
    d.click (with (d.at (115, 60), true));
    CHECK (d.only().start == 460);
}

TEST_CASE ("a drag on empty space selects, with command in addition")
{
    Desk d;
    const auto a = d.add (0, 60), b = d.add (480, 62), c = d.add (2400, 60);
    d.drag (d.at (200, 63), d.at (10, 59));
    CHECK (d.session.selection() == Ids { a, b });
    CHECK (d.count() == 3);
    CHECK_FALSE (d.mouse.marquee());
    d.drag (d.at (590, 61), with (d.at (700, 58), true));
    CHECK (d.session.selection() == Ids { a, b, c });
    d.mouse.down (d.at (590, 61)); d.mouse.drag (d.at (900, 61));
    CHECK (d.session.selection().empty());
    CHECK (d.mouse.marquee());
    d.mouse.cancel();
    CHECK (d.session.selection().size() == 3);
    auto r = d.at (5, 60); r.right = true;              // the right button also from a note
    auto e = d.at (170, 62); e.right = true;
    d.drag (r, e);
    CHECK (d.session.selection() == Ids { a, b });
    CHECK_FALSE (d.mouse.wantsMenu());
    d.click (r);
    CHECK (d.mouse.wantsMenu());
}

TEST_CASE ("moving: on the grid, off it, straight up, and all that is selected")
{
    Desk d;
    const auto a = d.add (250, 60), b = d.add (490, 64);
    d.session.select ({ a, b });
    d.drag (d.at (90, 60), d.at (150, 62));             // 240 ticks right, 2 up; the pressed note lands on a line
    CHECK (d[a].start == 480);
    CHECK (d[b].start == 720);
    CHECK (d[a].pitch == 62);
    CHECK (d[b].pitch == 66);
    CHECK (d.history.undoName() == "Move");
    d.history.undo();
    d.drag (d.at (90, 60), d.at (91, 67));
    CHECK (d[a].start == 250);
    CHECK (d[a].pitch == 67);
    d.history.undo();
    d.drag (d.at (90, 60), with (d.at (100, 60), true));
    CHECK (d[a].start == 290);
    d.history.undo();
    d.click (d.at (90, 60));                            // a click on one of them picks it out
    CHECK (d.session.selection() == Ids { a });
    d.click (with (d.at (140, 64), true));
    CHECK (d.session.selection() == Ids { a, b });
    d.click (with (d.at (140, 64), true));
    CHECK (d.session.selection() == Ids { a });
    d.drag (d.at (140, 64), d.at (200, 64));            // one that isn't selected goes alone
    CHECK (d[a].start == 250);
    CHECK (d[b].start == 720);
}

TEST_CASE ("the edges")
{
    Desk d;
    const auto a = d.add (240, 60, 480);
    d.drag (d.at (178, 60), d.at (238, 60));
    CHECK (d[a].end() == 960);
    d.drag (d.at (62, 60), d.at (2, 60));
    CHECK (d[a].start == 0);
    CHECK (d[a].end() == 960);
    d.drag (d.at (238, 60), d.at (0, 60));              // never shorter than a step
    CHECK (d[a].length == 240);
    CHECK (d.mouse.cursorAt (d.at (59, 60)) == Cursor::end);
    CHECK (d.mouse.cursorAt (d.at (1, 60)) == Cursor::start);
    CHECK (d.mouse.cursorAt (d.at (30, 60)) == Cursor::move);
    CHECK (d.mouse.cursorAt (with (d.at (30, 60), false, false, true)) == Cursor::eraser);
}

TEST_CASE ("shift: paint a run either way, velocity on a note, copy with command")
{
    Desk d;
    d.drag (with (d.at (250, 60), false, true), with (d.at (430, 65), false, true));
    CHECK (d.count() == 4);                             // cells 4 to 7, all on the row where it began
    for (auto& n : d.clip.get().notes) CHECK (n.pitch == 60);
    CHECK (d.session.selection().size() == 4);
    CHECK (d.history.position() == 1);
    d.history.undo();
    CHECK (d.count() == 0);
    d.drag (with (d.at (250, 60), false, true), with (d.at (130, 60), false, true));
    CHECK (d.count() == 3);
    CHECK (d.clip.get().notes[0].start == 480);
    d.history.undo();

    const auto a = d.add (240, 60);
    auto from = with (d.at (90, 60), false, true), to = from;
    to.y -= 40;
    d.drag (from, to);
    CHECK (d[a].velocity == 120);
    CHECK (d[a].pitch == 60);

    d.session.select ({ a });
    d.drag (with (d.at (90, 60), true, true), with (d.at (210, 64), true, true));
    REQUIRE (d.count() == 2);
    CHECK (d[a].start == 240);
    CHECK (d.clip.get().notes[1].start == 720);
    CHECK (d.clip.get().notes[1].pitch == 64);
    CHECK (d.session.selection() == Ids { d.clip.get().notes[1].id });
    d.history.undo();
    CHECK (d.count() == 1);
}

TEST_CASE ("alt erases everything on the way, in one step")
{
    Desk d;
    for (int i = 0; i < 8; ++i) d.add (i * 240, 60);
    d.add (0, 62);
    d.drag (with (d.at (130, 60), false, false, true), with (d.at (410, 60), false, false, true));
    CHECK (d.count() == 4);
    d.history.undo();
    CHECK (d.count() == 9);
}

TEST_CASE ("the draw and split tools")
{
    Desk d;
    d.session.set ([] (Settings& s) { s.tool = Tool::draw; });
    d.drag (d.at (70, 60), d.at (300, 62));
    CHECK (d.only().start == 240);
    CHECK (d.only().end() == 1200);
    CHECK (d.only().pitch == 62);
    CHECK (d.heard.back() == -62);
    d.session.set ([] (Settings& s) { s.tool = Tool::split; });
    d.click (d.at (175, 62));
    CHECK (d.count() == 2);
    CHECK (d.clip.get().notes[1].start == 720);
}

TEST_CASE ("esc takes a drag back, and nothing goes on sounding")
{
    Desk d;
    const auto a = d.add (240, 60);
    d.mouse.down (d.at (90, 60));
    d.mouse.drag (d.at (300, 66));
    CHECK (d[a].pitch == 66);
    d.mouse.cancel();
    CHECK (d[a].pitch == 60);
    CHECK (d.history.position() == 1);
    CHECK (d.heard == std::vector<int> { 60, -60, 66, -66 });
    d.mouse.drag (d.at (500, 66)); d.mouse.up (d.at (500, 66));
    CHECK (d[a].start == 240);
}

TEST_CASE ("what one puts down wins over what was there")
{
    Desk d;
    const auto a = d.add (0, 60, 960), b = d.add (1920, 60, 240);
    d.drag (d.at (510, 60), d.at (150, 60));
    CHECK (d[b].start == 480);
    CHECK (d[a].length == 480);
    d.history.undo();
    CHECK (d[a].length == 960);
}

TEST_CASE ("overlaps that were there already are left alone")
{
    Desk d;
    const auto a = d.add (0, 60, 960), b = d.add (480, 60, 240), c = d.add (1920, 60, 240), other = d.add (0, 64, 240);
    d.drag (d.at (30, 64), d.at (90, 65));              // another row
    d.drag (d.at (510, 60), d.at (630, 60));            // the same row, but nowhere near
    d.click (d.at (900, 60));
    d.session.select ({ other });
    d.session.nudge (1, 0);
    CHECK (d[a].length == 960);
    CHECK (d[b].start == 480);
    CHECK (d[c].start == 2400);
    d.session.select ({ b });
    d.session.nudge (1, 0);                             // but one that is moved cuts what it lands on
    CHECK (d[a].length == 720);
}

TEST_CASE ("folded rows: every note has one, and dragging goes by rows")
{
    Desk d;
    d.session.set ([] (Settings& s) { s.key = { 0, 1 }; s.rows = Rows::inKey; });
    d.session.view.top = d.session.view.rowOf (72);
    CHECK (d.session.view.rowOf (61) == -1);
    const auto a = d.add (240, 61);                     // out of the key, but seen
    CHECK (d.session.view.rowOf (61) >= 0);
    d.session.view.top = d.session.view.rowOf (72);
    d.drag (d.at (90, 61), d.at (90, 64));
    CHECK (d[a].pitch == 64);
    CHECK (d.session.view.rowOf (61) == -1);
    d.session.set ([] (Settings& s) { s.rows = Rows::named; s.rowNames = { { 36, "Kick" }, { 38, "Snare" } }; });
    CHECK (d.session.view.rows == std::vector<int> { 64, 38, 36 });
}

TEST_CASE ("the velocity lane")
{
    Desk d;
    const auto a = d.add (0, 60), b = d.add (480, 60), c = d.add (960, 60);
    d.mouse.laneDown ({ 0, 100 }, 100); d.mouse.laneDrag ({ 240, 0 }, 100); d.mouse.laneUp();
    CHECK (d[a].velocity == 1);
    CHECK (d[b].velocity == 64);
    CHECK (d[c].velocity == 127);
    CHECK (d.history.undoName() == "Velocity");
    CHECK (d.history.position() == 4);
    d.session.select ({ a, b });
    d.mouse.laneDown ({ 121, 50 }, 100); d.mouse.laneDrag ({ 300, 40 }, 100); d.mouse.laneUp();     // by the head: relative
    CHECK (d[a].velocity == 13);
    CHECK (d[b].velocity == 76);
    CHECK (d[c].velocity == 127);
    d.mouse.laneDown ({ 0, 50 }, 100); d.mouse.laneDrag ({ 240, 50 }, 100); d.mouse.laneUp();
    CHECK (d[c].velocity == 127);                       // only what is selected
    d.mouse.laneDown ({ 0, 5 }, 100); d.mouse.cancel();
    CHECK (d[a].velocity == 64);
}

TEST_CASE ("a controller lane keeps what follows the stroke")
{
    Desk d;
    d.clip.edit ("Start", [] (Content& c) { c.points = { { 0, 0, 1, 90 } }; });
    d.session.set ([] (Settings& s) { s.lane = 1; });
    d.mouse.laneDown ({ 100, 100 }, 100); d.mouse.laneDrag ({ 200, 100 }, 100); d.mouse.laneUp();
    CHECK (edits::valueAt (d.clip.get(), 1, 300) == 90);
    CHECK (edits::valueAt (d.clip.get(), 1, 600) == 0);
    CHECK (edits::valueAt (d.clip.get(), 1, 2000) == 90);
    CHECK (d.history.undoName() == "CC 1");
    d.mouse.laneDown (with ({ 0, 0 }, false, false, true), 100); d.mouse.laneDrag (with ({ 900, 0 }, false, false, true), 100); d.mouse.laneUp();
    CHECK (edits::valueAt (d.clip.get(), 1, 300) == 0);
}

TEST_CASE ("commands")
{
    Desk d;
    const auto a = d.add (240, 60), b = d.add (480, 64);
    d.session.selectAll();
    d.session.duplicate();
    CHECK (d.count() == 4);
    CHECK (d.clip.get().notes[2].start == 720);
    CHECK (d.session.selection().size() == 2);
    CHECK_FALSE (d.session.isSelected (a));
    d.session.erase();
    CHECK (d.history.undoName() == "Delete 2 notes");
    CHECK (d.session.selection().empty());

    d.session.select ({ a, b });
    d.session.copy();
    d.session.setCursor (1920);
    d.session.paste();
    d.session.paste();                                  // goes on after the first
    CHECK (d.count() == 6);
    CHECK (d.clip.get().notes[2].start == 1920);
    CHECK (d.clip.get().notes[4].start == 2400);
    CHECK (d.session.cursor() == 2880);

    d.session.select ({ a });
    for (int i = 0; i < 3; ++i) d.session.nudge (1, 0);
    const auto steps = d.history.position();
    d.session.nudge (0, 12);
    CHECK (d[a].start == 960);
    CHECK (d[a].pitch == 72);
    CHECK (d.history.position() == steps + 1);
    CHECK (d.session.describe() == "C5   vel 100");
    d.session.select ({});
    d.session.nudge (1, 1); d.session.quantize(); d.session.erase(); d.session.reverse(); d.session.invert();
    CHECK (d.history.position() == steps + 1);          // nothing selected, nothing done
}

TEST_CASE ("zoom keeps the place under the pointer, and to fit shows every note")
{
    Desk d;
    auto& v = d.session.view;
    d.clip.edit ("Long", [] (Content& c) { c.length = 200 * ppq; c.notes = { { 0, 960, 240, 30 }, { 0, 190 * ppq, 240, 90 } }; });
    v.left = 20000;
    const double t = v.tick (300);
    v.zoomTime (0.7, 300, 200 * ppq);
    CHECK (std::abs (v.tick (300) - t) < 0.01);
    const double r = v.row (100);
    v.zoomRows (0.8, 100, 200 * ppq);
    CHECK (std::abs (v.row (100) - r) < 0.01);
    d.session.zoomToFit();
    CHECK (v.x (200.0 * ppq) <= v.width);
    for (int p : { 30, 90 }) { CHECK (v.y (v.rowOf (p)) >= 0.0); CHECK (v.y (v.rowOf (p)) + v.rowHeight <= v.height); }
    v.height = 270;                                     // also in a low window
    d.session.zoomToFit();
    for (int p : { 30, 90 }) { CHECK (v.y (v.rowOf (p)) >= 0.0); CHECK (v.y (v.rowOf (p)) + v.rowHeight <= v.height); }
    for (int i = 0; i < 100; ++i) v.zoomTime (2.0, 10, 200 * ppq);
    CHECK (v.left == 0.0);
}

TEST_CASE ("random mousing: undo always leads back, redo forth again, and nothing sounds")
{
    std::mt19937 random (11);
    for (int run = 0; run < 150; ++run)
    {
        Desk d;
        d.history.setLimits ({ 10000, 1u << 30 });
        const auto empty = d.clip.get();
        const auto point = [&] { return Pointer { (double) (random() % 1000), (double) (random() % 400), random() % 4 == 0, random() % 4 == 0, random() % 8 == 0, random() % 8 == 0, 1 + (int) (random() % 5 == 0) }; };
        for (int i = 0; i < 60; ++i)
        {
            const auto what = random() % 12;
            if (what == 0) d.session.set ([&] (Settings& s) { s.tool = (Tool) (random() % 4); s.rows = (Rows) (random() % 4); s.key = { (int) (random() % 12), (int) (random() % 16) }; s.grid = { (Tick) (60 + random() % 400), (double) (random() % 3) * 0.5, random() % 3 != 0 }; s.lane = random() % 2 ? -1 : (int) (random() % 130); });
            else if (what == 1) { d.session.selectAll(); d.session.duplicate(); }
            else if (what == 2) { d.session.copy(); d.session.paste(); }
            else if (what == 3) d.history.undo();
            else if (what == 4) { d.mouse.laneDown (point(), 100); d.mouse.laneDrag (point(), 100); if (random() % 4 == 0) d.mouse.cancel(); d.mouse.laneUp(); }
            else if (what == 5) { d.session.quantize (0.7, true); d.session.legato(); d.session.join(); d.session.nudge ((int) (random() % 5) - 2, (int) (random() % 5) - 2); }
            else
            {
                const auto p = point();
                d.mouse.down (p);
                for (auto k = random() % 4; k > 0; --k) { auto q = point(); q.right = p.right; d.mouse.drag (q); }
                if (random() % 6 == 0) d.mouse.cancel();
                d.mouse.up (p);
            }
            REQUIRE_FALSE (d.clip.isEditing());
            REQUIRE_FALSE (d.mouse.isActive());
            for (const auto id : d.session.selection()) REQUIRE (d.clip.get().note (id) != nullptr);
            for (const auto& n : d.clip.get().notes) REQUIRE (d.session.view.rowOf (n.pitch) >= 0);
        }
        int balance = 0;
        for (int p : d.heard) balance += p >= 0 ? 1 : -1;
        REQUIRE (balance <= (int) std::count (d.heard.begin(), d.heard.end(), 0) * 2);
        d.history.jump (100000);
        const auto end = d.clip.get();
        d.history.jump (-100000);
        REQUIRE (d.clip.get() == empty);
        d.history.jump (100000);
        REQUIRE (d.clip.get() == end);
    }
}
