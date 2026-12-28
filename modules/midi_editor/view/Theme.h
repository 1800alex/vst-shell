#pragma once

namespace med
{

/** Everything about the look that is a colour or a number. For other shapes, derive from Look. */
struct Theme
{
    juce::String name { "Graphite" };

    // the note area
    juce::Colour rowLight { 0xff1d1f23 }, rowDark { 0xff17191c }, rowRoot { 0xff232a31 }, rowLine { 0xff121316 };
    juce::Colour lineStep { 0xff25282d }, lineBeat { 0xff30343a }, lineBar { 0xff4a505a }, outside { 0x90000000 };
    // notes: from the softest to the hardest
    juce::Colour noteSoft { 0xff2f6f9c }, noteHard { 0xff6fd0ff }, noteSelected { 0xffffc25a }, noteText { 0xff0b1015 };
    juce::Colour noteEdge { 0xff0c0e10 }, ghost { 0x30ffffff };
    // keys
    juce::Colour keyWhite { 0xffd6d8dc }, keyBlack { 0xff1b1d20 }, keyDown { 0xff4fb8ee }, keyText { 0xff4a4e55 }, keyLine { 0xff8d9198 };
    // around it
    juce::Colour ruler { 0xff16181b }, rulerText { 0xffa9afb8 }, loop { 0xff4fb8ee }, playhead { 0xffffffff }, cursor { 0xffffc25a };
    juce::Colour bar { 0xff141518 }, button { 0xff24272c }, buttonOn { 0xff2c5f7e }, text { 0xffdfe3e8 }, textDim { 0xff949aa3 };
    juce::Colour lane { 0xff141619 }, accent { 0xff4fb8ee };

    float noteRadius = 3.0f;                            // corners, in pixels
    float glow = 0.0f;                                  // 0..1: light around the notes
    float shine = 0.35f;                                // 0..1: gloss on notes and keys
    float depth = 0.5f;                                 // 0..1: shadows

    /** A stripe on notes with a tag: the first is for tag 1. A tag without a colour isn't shown. */
    std::vector<juce::Colour> tags;

    /** Fonts by size and weight. Empty: the system's sans serif. */
    std::function<juce::Font (float height, bool bold)> font;
    juce::Font makeFont (float height, bool bold = false) const;

    juce::Colour note (int velocity, bool selected) const;
    /** The same in another colour: notes, selection tools and buttons. */
    Theme withAccent (juce::Colour) const;

    juce::var toJson() const;
    /** What the JSON doesn't have stays as it is in `base`. */
    static Theme fromJson (const juce::var&, Theme base);

    static const std::vector<Theme>& presets();
    static Theme preset (const juce::String& name);     // the first if there is none of that name
};

/** Every colour with its name, for settings pages and files. */
const std::vector<std::pair<const char*, juce::Colour Theme::*>>& themeColours();
const std::vector<std::pair<const char*, float Theme::*>>& themeNumbers();

} // namespace med
