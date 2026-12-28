// The note model, its edits and the player: no JUCE.
#include <midi_editor/model/Edits.h>
#include <midi_editor/model/Player.h>
#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace med;

namespace
{
struct Doc
{
    edit::History history;
    Clip clip;
    Doc() { clip.record = history.recorder(); }
    Id add (Tick start, int pitch, Tick length = 240, int velocity = 100)
    {
        clip.edit ("Add", [&] (Content& c) { c.notes.push_back ({ 0, start, length, pitch, velocity }); });
        for (const auto& n : clip.get().notes) if (n.start == start && n.pitch == pitch) return n.id;
        return 0;
    }
    const Note& operator[] (Id id) const { return *clip.get().note (id); }
    Ids all() const { Ids i; for (auto& n : clip.get().notes) i.insert (n.id); return i; }
};
std::vector<Tick> starts (const Content& c) { std::vector<Tick> s; for (auto& n : c.notes) s.push_back (n.start); return s; }
}

TEST_CASE ("a clip keeps its notes sorted, in range and with ids of their own")
{
    Doc d;
    d.clip.edit ("Add", [] (Content& c)
    {
        c.notes = { { 0, 960, 0, 200, 0, 99 }, { 0, -50, 10, 60 }, { 0, 0, 10, 40 } };
        c.points = { { 0, 5, pitchBend, 99999 }, { 0, 0, 7, -3 } };
    });
    const auto& c = d.clip.get();
    CHECK (c.notes[0].pitch == 40);
    CHECK (c.notes[1].start == 0);
    CHECK (c.notes[2] == Note { c.notes[2].id, 960, 1, 127, 1, 15 });
    CHECK (d.all().size() == 3);
    CHECK (c.points[0].value == 0);
    CHECK (c.points[1].value == 16383);
}

TEST_CASE ("a drag is one step, whatever happened on the way, and can be called off")
{
    Doc d;
    const auto a = d.add (0, 60), b = d.add (960, 64);
    int told = 0;
    const auto listening = d.clip.changed().connect ([&] { ++told; });
    d.clip.begin();
    for (Tick t : { 100, 200, 300 }) d.clip.preview ([&] (Content& c) { edits::move (c, { a }, t, 1); });
    CHECK (d[a].start == 300);
    CHECK (d[a].pitch == 61);
    CHECK (told == 3);
    CHECK (d.clip.commit ("Move"));
    CHECK (told == 4);                                  // and that it is complete
    CHECK (d.history.position() == 3);
    d.history.undo();
    CHECK (d[a].start == 0);
    CHECK (d[b].start == 960);
    d.history.redo();
    CHECK (d[a].start == 300);

    d.clip.begin();
    d.clip.preview ([&] (Content& c) { edits::erase (c, { a, b }); });
    CHECK (d.clip.get().notes.empty());
    d.clip.cancel();
    CHECK (d.clip.get().notes.size() == 2);
    CHECK (d.history.position() == 3);

    d.clip.begin();                                     // there and back is nothing
    d.clip.preview ([&] (Content& c) { edits::move (c, { a }, 50, 0); });
    d.clip.preview ([] (Content&) {});
    CHECK_FALSE (d.clip.commit ("Move"));
    CHECK (d.history.position() == 3);
}

TEST_CASE ("nudges join, and history may outlive the clip")
{
    edit::History h;
    {
        Clip clip;
        clip.record = h.recorder();
        clip.edit ("Add", [] (Content& c) { c.notes.push_back ({}); });
        const Ids ids { clip.get().notes[0].id };
        for (int i = 0; i < 5; ++i) clip.edit ("Nudge", [&] (Content& c) { edits::move (c, ids, 0, 1); }, "nudge");
        CHECK (h.position() == 2);
        h.undo();
        CHECK (clip.get().notes[0].pitch == 60);
        h.redo();
        CHECK (clip.get().notes[0].pitch == 65);
        for (int i = 0; i < 5; ++i) clip.edit ("Nudge", [&] (Content& c) { edits::move (c, ids, 0, i < 3 ? 1 : -1); }, "other");
        h.undo();
        CHECK (clip.get().notes[0].pitch == 65);
    }
    CHECK (h.undo());                                   // nothing to do, but no crash either
}

