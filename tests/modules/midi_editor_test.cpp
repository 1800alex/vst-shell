// The editor as a component: it draws, takes real mouse events and keys, reads and writes MIDI files, and shares a juce::UndoManager.
#include <midi_editor/midi_editor.h>
#include <edit_history/juce_recorder.h>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace med;

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    return Catch::Session().run (argc, argv);
}

namespace
{
struct Desk
{
    edit::History history;
    Clip clip;
    std::unique_ptr<PianoRoll> roll;
    Desk (int w = 1000, int h = 560)
    {
        clip.record = history.recorder();
        clip.edit ("Tune", [] (Content& c)
        {
            for (int i = 0; i < 32; ++i) c.notes.push_back ({ 0, i * 240, 220, 48 + (i * 7) % 24, 30 + i * 3 });
            c.length = 8 * ppq;
        });
        roll = std::make_unique<PianoRoll> (clip);
        roll->setUndo (history);
        roll->setSize (w, h);
    }
    Session& session() { return roll->session(); }
    juce::Image shot() { return roll->createComponentSnapshot (roll->getLocalBounds()); }
    void press (const char* key) { INFO (key); CHECK (roll->keyPressed (juce::KeyPress::createFromDescription (key))); }

    /** As the window system would do it, at places in the note area. */
    void mouse (juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods = {}, int clicks = 1)
    {
        juce::Component* c = nullptr;
        for (auto* child : roll->getChildren()) if (child->getTitle() == "Notes") c = child;
        REQUIRE (c != nullptr);
        const auto left = mods.withFlags (juce::ModifierKeys::leftButtonModifier);
        const auto event = [&] (juce::Point<float> p, juce::ModifierKeys m)
        {
            const auto now = juce::Time::getCurrentTime();
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, m, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, from, now, clicks, p != from);
        };
        c->mouseMove (event (from, mods));
        c->mouseDown (event (from, left));
        if (from != to) { c->mouseDrag (event ((from + to) * 0.5f, left)); c->mouseDrag (event (to, left)); }
        c->mouseUp (event (to, left));
    }
    juce::Point<float> at (double tick, int pitch) { const auto& v = session().view; return { (float) v.x (tick), (float) (v.y (v.rowOf (pitch)) + v.rowHeight * 0.5) }; }
};
int different (const juce::Image& a, const juce::Image& b)
{
    int n = 0;
    for (int y = 0; y < a.getHeight(); y += 2) for (int x = 0; x < a.getWidth(); x += 2) n += a.getPixelAt (x, y) != b.getPixelAt (x, y);
    return n;
}
float contrast (juce::Colour a, juce::Colour b)
{
    const auto light = [] (juce::Colour c) { const auto f = [] (float v) { return v <= 0.03928f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); }; return 0.2126f * f (c.getFloatRed()) + 0.7152f * f (c.getFloatGreen()) + 0.0722f * f (c.getFloatBlue()); };
    const float x = light (a) + 0.05f, y = light (b) + 0.05f;
    return x > y ? x / y : y / x;
}
}

TEST_CASE ("every theme draws, differs from the others and can be read")
{
    Desk d;
    std::vector<juce::Image> shots;
    for (const auto& t : Theme::presets())
    {
        INFO (t.name);
        d.roll->setTheme (t);
        shots.push_back (d.shot());
        for (std::size_t i = 0; i + 1 < shots.size(); ++i) CHECK (different (shots[i], shots.back()) > 20000);
        CHECK (contrast (t.text, t.bar) > 4.5f);
        CHECK (contrast (t.text, t.button) > 4.5f);
        CHECK (contrast (t.text, t.buttonOn) > 4.5f);
        CHECK (contrast (t.textDim, t.bar) > 4.5f);
        CHECK (contrast (t.rulerText, t.ruler) > 4.5f);
        CHECK (contrast (t.keyText, t.keyWhite) > 4.5f);
        CHECK (contrast (t.noteHard, t.rowLight) > 3.0f);
        CHECK (contrast (t.noteSelected, t.rowLight) > 2.0f);
        // by colour, not by lightness: orange on blue is as plain as can be
        const auto a = t.noteSelected, b = t.noteHard;
        CHECK (std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()) > 150);
    }
}

