#pragma once
#include "Editor.h"

std::unique_ptr<Page> makeShellPage (GalleryProcessor&);
std::unique_ptr<Page> makeVintagePage (GalleryProcessor&, rui::Kit&);
std::unique_ptr<Page> makeModernPage (GalleryProcessor&, rui::Kit&);
std::unique_ptr<Page> makeGalleryPage (GalleryProcessor&, rui::Kit&);
std::unique_ptr<Page> makeMidiPage (GalleryProcessor&, rui::Kit&);
std::unique_ptr<Page> makePedalsPage (GalleryProcessor&, rui::Kit&);
/** The skins that the Pedals page offers. */
const juce::StringArray& pedalStyles();
std::unique_ptr<Page> makeCurvePage (GalleryProcessor&, rui::Kit&);

/** Rendered controls bound to parameters, with captions printed on the panel. */
class RackPage : public Page
{
public:
    RackPage (GalleryProcessor& p, rui::Kit& k) : proc (p), kit (k) {}
    void advance (const Live&) override;

protected:
    /** The captions: one picture above the panel. Make it the page's last child. */
    struct Printing : juce::Component
    {
        explicit Printing (RackPage&);
        void paint (juce::Graphics&) override;
        RackPage& owner;
    };
    using APVTS = juce::AudioProcessorValueTreeState;
    /** Centre of the control in page coordinates; `size` is the width of the whole sprite. */
    rui::Knob& knob (const juce::String& item, const juce::String& param, juce::Point<int> centre, int size, const juce::String& caption = {});
    rui::Button& button (const juce::String& item, const juce::String& param, juce::Point<int> centre, int width, const juce::String& caption = {});
    rui::Fader& fader (const juce::String& param, juce::Rectangle<int> area, const juce::String& caption);
    void label (const juce::String& text, juce::Point<int> centre, float height = 11.0f);
    template <typename T, typename... A> T& add (juce::Rectangle<int> area, A&&... args)
    {
        auto c = std::make_unique<T> (std::forward<A> (args)...);
        auto& r = *c;
        addAndMakeVisible (r);
        r.setBounds (area);
        owned.push_back (std::move (c));
        return r;
    }
    float value (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    GalleryProcessor& proc;
    rui::Kit& kit;
    juce::Colour ink { 0xffd9dade };
    bool engraved = false;                              // dark ink with a light lower edge, for bright metal

private:
    struct Label { juce::String text; juce::Point<int> centre; float height; };
    std::vector<Label> labels;
    std::vector<rui::Knob*> knobs;
    std::vector<rui::Button*> buttons;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::unique_ptr<APVTS::SliderAttachment>> sliderAttachments;     // after `owned`: they go first
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> buttonAttachments;
};

/** The live spectrum as a glowing trace, for a GlassDisplay's window. */
class Trace : public juce::Component
{
public:
    explicit Trace (st::AnalyzerSource&);
    void advance (double dt);
    void setColour (juce::Colour c) { if (c != colour) { colour = c; repaint(); } }
    void setGlow (float g) { if (std::abs (g - glow) > 0.004f) { glow = g; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    static st::SpectrumAnalyzerOptions options();
    st::SpectrumAnalyzer analyser;
    juce::Colour colour { 0xff35c8ff };
    float glow = 1.0f;
};
