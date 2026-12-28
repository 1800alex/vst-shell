// The curve editor with real mouse events: one edit per press, the callbacks, and what is drawn.
#include <curve_editor/curve_editor.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

namespace
{
using namespace juce;

struct Desk
{
    crv::CurveEditor e;
    int changes = 0;
    std::vector<crv::Curve> edits;                       // what there was before each
    Desk()
    {
        e.setSize (500, 260);
        e.onChange = [this] { ++changes; };
        e.onEdit = [this] (const crv::Curve& was) { edits.push_back (was); };
    }
    MouseEvent event (Point<float> p, Point<float> from, int button)
    {
        return { Desktop::getInstance().getMainMouseSource(), p, button, 1.0f, 0, 0, 0, 0, &e, &e, Time::getCurrentTime(), from, Time::getCurrentTime(), 1, p != from };
    }
    void mouse (crv::Point from, crv::Point to, bool up = true, int button = ModifierKeys::leftButtonModifier)
    {
        const auto a = e.position (from), b = e.position (to);
        e.mouseDown (event (a, a, button));
        if (a != b) { e.mouseDrag (event ((a + b) * 0.5f, a, button)); e.mouseDrag (event (b, a, button)); }
        if (up) e.mouseUp (event (b, a, button));
    }
    Image shot() { return e.createComponentSnapshot (e.getLocalBounds()); }
};
int unlike (const Image& a, const Image& b)
{
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) n += a.getPixelAt (x, y) != b.getPixelAt (x, y);
    return n;
}
}

TEST_CASE ("a press adds a point, a drag moves it, and it is one edit")
{
    Desk d;
    d.mouse ({ 0.5, 0.2 }, { 0.25, 0.8 });
    REQUIRE (d.e.get().points.size() == 3);
    CHECK (d.e.get().points[1].x == Catch::Approx (0.25).margin (0.01));
    CHECK (d.e.get().points[1].y == Catch::Approx (0.8).margin (0.01));
    REQUIRE (d.edits.size() == 1);
    CHECK (d.edits[0] == crv::Curve {});
    CHECK (d.changes == 3);
    d.mouse ({ 0.25, 0.8 }, { 0.25, 0.8 });              // held and let go: nothing
    CHECK (d.edits.size() == 1);
    d.mouse ({ 0.25, 0.8 }, { 0.25, 0.8 }, true, ModifierKeys::rightButtonModifier);
    CHECK (d.e.get() == crv::Curve {});
    CHECK (d.edits.size() == 2);
    d.mouse ({ 0, 0 }, { 0, 0 }, true, ModifierKeys::rightButtonModifier);       // an end stays
    d.mouse ({ 0.5, 0.1 }, { 0.5, 0.1 }, true, ModifierKeys::rightButtonModifier);
    CHECK (d.edits.size() == 2);
}

TEST_CASE ("a drag can be taken back, and set() ends it")
{
    Desk d;
    d.mouse ({ 0.5, 0.2 }, { 0.3, 0.9 }, false);
    CHECK (d.e.isDragging());
    d.e.cancel();
    CHECK (d.e.get() == crv::Curve {});
    d.e.mouseUp (d.event ({}, {}, 0));
    d.mouse ({ 0.5, 0.2 }, { 0.3, 0.9 }, false);
    d.e.set ({});
    CHECK_FALSE (d.e.isDragging());
    CHECK (d.edits.empty());
}

TEST_CASE ("a curve as text comes back, and damaged text doesn't")
{
    crv::Curve c { { { 0, 0.25 }, { 1.0 / 3.0, 1 }, { 1, 0 } }, crv::Shape::sCurve };
    const auto text = crv::encode (c);
    const auto back = crv::decode (text);
    REQUIRE (back);
    CHECK (crv::encode (*back) == text);
    CHECK (back->shape == c.shape);
    CHECK (back->points.size() == 3);
    CHECK (back->points[1].x == Catch::Approx (1.0 / 3.0));
    for (const auto* bad : { "", "crv1", "crv1|0|", "crv1|0|0,0;", "crv1|9|0,0;1,1;", "crv1|0|0,0;0,1;", "crv1|0|0,0;1,2;", "crv1|0|0,0;x,1;", "crv1|0|0,0;1;", "crv1|0|0,0;0.5,nan;1,1;", "crv2|0|0,0;1,1;" })
    {
        INFO (bad);
        CHECK_FALSE (crv::decode (bad));
    }
}

TEST_CASE ("someone else's curve is shown and can't be edited")
{
    Desk d;
    const auto own = d.shot();
    d.e.setSource ([] (double x) { return 0.5 + 0.5 * std::sin (12 * x); });
    CHECK (unlike (own, d.shot()) > 300);
    d.mouse ({ 0.5, 0.2 }, { 0.3, 0.9 });
    CHECK (d.edits.empty());
    d.e.setSource ({});
    CHECK (unlike (own, d.shot()) == 0);
}

TEST_CASE ("playhead, labels, colours and an inactive curve are drawn")
{
    Desk d;
    auto last = d.shot();
    const auto differs = [&] { const auto now = d.shot(); const bool b = unlike (last, now) > 20; last = now; return b; };
    d.e.setPlayhead (0.4);
    CHECK (differs());
    d.e.setActive (false);
    CHECK (differs());
    d.e.setLabels ({ "100%", "0", "-100%", "BEAT", [] (double x) { return String (x * 4, 1); }, [] (double) { return String ("held"); } });
    CHECK (differs());
    crv::CurveEditor::Style s;
    s.line = Colours::red;
    s.background = Colours::black;
    d.e.setStyle (s);
    CHECK (differs());
    d.mouse ({ 0, 0 }, { 0, 0 }, false);                 // "held" in place of "0", and full colour
    CHECK (differs());
}
