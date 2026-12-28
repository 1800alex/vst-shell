// Three stomp boxes on a ped::BoardPanel: their order is the order of the sound. Included by Editor.cpp.
#include <pedal_ui/pedal_ui.h>

namespace
{
class PedalBoard : public ped::BoardPanel
{
public:
    PedalBoard (GalleryProcessor& p, rui::Kit& k) : BoardPanel (p, p.apvts, p.levels, boardOptions()), proc (p), rendered (k, "footswitch")
    {
        knob ("drive", "DRIVE", 112, 96);
        knob ("mix", "MIX", 268, 96);
        button ("boost", "Boost", 268, 256, 44, ped::Style::small);
        button ("driveOn", "Drive engage", driveX, 514, 84);
        knob ("width", "WIDTH", widthX, 96);
        button ("widthOn", "Width engage", widthX, 514, 84);
        knob ("tone", "TONE", toneX, 96);
        // the same switch from the rendered kit, next to the two that the board draws
        rendered.setTitle ("Tone engage");
        rendered.rightClick = [this] { return rightClick ("toneOn", rendered); };
        place (rendered, juce::Rectangle<int> (104, 104).withCentre ({ toneX, 514 }));
    }

    void advance (const Live& live) { rendered.advance (live.dt); }

private:
    static constexpr int driveX = 190, widthX = 510, toneX = 790;

    static ped::BoardOptions boardOptions()
    {
        ped::BoardOptions o;
        o.width = 1080;
        o.height = 636 - stripHeight;
        o.orderParameter = "order";
        o.meter = { 950, 18, ped::meterWidth, 560 };
        const auto& names = GalleryProcessor::pedalNames;
        o.pedals = { { names[0], { 30, 18, 320, 560 }, juce::Colour (0xff7a4a22), juce::Colour (0xff3d2110), juce::Colour (0xff5c3417) },
                     { names[1], { 380, 18, 260, 560 }, juce::Colour (0xff4a6288), juce::Colour (0xff212e45), juce::Colour (0xff314260) },
                     { names[2], { 670, 18, 250, 560 }, juce::Colour (0xff3f6b45), juce::Colour (0xff1b3320), juce::Colour (0xff28492d) } };
        return o;
    }

    bool rightClick (const juce::String& id, juce::Component& control) override
    {
        juce::PopupMenu menu;
        proc.midiLearn.addTo (menu, id);
        st::showMenu (menu, &control, {}, true);
        return true;
    }

    void paintBoard (juce::Graphics& g) override
    {
        const auto id = proc.midiLearn.learning();
        const bool learning = id.isNotEmpty();
        ped::paint::text (g, learning ? "MOVE A CONTROLLER FOR " + proc.param (id).getName (40).toUpperCase() : juce::String ("RIGHT-CLICK: MIDI LEARN"), 962, 30, 11, learning ? palette.accent : palette.dim, 0.03f);
    }

    void paintPedal (juce::Graphics& g, int pedal) override
    {
        const char* switches[] { "driveOn", "widthOn", "toneOn" };
        const char* names[] { "DRIVE", "WIDTH", "TONE" };
        const int centres[] { driveX, widthX, toneX };
        const auto cx = (float) centres[pedal];
        const bool lit = on (switches[pedal]);
        const auto window = juce::Rectangle<float> (180, 110).withCentre ({ cx, 332 });
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (window, 10);
        g.setColour (palette.accent.withAlpha (0.5f));
        g.drawRoundedRectangle (window, 10, 1.2f);
        g.setColour (lit ? palette.accent : palette.dim);
        g.strokePath (pedal == 0 ? driveArt (window.reduced (14)) : pedal == 1 ? widthArt (window.reduced (14)) : toneArt (window.reduced (14)), juce::PathStrokeType (2.2f));
        if (pedal == 0) ped::paint::text (g, "BOOST", 268, 228, 12, on ("boost") ? palette.text : palette.dim);
        ped::paint::text (g, names[pedal], cx, 408, 24, palette.text, 0.18f);
        ped::paint::lamp (g, cx, 442, lit, palette.lamp);
    }

    /** What comes out for what goes in. */
    juce::Path driveArt (juce::Rectangle<float> r) const
    {
        const float d = juce::Decibels::decibelsToGain (value ("drive") + (on ("boost") ? 6.0f : 0.0f)) * 0.5f, m = value ("mix") * 0.01f;
        juce::Path p;
        for (int i = 0; i <= 60; ++i)
        {
            const float x = (float) i / 30.0f - 1.0f, y = x + m * (std::tanh (x * d) / std::tanh (juce::jmax (1.0f, d)) - x);
            const juce::Point<float> at (r.getCentreX() + x * r.getWidth() * 0.5f, r.getCentreY() - y * r.getHeight() * 0.5f);
            i == 0 ? p.startNewSubPath (at) : p.lineTo (at);
        }
        return p;
    }
    /** Left and right, as far apart as they sound. */
    juce::Path widthArt (juce::Rectangle<float> r) const
    {
        const float gap = value ("width") * 0.005f * r.getWidth() * 0.32f;
        juce::Path p;
        for (float side : { -1.0f, 1.0f }) p.addEllipse (juce::Rectangle<float> (54, 54).withCentre (r.getCentre().translated (side * gap, 0)));
        return p;
    }
    /** The frequency response. */
    juce::Path toneArt (juce::Rectangle<float> r) const
    {
        const float t = value ("tone") * 0.01f * r.getHeight() * 0.45f;
        juce::Path p;
        for (int i = 0; i <= 60; ++i)
        {
            const float x = (float) i / 60.0f;
            const juce::Point<float> at (r.getX() + x * r.getWidth(), r.getCentreY() - t * std::tanh ((x - 0.5f) * 6.0f));
            i == 0 ? p.startNewSubPath (at) : p.lineTo (at);
        }
        return p;
    }

    GalleryProcessor& proc;
    ped::RightClickable<rui::Button> rendered;
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment { proc.apvts, "toneOn", rendered };
};

class PedalsPage : public Page
{
public:
    PedalsPage (GalleryProcessor& p, rui::Kit& k) : board (p, k) { addAndMakeVisible (board); }
    void advance (const Live& live) override { board.advance (live); }

private:
    PedalBoard board;
};
}

std::unique_ptr<Page> makePedalsPage (GalleryProcessor& p, rui::Kit& k) { return std::make_unique<PedalsPage> (p, k); }
