// A curve for the drive, once round per bar, behind glass. Included by Editor.cpp.

namespace
{
class CurvePage : public RackPage
{
public:
    CurvePage (GalleryProcessor& p, rui::Kit& k) : RackPage (p, k)
    {
        add<rui::Panel> ({ 0, 0, 1080, 636 }, k, "panel_black").setScrews (false);
        auto& window = add<rui::GlassDisplay> ({ 10, 4, 1060, 458 }, k, "display_panel");
        window.setReflection (0.35f);
        window.addAndMakeVisible (graph);
        graph.setBounds (window.getWindow());
        graph.onChange = [this] { proc.hearCurve (graph.get()); };
        graph.onEdit = [this] (const crv::Curve& before) { proc.editCurve (before, graph.get()); };

        const char* names[] { "Linear", "Rise late", "Rise early", "Smooth" };
        for (int i = 0; i < 4; ++i)
        {
            auto* b = shapes.add (new st::PillButton (names[i]));
            b->setClickingTogglesState (false);
            b->onClick = [this, i] { auto c = proc.getCurve(); c.shape = (crv::Shape) i; proc.editCurve (proc.getCurve(), c); };
            addAndMakeVisible (b);
            b->setBounds (490 + i * 94, 530, 90, 26);
        }
        label ("Shape", { 676, 572 });

        knob ("knob_halo", "drive", { 84, 538 }, 120, "Drive");
        knob ("knob_halo", "curveDepth", { 206, 538 }, 120, "Depth");
        button ("switch_rocker", "curveOn", { 318, 538 }, 58, "Curve");
        play = &button ("button_metal", {}, { 414, 538 }, 76, "Play");
        play->setTint (juce::Colour (0xff2dff62));
        play->onClick = [this] { proc.playing = ! proc.playing; };
        for (int i = 0; i < 2; ++i) vu[(size_t) i] = &add<rui::VuMeter> ({ 872 + i * 98, 504, 96, 65 }, k);
        label ("Out", { 969, 590 });
        addAndMakeVisible (printing);
    }

    void advance (const Live& live) override
    {
        RackPage::advance (live);
        play->setToggleState (proc.running, juce::dontSendNotification);
        if (! graph.isDragging() && ! (graph.get() == proc.getCurve())) graph.set (proc.getCurve());      // undo, a session
        for (int i = 0; i < shapes.size(); ++i) shapes[i]->setToggleState (i == (int) proc.getCurve().shape, juce::dontSendNotification);
        graph.setActive (value ("curveOn") > 0.5f);
        graph.setPlayhead (proc.curvePosition);
        if (live.tint != tint) { tint = live.tint; restyle(); }
        if (const float now = value ("curveDepth"); ! juce::approximatelyEqual (depth, now)) { depth = now; relabel(); }
        for (size_t i = 0; i < 2; ++i)
        {
            if (std::abs (shownGlow - live.glow) > 0.004f) vu[i]->setLamp (juce::Colour (0xffffb050), live.glow);
            vu[i]->setLevel (live.vuDb[i]);
            vu[i]->advance (live.dt);
        }
        shownGlow = live.glow;
    }

private:
    void restyle()
    {
        crv::CurveEditor::Style s;
        const auto& t = st::Theme::get();
        s.background = t.bg1;
        s.text = t.text;
        s.line = tint;
        s.point = tint.interpolatedWith (juce::Colours::white, 0.65f);
        s.font = [] { return st::fonts::make (12.0f, st::fonts::Weight::semibold); };
        s.margins = { 22, 78, 34, 22 };
        graph.setStyle (std::move (s));
    }
    void relabel()
    {
        const auto db = [this] (double y) { return "+" + juce::String (y * depth, 1) + " dB"; };
        graph.setLabels ({ db (1), db (0.5), db (0), " BEAT", [] (double x) { return x < 1 ? juce::String (1 + 4 * x) : juce::String(); }, db });
    }

    crv::CurveEditor graph;
    juce::OwnedArray<st::PillButton> shapes;
    rui::Button* play = nullptr;
    std::array<rui::VuMeter*, 2> vu {};
    juce::Colour tint;
    float shownGlow = -1.0f, depth = -1.0f;
    Printing printing { *this };
};
}

std::unique_ptr<Page> makeCurvePage (GalleryProcessor& p, rui::Kit& k) { return std::make_unique<CurvePage> (p, k); }
