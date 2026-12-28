// The Blender-rendered pages. Included by Editor.cpp.

namespace
{
/** Panel printing. */
void print (juce::Graphics& g, const juce::String& text, juce::Point<int> c, float height, juce::Colour ink, bool engraved)
{
    const juce::Rectangle<int> r (c.x - 90, c.y - 8, 180, 16);
    g.setFont (st::fonts::make (height, st::fonts::Weight::semibold, 0.10f));
    if (engraved)
    {
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.drawText (text.toUpperCase(), r.translated (0, 1), juce::Justification::centred, false);
    }
    g.setColour (ink);
    g.drawText (text.toUpperCase(), r, juce::Justification::centred, false);
}

//==============================================================================
/** Two VU meters, nixies and switches on brushed aluminium between walnut cheeks. */
class VintagePage : public RackPage
{
public:
    VintagePage (GalleryProcessor& p, rui::Kit& k) : RackPage (p, k)
    {
        ink = juce::Colour (0xff1c1d20);
        engraved = true;
        add<rui::Panel> ({ 0, 0, 1080, 636 }, k, "panel_walnut").setScrews (false);
        add<rui::Panel> ({ 44, 14, 992, 608 }, k, "panel_silver");

        for (int i = 0; i < 2; ++i) vu[(size_t) i] = &add<rui::VuMeter> ({ 76 + i * 312, 34, 300, 202 }, k);
        label ("Left", { 226, 246 });
        label ("Right", { 538, 246 });

        nixies = &add<rui::Digits> ({ 706, 44, 290, 180 }, k, "nixie", 3);
        label ("Drive dB", { 851, 246 });

        knob ("knob_machined", "drive", { 190, 366 }, 196, "Drive");
        knob ("knob_brass", "tone", { 382, 366 }, 150, "Tone");
        knob ("knob_brass", "width", { 540, 366 }, 150, "Width");
        knob ("knob_chickenhead", "mix", { 700, 366 }, 150, "Mix");
        knob ("knob_fluted", "output", { 890, 366 }, 196, "Output");

        button ("switch_toggle", "power", { 130, 538 }, 72);
        label ("Power", { 130, 606 });
        jewel = &add<rui::Led> ({ 172, 496, 84, 84 }, k, "led_jewel");
        button ("switch_toggle", "boost", { 310, 538 }, 72);
        label ("Boost", { 310, 606 });
        lamp = &add<rui::Led> ({ 354, 512, 50, 50 }, k, "led_round");
        button ("switch_rocker", "pad1", { 480, 538 }, 72).setTint (juce::Colour (0xffff3a14));
        label ("Aux", { 480, 606 });
        knob ("knob_chickenhead", "glow", { 640, 530 }, 116);
        label ("Lamps", { 640, 606 });
        for (int i = 0; i < 2; ++i) add<rui::Ornament> ({ 760 + i * 118, 484, 108, 108 }, k, "jack");
        label ("Input", { 814, 606 });
        label ("Output", { 932, 606 });
        addAndMakeVisible (printing);
    }