TEST_CASE ("themes go to JSON and back, and a partial one keeps the rest")
{
    for (const auto& t : Theme::presets())
    {
        const auto back = Theme::fromJson (juce::JSON::parse (juce::JSON::toString (t.toJson())), {});
        CHECK (back.name == t.name);
        for (const auto& [name, m] : themeColours()) { INFO (name); CHECK (back.*m == t.*m); }
        for (const auto& [name, m] : themeNumbers()) { INFO (name); CHECK (std::abs (back.*m - t.*m) < 1.0e-5f); }
    }
    const auto t = Theme::fromJson (juce::JSON::parse (R"({ "noteHard": "ff00ff00", "accent": "nonsense", "glow": 0.5 })"), Theme::preset ("Paper"));
    CHECK (t.noteHard == juce::Colour (0xff00ff00));
    CHECK (t.accent == Theme::preset ("Paper").accent);
    CHECK (t.name == "Paper");
    CHECK (t.glow == 0.5f);
    for (const auto& base : Theme::presets())           // a selected note must stand out whatever the accent
        for (float hue = 0.0f; hue < 1.0f; hue += 0.05f)
        {
            const auto a = base.withAccent (juce::Colour::fromHSV (hue, 0.9f, 1.0f, 1.0f));
            INFO (base.name << " " << hue);
            CHECK (std::abs (a.noteSelected.getRed() - a.noteHard.getRed()) + std::abs (a.noteSelected.getGreen() - a.noteHard.getGreen()) + std::abs (a.noteSelected.getBlue() - a.noteHard.getBlue()) > 150);
            CHECK (contrast (a.noteSelected, a.rowLight) > 2.0f);
        }
    const auto red = Theme {}.withAccent (juce::Colours::red);
    CHECK (red.noteHard.getRed() > red.noteHard.getBlue());
    CHECK (red.rowLight == Theme {}.rowLight);
}

TEST_CASE ("another Look replaces what it wants")
{
    struct Dots : Look { int& n; explicit Dots (int& c) : n (c) {} void drawNote (juce::Graphics& g, juce::Rectangle<float> r, const NoteState&) override { ++n; g.fillEllipse (r); } };
    Desk d;
    int drawn = 0;
    d.roll->setTheme (Theme::preset ("Neon"));
    d.roll->setLook (std::make_unique<Dots> (drawn));
    d.shot();
    CHECK (drawn == 32);
    CHECK (d.roll->getTheme().name == "Neon");
}

TEST_CASE ("a real mouse: add, move, undo")
{
    Desk d;
    std::vector<int> heard;
    d.session().audition = [&] (int p, int v, int) { if (v > 0) heard.push_back (p); };
    const auto count = d.clip.get().notes.size();
    const auto before = d.shot();
    const auto place = d.at (5 * 240 + 100, 50);
    d.mouse (place, place);
    REQUIRE (d.clip.get().notes.size() == count + 1);
    CHECK (heard == std::vector<int> { 50 });
    CHECK (different (before, d.shot()) > 20);
    d.mouse (d.at (5 * 240 + 100, 50), d.at (9 * 240 + 100, 53));
    bool there = false;
    for (const auto& n : d.clip.get().notes) there = there || (n.start == 9 * 240 && n.pitch == 53);
    CHECK (there);
    d.press ("ctrl+Z"); d.press ("ctrl+Z");
    CHECK (d.clip.get().notes.size() == count);
    d.press ("ctrl+shift+Z");
    CHECK (d.clip.get().notes.size() == count + 1);
}