TEST_CASE ("a step on a big clip keeps only the difference")
{
    Doc d;
    d.clip.edit ("Fill", [] (Content& c) { for (int i = 0; i < 20000; ++i) c.notes.push_back ({ 0, i * 60, 60, i % 128 }); });
    const auto before = d.history.bytes();
    d.clip.edit ("One", [&] (Content& c) { c.notes[777].velocity = 5; });
    CHECK (d.history.bytes() - before < 1000);
}

TEST_CASE ("grid: snapping, cells and swing")
{
    Grid g { 240 };
    CHECK (g.snap (119) == 0);
    CHECK (g.snap (120) == 240);
    CHECK (g.floor (479) == 240);
    CHECK (g.floor (-1) == -240);
    g.swing = 1.0;                                      // lines at 0, 360, 480, 840
    CHECK (g.line (1) == 360);
    CHECK (g.floor (350) == 0);
    CHECK (g.floor (360) == 360);
    CHECK (g.snap (200) == 360);
    CHECK (g.snap (430) == 480);
    g.on = false;
    CHECK (g.snap (133) == 133);
}

TEST_CASE ("keys")
{
    const Key a { 9, 2 };                               // A minor
    CHECK (a.contains (60));
    CHECK_FALSE (a.contains (61));
    CHECK (a.isRoot (69));
    CHECK (a.nearest (61) == 60);
    CHECK (a.step (69, 1) == 71);
    CHECK (a.step (69, 7) == 81);
    CHECK (a.step (69, -1) == 67);
    CHECK (a.step (127, 5) == 127);
    for (const auto& s : scales()) { INFO (s.name); CHECK ((s.mask & 1u) == 1u); CHECK (s.mask <= 0xfffu); }
    CHECK (pitchName (60) == "C4");
    CHECK (pitchName (0) == "C-1");
    CHECK (pitchName (70) == "A#4");
}

TEST_CASE ("chord names")
{
    CHECK (chordName ({ 60, 64, 67 }) == "C");
    CHECK (chordName ({ 57, 60, 64, 67 }) == "Am7");
    CHECK (chordName ({ 60, 64, 67, 69 }) == "C6");
    CHECK (chordName ({ 52, 60, 67 }) == "C/E");
    CHECK (chordName ({ 61, 65, 68, 72 }) == "C#maj7");
    CHECK (chordName ({ 60, 61, 62 }).empty());
    CHECK (chordName ({ 60, 72 }).empty());
}

TEST_CASE ("a group stops at the edges without losing its shape")
{
    Doc d;
    const auto a = d.add (100, 2), b = d.add (400, 120);
    d.clip.edit ("Move", [&] (Content& c) { edits::move (c, { a, b }, -1000, 50); });
    CHECK (d[a].start == 0);
    CHECK (d[b].start == 300);
    CHECK (d[a].pitch == 9);
    CHECK (d[b].pitch == 127);
}

TEST_CASE ("lengths, velocity and mute")
{
    Doc d;
    const auto a = d.add (480, 60, 480), b = d.add (960, 62, 240);
    d.clip.edit ("E", [&] (Content& c) { edits::resizeEnds (c, { a, b }, -400); });
    CHECK (d[a].length == 80);
    CHECK (d[b].length == ppq / 32);
    d.clip.edit ("S", [&] (Content& c) { edits::resizeStarts (c, { a }, -1000); });
    CHECK (d[a].start == 0);
    CHECK (d[a].end() == 560);
    d.clip.edit ("V", [&] (Content& c) { edits::addVelocity (c, { a }, 90); edits::setVelocity (c, { b }, 0); });
    CHECK (d[a].velocity == 127);
    CHECK (d[b].velocity == 1);
    d.clip.edit ("M", [&] (Content& c) { c.notes[0].muted = true; edits::toggleMute (c, { a, b }); });
    CHECK ((d[a].muted && d[b].muted));
    d.clip.edit ("M", [&] (Content& c) { edits::toggleMute (c, { a, b }); });
    CHECK_FALSE ((d[a].muted || d[b].muted));
}