    void advance (const Live& live) override
    {
        RackPage::advance (live);
        const float on = value ("power") > 0.5f ? 1.0f : 0.0f;
        power += (on - power) * (1.0f - std::exp (-6.0f * (float) live.dt));      // filaments take their time
        if (std::abs (on - power) < 0.003f) power = on;
        for (size_t i = 0; i < 2; ++i)
        {
            if (std::abs (shown - power * live.glow) > 0.004f) vu[i]->setLamp (juce::Colour (0xffffb050), power * live.glow);
            vu[i]->setLevel (on > 0.5f ? live.vuDb[i] : -100.0f);
            vu[i]->advance (live.dt);
        }
        if (std::abs (shown - power * live.glow) > 0.004f)
        {
            nixies->setTint (juce::Colour (0xffff6a1c));
            nixies->setGlow (power * live.glow);
            shown = power * live.glow;
        }
        nixies->setText (juce::String (juce::roundToInt (value ("drive"))).paddedLeft ('0', 3));
        jewel->setTint (juce::Colour (0xffff2412));
        jewel->setLevel (power * live.glow);
        lamp->setTint (juce::Colour (0xffffa31a));
        lamp->setLevel (value ("boost") * power * live.glow);
    }

private:
    std::array<rui::VuMeter*, 2> vu {};
    rui::Digits* nixies = nullptr;
    rui::Led *jewel = nullptr, *lamp = nullptr;
    float power = 1.0f, shown = -1.0f;
    Printing printing { *this };
};

//==============================================================================
/** Black anodised rack unit: spectrum behind glass, 7-segment read-outs, halo knobs, pads. */
class ModernPage : public RackPage
{
public:
    ModernPage (GalleryProcessor& p, rui::Kit& k) : RackPage (p, k)
    {
        add<rui::Panel> ({ 0, 0, 1080, 636 }, k, "panel_black");

        auto& scope = add<rui::GlassDisplay> ({ 40, 22, 640, 238 }, k, "display_panel");
        trace = std::make_unique<Trace> (p.postAnalyzer);
        scope.addAndMakeVisible (*trace);
        trace->setBounds (scope.getWindow());

        const std::array<const char*, 2> ids { "drive", "output" };
        for (int i = 0; i < 2; ++i)
        {
            auto& window = add<rui::GlassDisplay> ({ 694, 22 + i * 122, 232, 116 }, k, "display_small");
            auto digits = std::make_unique<rui::Digits> (k, "seven_segment", 4);
            window.addAndMakeVisible (*digits);
            digits->setBounds (window.getWindow().reduced (6, 5));
            readout[(size_t) i] = { std::move (digits), ids[(size_t) i] };
        }
        for (int i = 0; i < 2; ++i) bars[(size_t) i] = &add<rui::BarMeter> ({ 940 + i * 50, 18, 50, 226 }, k);
        label ("L", { 965, 254 });
        label ("R", { 1015, 254 });

        knob ("knob_halo", "drive", { 142, 366 }, 190, "Drive");
        knob ("knob_halo", "tone", { 322, 366 }, 150, "Tone");
        knob ("knob_halo", "width", { 476, 366 }, 150, "Width");
        knob ("knob_halo", "mix", { 630, 366 }, 150, "Mix");
        knob ("knob_crystal", "glow", { 806, 366 }, 164, "Glow");
        fader ("output", { 902, 282, 60, 292 }, "Output");
        fader ("drive", { 976, 282, 60, 292 }, "Drive");

        static const std::array<juce::uint32, 4> colours { 0xffff2a5c, 0xffff8a14, 0xff1fd8ff, 0xff8a4bff };
        for (int i = 0; i < 4; ++i)
            button ("button_pad", "pad" + juce::String (i + 1), { 104 + i * 114, 538 }, 116).setTint (juce::Colour (colours[(size_t) i]));
        button ("button_metal", "power", { 588, 534 }, 112, "Power").setTint (juce::Colour (0xff25b8ff));
        button ("button_metal", "boost", { 704, 534 }, 112, "Boost").setTint (juce::Colour (0xffff3a14));
        button ("button_square", "pad1", { 824, 510 }, 104).setTint (juce::Colour (0xff2dff62));
        button ("button_square", "pad2", { 824, 572 }, 104).setTint (juce::Colour (0xffff8a14));
        addAndMakeVisible (printing);
    }

