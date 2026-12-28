// ST Shell's own controls, untouched. Included by Editor.cpp.

namespace
{
class ShellPage : public Page
{
public:
    explicit ShellPage (GalleryProcessor& p) : proc (p), trace (p.postAnalyzer), meter (p.outputMeter, "Out")
    {
        addAndMakeVisible (trace);
        trace.setColour (st::Theme::get().spectrum);
        classic.setClickingTogglesState (false);
        silk.setClickingTogglesState (false);
        classic.onClick = [this] { setStyle (st::Theme::Style::classic); };
        silk.onClick = [this] { setStyle (st::Theme::Style::silk); };
        addAndMakeVisible (classic);
        addAndMakeVisible (silk);
        addAndMakeVisible (meter);
        meter.setShowScale (true);
        build();
    }
    ~ShellPage() override { st::Theme::get().style = st::Theme::Style::classic; }

    void advance (const Live& live) override { trace.advance (live.dt); }

    void paint (juce::Graphics& g) override
    {
        const juce::Rectangle<float> bar (40, 268, 1000, 340);
        if (st::Theme::get().isSilk()) st::paint::smokedPanel (g, bar, 14.0f);
        else                           st::paint::glass (g, bar, 9.0f);
        st::paint::fadedLine (g, { 70, 448 }, { 900, 448 }, st::Theme::get().text.withAlpha (0.15f));
    }

    void resized() override
    {
        trace.setBounds (0, 0, getWidth(), 262);
        classic.setBounds (40, 12, 76, 24);
        silk.setBounds (122, 12, 60, 24);
        meter.setBounds (940, 290, 70, 296);
        int x = 70;
        for (auto& k : knobs) { k->setBounds (x, 292, 122, 136); x += 140; }
        x = 70;
        for (auto& f : faders) { f->setBounds (x, 462, 48, 132); x += 60; }
        if (chooser == nullptr) return;
        segmented->setBounds (270, 480, 330, 28);
        chooser->setBounds (270, 536, 130, 28);
        number->setBounds (420, 536, 100, 28);
        x = 640;
        for (auto& c : chips) { c->setBounds (x, 480, 76, 28); x += 86; }
    }

private:
    void setStyle (st::Theme::Style s) { st::Theme::get().style = s; build(); repaint(); }

    /** Controls pick their look when they are made, so a change of style makes them again. */
    void build()
    {
        const bool isSilk = st::Theme::get().isSilk();
        classic.setToggleState (! isSilk, juce::dontSendNotification);
        silk.setToggleState (isSilk, juce::dontSendNotification);
        knobs.clear(); faders.clear(); chips.clear();
        auto* um = &proc.undoManager;
        using L = st::Knob::Look;
        const std::array<std::tuple<const char*, const char*, L>, 6> all {{
            { "drive", "Ringed", L::ringed }, { "tone", "Classic", L::classic }, { "width", "Arc", L::arc },
            { "mix", "Flat", L::flat }, { "output", "Glass", L::glass }, { "glow", "Dial", L::dial } }};
        const auto& t = st::Theme::get();
        int i = 0;
        for (const auto& [id, name, look] : all)
        {
            auto k = std::make_unique<st::Knob> (proc.param (id), um, name);
            k->setLook (look);
            k->setSize (st::Knob::Size::large);
            k->setColour (look == L::ringed ? t.accent : t.seriesColour (i));
            k->setBipolar (juce::String (id) == "tone" || juce::String (id) == "output");
            if (look == L::ringed) k->setRimParameter (&proc.param ("width"), "Width");
            if (look == L::dial) { k->setRimParameter (&proc.param ("output"), "Output"); k->setRimStyle (st::Knob::RimStyle::ticks); k->setCentreReadout (true); }
            addAndMakeVisible (*k);
            knobs.push_back (std::move (k));
            ++i;
        }
        for (const auto* id : { "drive", "tone", "output" })
        {
            faders.push_back (std::make_unique<st::Fader> (proc.param (id), um, proc.param (id).getName (10)));
            addAndMakeVisible (*faders.back());
        }
        for (const auto* id : { "power", "boost", "pad1" })
        {
            chips.push_back (std::make_unique<st::ToggleChip> (proc.param (id), um, proc.param (id).getName (10), t.accent));
            addAndMakeVisible (*chips.back());
        }
        segmented = std::make_unique<st::Segmented> (proc.param ("colour"), um);
        chooser = std::make_unique<st::Dropdown> (proc.param ("colour"), um);
        number = std::make_unique<st::NumberBox> (proc.param ("drive"), um, "Drive");
        for (juce::Component* c : { (juce::Component*) segmented.get(), (juce::Component*) chooser.get(), (juce::Component*) number.get() }) addAndMakeVisible (c);
        resized();
    }

    GalleryProcessor& proc;
    Trace trace;
    st::LevelMeter meter;
    st::PillButton classic { "Classic" }, silk { "Silk" };
    std::vector<std::unique_ptr<st::Knob>> knobs;
    std::vector<std::unique_ptr<st::Fader>> faders;
    std::vector<std::unique_ptr<st::ToggleChip>> chips;
    std::unique_ptr<st::Segmented> segmented;
    std::unique_ptr<st::Dropdown> chooser;
    std::unique_ptr<st::NumberBox> number;
};
}

std::unique_ptr<Page> makeShellPage (GalleryProcessor& p) { return std::make_unique<ShellPage> (p); }
