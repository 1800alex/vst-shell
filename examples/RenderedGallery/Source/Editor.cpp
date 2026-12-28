#include "Pages.h"
#include "Rack.cpp"
#include "ShellPage.cpp"
#include "RenderedPages.cpp"
#include "MidiPage.cpp"
#include "PedalsPage.cpp"
#include "CurvePage.cpp"

//==============================================================================
//==============================================================================
const juce::StringArray& GalleryEditor::pageNames()
{
    static const juce::StringArray names { "ST Shell", "Vintage", "Modern", "Gallery", "MIDI", "Pedals", "Curve" };
    return names;
}

GalleryEditor::GalleryEditor (GalleryProcessor& p) : EditorBase (p, designWidth, designHeight), proc (p)
{
    header.setProductName ("Gallery");
    header.setLogoColour (juce::Colours::white);
    for (int i = 0; i < pageNames().size(); ++i)
    {
        auto* t = tabs.add (new st::PillButton (pageNames()[i]));
        t->setClickingTogglesState (false);
        t->onClick = [this, i] { showPage (i); };
        getContent().addAndMakeVisible (t);
    }
    showPage (proc.uiState.getProperty ("page", 1));
    header.toFront (false);
    relayout();
}

GalleryEditor::~GalleryEditor() = default;

void GalleryEditor::showPage (int i)
{
    i = juce::jlimit (0, pageNames().size() - 1, i);
    proc.uiState.setProperty ("page", i, nullptr);
    auto& kit = shared->kit;
    page.reset();
    switch (i)
    {
        case 0: page = makeShellPage (proc); break;
        case 1: page = makeVintagePage (proc, kit); break;
        case 2: page = makeModernPage (proc, kit); break;
        case 3: page = makeGalleryPage (proc, kit); break;
        case 4: page = makeMidiPage (proc, kit); break;
        case 5: page = makePedalsPage (proc, kit); break;
        default: page = makeCurvePage (proc, kit); break;
    }
    for (int t = 0; t < tabs.size(); ++t) tabs[t]->setToggleState (t == i, juce::dontSendNotification);
    getContent().addAndMakeVisible (*page);
    page->setBounds (0, headerHeight + 40, designWidth, designHeight - headerHeight - 40);
}

void GalleryEditor::layout (juce::Rectangle<int> body)
{
    auto row = body.removeFromTop (40).withSizeKeepingCentre (tabs.size() * 104, 26);
    for (auto* t : tabs) t->setBounds (row.removeFromLeft (104).reduced (4, 0));
    page->setBounds (body);
}

void GalleryEditor::advance (double dt)
{
    static const std::array<juce::Colour, 5> tints { juce::Colour (0xff25b8ff), juce::Colour (0xffff8a1a), juce::Colour (0xffff2a18), juce::Colour (0xff2dff62), juce::Colour (0xff9a4bff) };
    live.dt = dt;
    live.tint = tints[(size_t) juce::jlimit (0, 4, juce::roundToInt (proc.apvts.getRawParameterValue ("colour")->load()))];
    live.glow = proc.apvts.getRawParameterValue ("glow")->load() * 0.0125f;     // 80% is the brightness it was rendered at
    const auto r = proc.rackMeter.read();
    for (size_t c = 0; c < 2; ++c)
    {
        const float now = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (r.peak[c], -100.0f) / 48.0f);
        live.peak[c] = juce::jmax (now, live.peak[c] - (float) dt * 0.55f);
        live.hold[c] = juce::jmax (live.peak[c], live.hold[c] - (float) dt * 0.12f);
        live.vuDb[c] = juce::Decibels::gainToDecibels (r.rms[c], -100.0f) + 18.0f;   // 0 VU = -18 dBFS
    }
    if (page != nullptr) page->advance (live);
}