TEST_CASE ("quantize and humanize")
{
    Doc d;
    const auto a = d.add (250, 60, 200), b = d.add (700, 62, 300);
    d.clip.edit ("Q", [&] (Content& c) { edits::quantize (c, d.all(), { 240 }, 0.5); });
    CHECK (d[a].start == 245);
    CHECK (d[a].length == 200);
    d.clip.edit ("Q", [&] (Content& c) { edits::quantize (c, d.all(), { 240 }, 1.0, true); });
    CHECK (d[a].start == 240);
    CHECK (d[a].end() == 480);
    CHECK (d[b].start == 720);
    const auto was = d.clip.get();
    auto x = was, y = was, z = was;
    edits::humanize (x, d.all(), 20, 10, 1);
    edits::humanize (y, d.all(), 20, 10, 1);
    edits::humanize (z, d.all(), 20, 10, 2);
    CHECK (x == y);
    CHECK_FALSE (x == z);
    for (std::size_t i = 0; i < x.notes.size(); ++i) { CHECK (std::abs (x.notes[i].start - was.notes[i].start) <= 20); CHECK (std::abs (x.notes[i].velocity - 100) <= 10); }
}

TEST_CASE ("split, join, legato, reverse, invert, stretch, duplicate")
{
    Doc d;
    const auto a = d.add (0, 60, 960);
    d.clip.edit ("Split", [&] (Content& c) { edits::split (c, { a }, 240); edits::split (c, { a }, 5000); });
    CHECK (starts (d.clip.get()) == std::vector<Tick> { 0, 240 });
    CHECK (d.clip.get().notes[1].end() == 960);
    d.clip.edit ("Join", [&] (Content& c) { edits::join (c, d.all()); });
    CHECK (d.clip.get().notes == std::vector<Note> { { a, 0, 960, 60 } });

    const auto b = d.add (1920, 64, 100), b2 = d.add (1920, 67, 100);
    d.clip.edit ("Legato", [&] (Content& c) { edits::legato (c, d.all()); });
    CHECK (d[a].length == 1920);
    CHECK (d[b].length == 100);
    d.clip.edit ("Reverse", [&] (Content& c) { edits::reverse (c, d.all()); });
    CHECK (d[b].start == 0);
    CHECK (d[a].start == 100);
    d.clip.edit ("Invert", [&] (Content& c) { edits::invert (c, d.all()); });
    CHECK (d[a].pitch == 67);
    CHECK (d[b2].pitch == 60);
    d.clip.edit ("Half", [&] (Content& c) { edits::stretch (c, d.all(), 0.5); });
    CHECK (d[a].start == 50);
    CHECK (d[a].length == 960);
    Id last = 0;
    Ids made;
    d.clip.edit ("Copy", [&] (Content& c) { made = edits::duplicate (c, { a, b }, 4000, last); });
    CHECK (made.size() == 2);
    CHECK (d.clip.get().notes.size() == 5);
    for (auto id : made) CHECK (d[id].start >= 4000);
}

TEST_CASE ("overlaps: the notes one has just put there win")
{
    Doc d;
    const auto old = d.add (0, 60, 960);
    const auto mine = d.add (240, 60, 240);
    d.clip.edit ("O", [&] (Content& c) { edits::clearOverlaps (c, { mine }); });
    CHECK (d[old].length == 240);
    const auto late = d.add (300, 60, 1000), covered = d.add (250, 60, 100), other = d.add (300, 61, 50);
    d.clip.edit ("O", [&] (Content& c) { edits::clearOverlaps (c, { mine }); });
    CHECK (d.clip.get().note (covered) == nullptr);
    CHECK (d[late].start == 480);
    CHECK (d[late].end() == 1300);
    CHECK (d[other].start == 300);
    const auto same = d.add (240, 60, 600);
    d.clip.edit ("O", [&] (Content& c) { edits::clearOverlaps (c, { same == mine ? 0 : same, mine }); });
    int there = 0;
    for (auto& n : d.clip.get().notes) there += n.start == 240 && n.pitch == 60;
    CHECK (there == 1);
}