TEST_CASE ("keys and every command of the menu")
{
    Desk d;
    CHECK_FALSE (d.roll->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));      // the host's
    CHECK_FALSE (d.roll->keyPressed (juce::KeyPress (juce::KeyPress::leftKey)));
    int played = 0;
    d.roll->onPlay = [&] { ++played; };
    d.press ("spacebar");
    CHECK (played == 1);
    d.press ("ctrl+A");
    CHECK (d.session().selection().size() == 32);
    for (const char* k : { "cursor up", "shift + cursor down", "cursor right", "alt + cursor right", "alt + cursor up", "Q", "shift + Q", "H", "L", "M", "J", "R", "I", "ctrl + D", "ctrl + C", "ctrl + V", "ctrl + X", "ctrl + V", "2", "1", "G", "F", "Z", "backspace", "ctrl + Z" }) d.press (k);
    const std::function<int (const juce::PopupMenu&)> pressAll = [&] (const juce::PopupMenu& m)
    {
        int n = 0;
        for (juce::PopupMenu::MenuItemIterator i (m); i.next();)
        {
            auto& item = i.getItem();
            INFO (item.text);
            if (item.subMenu != nullptr) n += pressAll (*item.subMenu);
            else if (! item.isSeparator) { REQUIRE (item.action); d.session().selectAll(); item.action(); ++n; }
        }
        return n;
    };
    CHECK (pressAll (d.roll->createMenu()) >= 20);
    CHECK (pressAll (d.roll->createLaneMenu()) >= 130);
    d.shot();
    d.history.jump (-1000);
    CHECK (d.clip.get().notes.empty());
}

TEST_CASE ("any size, any fold, without a crash")
{
    Desk d (300, 120);
    for (auto [w, h] : { std::pair { 1, 1 }, { 480, 220 }, { 2400, 1400 }, { 90, 700 }, { 1000, 60 } }) { d.roll->setSize (w, h); d.shot(); }
    d.roll->setSize (900, 500);
    for (int i = 0; i < 4; ++i) { d.session().set ([i] (Settings& s) { s.rows = (Rows) i; s.key = { 9, 2 }; s.rowNames = { { 36, "Kick" } }; s.lane = i == 2 ? pitchBend : i == 3 ? 1 : -1; }); d.shot(); }
    d.roll->setLaneHeight (0); d.shot();
    d.roll->setToolbarVisible (false); d.shot();
    d.roll->setGhosts ({ d.clip.get() }); d.shot();
    d.clip.replace ({}); d.shot();
    d.roll->setPlayhead (500.0, true); d.shot();
}

TEST_CASE ("the playhead turns the page")
{
    Desk d;
    d.session().view.ticksPerPixel = 2.0;
    d.session().view.left = 0.0;
    d.roll->setPlayhead (100.0, true);
    CHECK (d.session().view.left == 0.0);
    d.roll->setPlayhead (5000.0, true);
    CHECK (d.session().view.left > 4000.0);
}

TEST_CASE ("MIDI files")
{
    Song s;
    s.bpm = 93.0;
    s.meter = { 7, 8 };
    s.content.length = 7 * 480 * 2;
    s.content.notes = { { 0, 0, 480, 60, 90, 0 }, { 0, 480, 480, 60, 80, 0 }, { 0, 480, 100, 72, 1, 9 }, { 0, 500, 5, 61, 70, 0, true } };
    s.content.points = { { 0, 10, 74, 33, 2 }, { 0, 20, pitchBend, 12345, 0 }, { 0, 30, channelPressure, 99, 0 } };
    Id last = 0;
    normalise (s.content, last);
    const auto data = writeMidi (s);
    juce::MemoryInputStream in (data, false);
    const auto back = readMidi (in);
    REQUIRE (back);
    CHECK (std::abs (back->bpm - 93.0) < 0.001);
    CHECK (back->meter.beats == 7);
    CHECK (back->meter.unit == 8);
    CHECK (back->content.length == s.content.length);
    REQUIRE (back->content.notes.size() == 3);          // the muted one isn't in the file
    for (std::size_t i = 0; i < 3; ++i) { auto n = back->content.notes[i], m = s.content.notes[i]; n.id = m.id; CHECK (n == m); }
    REQUIRE (back->content.points.size() == 3);
    CHECK (back->content.points[1].value == 12345);

    juce::MemoryInputStream rubbish ("this is no midi file", 20, false);
    CHECK_FALSE (readMidi (rubbish));
    juce::MemoryBlock cut (data.getData(), data.getSize() / 2);
    juce::MemoryInputStream half (cut, false);
    readMidi (half);                                    // whatever it says, no crash

    Desk d;
    const auto count = d.clip.get().notes.size();
    juce::MemoryInputStream again (data, false);
    CHECK (d.roll->importMidi (again, 16 * ppq, "tune"));
    CHECK (d.clip.get().notes.size() == count + 3);
    CHECK (d.history.undoName() == "Import tune");
    d.history.undo();
    CHECK (d.clip.get().notes.size() == count);
}