    void advance (const Live& live) override
    {
        RackPage::advance (live);
        trace->setColour (live.tint);
        trace->setGlow (live.glow);
        trace->advance (live.dt);
        for (auto& r : readout)
        {
            r.digits->setTint (live.tint);
            r.digits->setGlow (live.glow);
            r.digits->setText (juce::String (value (r.id), 1));
        }
        for (size_t i = 0; i < 2; ++i) bars[i]->setLevel (live.peak[i], live.hold[i]);
    }

private:
    struct Readout { std::unique_ptr<rui::Digits> digits; const char* id = nullptr; };
    std::unique_ptr<Trace> trace;
    std::array<Readout, 2> readout;
    std::array<rui::BarMeter*, 2> bars {};
    Printing printing { *this };
};

//==============================================================================
/** Every item, on a panel of choice, in the colour and brightness of the "Colour" and "Glow" parameters. */
class GalleryPage : public RackPage
{
public:
    GalleryPage (GalleryProcessor& p, rui::Kit& k) : RackPage (p, k)
    {
        sheet = &add<rui::Panel> ({ 0, 0, 1080, 636 }, k, "panel_powder");
        const char* names[] = { "machined", "brass", "fluted", "chickenhead", "crystal", "halo" };
        for (int i = 0; i < 6; ++i) knob ("knob_" + juce::String (names[i]), "drive", { 94 + i * 132, 80 }, 128, names[i]);
        fader ("output", { 830, 14, 60, 270 }, "fader");
        bar = &add<rui::BarMeter> ({ 906, 14, 60, 270 }, k);
        label ("led bar", { 936, 292 });
        const char* lamps[] = { "led_round", "led_jewel" };
        for (int i = 0; i < 2; ++i) leds[(size_t) i] = &add<rui::Led> (juce::Rectangle<int> (i == 0 ? 52 : 90, i == 0 ? 52 : 90).withCentre ({ 1016, i == 0 ? 50 : 140 }), k, lamps[i]);
        label ("led", { 1016, 86 });
        label ("jewel", { 1016, 194 });
        add<rui::Ornament> ({ 978, 210, 76, 76 }, k, "jack");
        label ("jack", { 1016, 292 });

        const std::array<std::tuple<const char*, const char*, int>, 6> switches {{
            { "button_pad", "pad1", 96 }, { "button_metal", "pad2", 96 }, { "button_square", "pad3", 100 }, { "switch_rocker", "pad4", 70 }, { "switch_toggle", "boost", 62 },
            { "footswitch", "power", 88 } }};
        int x = 88;
        for (const auto& [name, id, w] : switches)
        {
            tinted.push_back (&button (name, id, { x, 232 }, w));
            label (juce::String (name).replace ("button_", "").replace ("switch_", ""), { x, 292 });
            x += 132;
        }
        segments = std::make_unique<rui::Digits> (k, "seven_segment", 5);
        auto& window = add<rui::GlassDisplay> ({ 30, 312, 330, 130 }, k, "display_wide");
        window.addAndMakeVisible (*segments);
        segments->setBounds (window.getWindow().reduced (6));
        label ("seven segment behind glass", { 195, 452 });
        nixies = &add<rui::Digits> ({ 372, 306, 300, 146 }, k, "nixie", 4);
        label ("nixie", { 522, 452 });
        vu = &add<rui::VuMeter> ({ 690, 308, 206, 140 }, k);
        label ("vu", { 793, 452 });
        auto& scope = add<rui::GlassDisplay> ({ 906, 312, 150, 130 }, k, "display_small");
        trace = std::make_unique<Trace> (p.postAnalyzer);
        scope.addAndMakeVisible (*trace);
        trace->setBounds (scope.getWindow());
        label ("any size", { 981, 452 });

        x = 40;
        for (const auto* name : { "panel_black", "panel_silver", "panel_powder", "panel_walnut" })
        {
            auto& s = add<Swatch> ({ x, 474, 160, 84 }, k, name);
            s.setScrews (false);
            s.onClick = [this, n = juce::String (name)] { sheet->setItem (n); ink = juce::Colour (n == "panel_silver" ? 0xff1c1d20 : 0xffd9dade); engraved = n == "panel_silver"; printing.repaint(); };
            label (juce::String (name).fromFirstOccurrenceOf ("_", false, false), { x + 80, 568 });
            x += 176;
        }
        colour = std::make_unique<st::Segmented> (p.param ("colour"), &p.undoManager);
        addAndMakeVisible (*colour);
        colour->setBounds (752, 492, 296, 26);
        glow = std::make_unique<st::NumberBox> (p.param ("glow"), &p.undoManager, "Glow");
        addAndMakeVisible (*glow);
        glow->setBounds (752, 530, 110, 26);
        reload.onClick = [this] { kit.clear(); if (auto* e = findParentComponentOfClass<GalleryEditor>()) juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<GalleryEditor> (e)] { if (safe != nullptr) safe->showPage (3); }); };
        reload.setTooltip ("Reads the rendered pictures again (after make render)");
        addAndMakeVisible (reload);
        reload.setBounds (938, 530, 110, 26);
        addAndMakeVisible (printing);
    }

    void advance (const Live& live) override
    {
        RackPage::advance (live);
        for (auto* b : tinted) b->setTint (live.tint);
        for (auto* l : leds) { l->setTint (live.tint); l->setLevel (live.glow); }
        bar->setLevel (live.peak[0], live.hold[0]);
        for (auto* d : { segments.get(), nixies }) { d->setTint (live.tint); d->setGlow (live.glow); }
        segments->setText (juce::String (value ("drive"), 2));
        nixies->setText (juce::String (juce::roundToInt (value ("drive") * 100.0f)).paddedLeft ('0', 4));
        vu->setLamp (live.tint.interpolatedWith (juce::Colours::white, 0.45f), live.glow);
        vu->setLevel (live.vuDb[0]);
        vu->advance (live.dt);
        trace->setColour (live.tint);
        trace->setGlow (live.glow);
        trace->advance (live.dt);
    }

private:
    struct Swatch : rui::Panel
    {
        using rui::Panel::Panel;
        std::function<void()> onClick;
        void mouseUp (const juce::MouseEvent& e) override { if (onClick && contains (e.getPosition())) onClick(); }
    };

    rui::Panel* sheet = nullptr;
    rui::BarMeter* bar = nullptr;
    rui::Digits* nixies = nullptr;
    rui::VuMeter* vu = nullptr;
    std::array<rui::Led*, 2> leds {};
    std::vector<rui::Button*> tinted;
    std::unique_ptr<rui::Digits> segments;
    std::unique_ptr<Trace> trace;
    std::unique_ptr<st::Segmented> colour;
    std::unique_ptr<st::NumberBox> glow;
    st::PillButton reload { "Reload assets" };
    Printing printing { *this };
};
}

RackPage::Printing::Printing (RackPage& o) : owner (o) { setInterceptsMouseClicks (false, false); setBounds (0, 0, 1080, 636); setBufferedToImage (true); }

void RackPage::Printing::paint (juce::Graphics& g)
{
    for (const auto& l : owner.labels) print (g, l.text, l.centre, l.height, owner.ink, owner.engraved);
}

std::unique_ptr<Page> makeVintagePage (GalleryProcessor& p, rui::Kit& k) { return std::make_unique<VintagePage> (p, k); }
std::unique_ptr<Page> makeModernPage (GalleryProcessor& p, rui::Kit& k)  { return std::make_unique<ModernPage> (p, k); }
std::unique_ptr<Page> makeGalleryPage (GalleryProcessor& p, rui::Kit& k) { return std::make_unique<GalleryPage> (p, k); }