TEST_CASE ("controllers")
{
    Doc d;
    d.clip.edit ("Draw", [] (Content& c) { edits::drawPoints (c, 1, 0, 0, 960, 100, 240); });
    CHECK (d.clip.get().points.size() == 5);
    CHECK (edits::valueAt (d.clip.get(), 1, 500) == 50);
    d.clip.edit ("Draw back", [] (Content& c) { edits::drawPoints (c, 1, 720, 10, 250, 10, 240); });
    CHECK (edits::valueAt (d.clip.get(), 1, 300) == 10);
    CHECK (edits::valueAt (d.clip.get(), 1, 960) == 100);
    CHECK (edits::valueAt (d.clip.get(), pitchBend, 0) == 8192);
    d.clip.edit ("Erase", [] (Content& c) { edits::erasePoints (c, 1, 0, 5000); });
    CHECK (d.clip.get().points.empty());
    d.history.undo();
    CHECK (d.clip.get().points.size() == 3);
}

//==============================================================================
namespace
{
struct Heard { int block, sample, status, a, b; bool operator== (const Heard&) const = default; };
struct Rig
{
    Player player;
    double at = 0.0;
    int block = 0;
    std::vector<Heard> heard;
    int on[16][128] {};
    void run (int blocks, bool playing = true, Player::Loop loop = {}, double ticks = 100.0)
    {
        for (int i = 0; i < blocks; ++i, ++block)
        {
            int last = 0;
            at = player.process (at, ticks, 100, playing, loop, [&] (int s, int status, int a, int b)
            {
                REQUIRE (s >= last); REQUIRE (s < 100);
                last = s;
                if ((status & 0xf0) == 0x90) ++on[status & 15][a];
                if ((status & 0xf0) == 0x80) { --on[status & 15][a]; REQUIRE (on[status & 15][a] >= 0); }
                heard.push_back ({ block, s, status, a, b });
            });
        }
    }
    int sounding() const { int n = 0; for (auto& c : on) for (int k : c) n += k; return n; }
};
}

TEST_CASE ("the player is on time and lets go before it strikes again")
{
    Rig r;
    Content c;
    c.notes = { { 1, 0, 150, 60, 90 }, { 2, 150, 50, 60, 80 }, { 3, 130, 1, 70, 70, 2, true } };
    c.points = { { 4, 150, pitchBend, 8192 }, { 5, 0, 7, 99 } };
    r.player.set (c);
    r.run (3);
    CHECK (r.heard == std::vector<Heard> { { 0, 0, 0xb0, 7, 99 }, { 0, 0, 0x90, 60, 90 }, { 1, 50, 0x80, 60, 0 }, { 1, 50, 0xe0, 0, 64 }, { 1, 50, 0x90, 60, 80 }, { 2, 0, 0x80, 60, 0 } });
}

TEST_CASE ("no note hangs: stop, jump, loop, edits while playing")
{
    Rig r;
    Content c;
    c.notes = { { 1, 0, 5000, 60 }, { 2, 350, 5000, 64 } };
    r.player.set (c);
    r.run (2); CHECK (r.sounding() == 1);
    r.run (1, false); CHECK (r.sounding() == 0);
    r.at = 0; r.run (2);
    r.at = 3000; r.run (1); CHECK (r.sounding() == 0);
    r.at = 0; r.run (4, true, { true, 0, 400 }); CHECK (r.at == 0.0); CHECK (r.sounding() == 0);
    r.run (1); CHECK (r.sounding() == 1);
    r.player.set ({});                                  // deleted while it sounds: it ends when it would have
    r.run (60); CHECK (r.sounding() == 0);
    r.at = 0; r.player.set (c); r.run (1, true, { true, 0, 7 }); CHECK (r.at == 2.0);      // a loop shorter than a block
    CHECK (r.sounding() == 1);
}

TEST_CASE ("random clips, loops and edits leave nothing sounding")
{
    std::mt19937 random (9);
    Rig r;
    for (int run = 0; run < 300; ++run)
    {
        Content c;
        for (int i = 0; i < 30; ++i) c.notes.push_back ({ (Id) i + 1, (Tick) (random() % 3000), (Tick) (1 + random() % 900), 50 + (int) (random() % 6) });
        r.player.set (c);
        r.run (5, true, { random() % 2 == 0, (double) (random() % 500), 1000.0 + random() % 1000 }, 10.0 + random() % 300);
        if (random() % 4 == 0) r.at = (double) (random() % 3000);
    }
    r.run (1, false);
    CHECK (r.sounding() == 0);
}