TEST_CASE ("a clip as text")
{
    Desk d;
    d.clip.edit ("More", [] (Content& c) { c.notes[3].muted = true; c.points = { { 0, 5, pitchBend, 9000, 3 } }; });
    const auto text = encode (d.clip.get());
    const auto back = decode (text);
    REQUIRE (back);
    CHECK (encode (*back) == text);
    CHECK (decode (encode ({})));
    for (const auto* bad : { "", "med1", "med2|1||", "med1|x||", "med1|10|1,2,3;|", "med1|10|1,2,3,4,5,-6;|", "med1|10||1,2,3,4,5;", "med1|99999999999999999999||" }) { INFO (bad); CHECK_FALSE (decode (bad)); }
}

TEST_CASE ("a note's tag goes with it: copies, splits, undo and saved text")
{
    Desk d;
    const auto first = d.clip.get().notes[0].id;
    const auto tagged = [&] { int n = 0; for (const auto& x : d.clip.get().notes) n += x.tag == 2; return n; };
    d.clip.edit ("Tag", [&] (Content& c) { c.notes[0].tag = 2; });
    CHECK (tagged() == 1);
    d.session().select ({ first });
    d.session().duplicate();
    CHECK (tagged() == 2);
    d.session().copy();
    d.session().setCursor (6 * ppq);                    // on free rows: a paste replaces what lies under it
    d.session().paste();
    CHECK (tagged() == 3);
    d.clip.edit ("Split", [&] (Content& c) { edits::split (c, { first }, 100); });
    CHECK (tagged() == 4);
    const auto back = decode (encode (d.clip.get()));
    REQUIRE (back);
    CHECK (encode (*back) == encode (d.clip.get()));
    CHECK (std::count_if (back->notes.begin(), back->notes.end(), [] (const Note& n) { return n.tag == 2; }) == 4);
    for (int i = 0; i < 4; ++i) d.history.undo();
    CHECK (tagged() == 0);
    // what has no tags is written as before they existed, and that is still read
    const auto rows = juce::StringArray::fromTokens (encode (d.clip.get()).fromFirstOccurrenceOf ("|", false, false).fromFirstOccurrenceOf ("|", false, false), ";", {});
    CHECK (juce::StringArray::fromTokens (rows[0], ",", {}).size() == 6);
    const auto old = decode ("med1|960|0,240,60,100,0,1;240,240,62,90,3,0,7;|");
    REQUIRE (old);
    CHECK (old->notes[0].tag == 0);
    CHECK (old->notes[1].tag == 7);
    CHECK_FALSE (decode ("med1|960|0,240,60,100,0,1,2,3;|"));
}

TEST_CASE ("tags have colours in the theme")
{
    Desk d;
    d.clip.edit ("Tag", [] (Content& c) { for (auto& n : c.notes) n.tag = 1; });
    const auto without = d.shot();
    auto t = d.roll->getTheme();
    t.tags = { juce::Colours::red, juce::Colours::lime };
    d.roll->setTheme (t);
    const auto red = d.shot();
    CHECK (different (without, red) > 200);
    d.clip.edit ("Tag", [] (Content& c) { for (auto& n : c.notes) n.tag = 2; });
    CHECK (different (red, d.shot()) > 200);
    d.clip.edit ("Tag", [] (Content& c) { for (auto& n : c.notes) n.tag = 9; });      // no colour for it: not drawn
    CHECK (different (without, d.shot()) == 0);
    const auto same = Theme::fromJson (juce::JSON::parse (juce::JSON::toString (t.toJson())), {});
    CHECK (same.tags == t.tags);
}

TEST_CASE ("an app can have a click for itself")
{
    Desk d;
    const auto before = d.clip.get();
    const auto n = before.notes[3];
    const auto on = d.at ((double) n.start + 60, n.pitch);
    Id got = 0;
    int calls = 0;
    d.roll->onNotePress = [&] (const juce::MouseEvent& e, const Note* note)
    {
        ++calls;
        got = note != nullptr ? note->id : 0;
        return e.mods.isAltDown();
    };
    d.mouse (on, on.translated (80, 0), juce::ModifierKeys::altModifier);           // else: erase
    CHECK (got == n.id);
    CHECK (d.clip.get() == before);
    CHECK_FALSE (d.roll->gestures().isActive());
    d.mouse (on, on.translated (80, 0));                                             // not taken: the note moves
    CHECK (calls == 2);
    CHECK_FALSE (d.clip.get() == before);
}

TEST_CASE ("in a juce::UndoManager, next to a plug-in's own steps")
{
    juce::UndoManager um;
    juce::ValueTree tree ("T");
    Clip clip;
    clip.record = edit::juceRecorder (um);
    const auto pitch = [&] { return clip.get().notes.empty() ? -1 : clip.get().notes[0].pitch; };
    clip.edit ("Add", [] (Content& c) { c.notes.push_back ({}); });
    const Ids ids { clip.get().notes[0].id };
    const auto up = [&] (const char* key) { clip.edit ("Up", [&] (Content& c) { edits::move (c, ids, 0, 1); }, key); };
    um.beginNewTransaction ("Drive");
    tree.setProperty ("drive", 5, &um);
    up ("up"); up ("up"); up ("up");
    CHECK (um.getUndoDescription() == "Up");
    CHECK (pitch() == 63);
    CHECK (um.undo());                                  // three quick ones are one
    CHECK (pitch() == 60);
    CHECK (tree.hasProperty ("drive"));
    CHECK (um.undo());
    CHECK_FALSE (tree.hasProperty ("drive"));
    CHECK (um.undo());
    CHECK (pitch() == -1);
    CHECK_FALSE (um.canUndo());
    CHECK (um.redo()); CHECK (um.redo()); CHECK (um.redo());
    CHECK (pitch() == 63);
    CHECK ((int) tree["drive"] == 5);

    up ("up");                                          // after a redo: a step of its own
    um.beginNewTransaction ("Tone");
    tree.setProperty ("tone", 1, &um);
    up ("up");                                          // and never joined across somebody else's step
    CHECK (pitch() == 65);
    um.undo(); CHECK (pitch() == 64);
    um.undo(); CHECK_FALSE (tree.hasProperty ("tone"));
    um.undo(); CHECK (pitch() == 63);
}

TEST_CASE ("twenty thousand notes stay quick")
{
    Desk d;
    d.clip.edit ("Fill", [] (Content& c) { for (int i = 0; i < 20000; ++i) c.notes.push_back ({ 0, i * 60, 50, 30 + (i * 7) % 60 }); c.length = 20000 * 60; });
    d.session().view.left = 300000; d.session().view.ticksPerPixel = 8.0;
    d.shot();
    const auto t = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 10; ++i) d.shot();
    const auto draw = (juce::Time::getMillisecondCounterHiRes() - t) / 10.0;
    d.session().selectAll();
    const auto u = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 5; ++i) d.session().nudge (1, 0);
    const auto edit = (juce::Time::getMillisecondCounterHiRes() - u) / 5.0;
    std::cout << "20000 notes: " << draw << " ms to draw, " << edit << " ms to move them all\n";
   #ifndef __SANITIZE_ADDRESS__                         // (which makes everything some 25 times slower)
    CHECK (draw < 30.0);
    CHECK (edit < 60.0);
   #endif
}
