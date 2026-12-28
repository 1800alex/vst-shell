/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 pedal_ui
  vendor:             Alex
  version:            0.1.0
  name:               Pedal UI
  description:        A pedal board as a plug-in window: pedals that can be put into another order, knobs, footswitches, lamps and level meters.
  dependencies:       juce_gui_basics, juce_audio_processors
  minimumCppStandard: 20

 END_JUCE_MODULE_DECLARATION
*******************************************************************************/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "ChainOrder.h"
#include "LevelMeter.h"

#include <functional>
#include <memory>
#include <utility>
#include <vector>

/** How to use it: docs/PEDAL_UI.md. Nothing from st_shell. LevelMeter.h and ChainOrder.h need no JUCE:
    a processor and its tests can include them alone. */
namespace ped
{

struct Palette
{
    juce::Colour text { 0xfff3ead8 }, dim { 0xff8b9a93 }, accent { 0xffd98e5b }, lamp { 0xff2f6bff };
    juce::Colour pointer { 0xff17323a };                // the line on a knob
    juce::Colour switchOff { 0xff3b4a5c };              // the track of a small switch that is off
    juce::Colour background { 0xff101619 };
};

//==============================================================================
/** The parts in the Classic style, for windows that don't use Board. */
namespace paint
{
void body (juce::Graphics&, juce::Rectangle<float>, juce::Colour top, juce::Colour bottom, juce::Colour face, juce::Colour rim);
/** One bold line, centred on a point. */
void text (juce::Graphics&, const juce::String&, float centreX, float centreY, float size, juce::Colour, float spacing = 0.06f);
void lamp (juce::Graphics&, float x, float y, bool lit, juce::Colour);
void footswitch (juce::Graphics&, juce::Rectangle<float>, bool down);
/** IN and OUT from -48 to +6 dBFS with a clip lamp over each, on a small pedal of their own. */
void meters (juce::Graphics&, juce::Rectangle<float>, const Display&, Clips, const Palette&);
/** Where the clip lamps are in it. */
juce::Rectangle<float> clipLamps (juce::Rectangle<float> meters);
}

inline constexpr int meterWidth = 100;

//==============================================================================
/** The kinds of toggle button. */
enum class Style
{
    foot,                                               // the big metal one
    small,                                              // a track with a knob that lies right when on
    slide,                                              // two positions, up is on
    number                                              // a square with its button text, filled when on
};
void setStyle (juce::Button&, Style);

struct Pedal
{
    juce::String name;
    juce::Rectangle<float> box;
    juce::Colour top, bottom, face;
};

//==============================================================================
/** How everything on a pedal is drawn. A board has one, and can change it at any time: positions and behaviour are the board's.
    Flat and Classic are here, the pictures of rendered_ui in rendered_skin.h, ST Shell's look in modules/st_pedal_skin.
    For one of your own, derive from the nearest and override what differs. */
class Skin
{
public:
    virtual ~Skin() = default;
    virtual juce::String name() const = 0;

    /** The colours for what lies on a pedal: ink that can be read on its body. The strip and the background keep the board's. */
    virtual Palette onPedal (const Palette& p) const { return p; }
    virtual float corner() const { return 20.0f; }
    virtual juce::Colour menuFill (const Pedal& p) const { return p.face; }

    virtual void body (juce::Graphics&, const Pedal&, const Palette&) = 0;
    /** `position` is 0..1, between the angles `from` and `to`. */
    virtual void knob (juce::Graphics&, juce::Rectangle<float>, float position, float from, float to, const Palette&) = 0;
    virtual void toggle (juce::Graphics&, juce::Rectangle<float>, Style, bool on, bool down, const juce::String& words, const Palette&) = 0;
    virtual void lamp (juce::Graphics&, float x, float y, bool lit, juce::Colour, const Palette&) = 0;
    virtual void text (juce::Graphics&, const juce::String&, float centreX, float centreY, float size, juce::Colour, float spacing);
    /** A small screen for a drawing, which is then made in the palette's accent and dim. */
    virtual void window (juce::Graphics&, juce::Rectangle<float>, const Palette&);
    /** IN and OUT with clip lamps, where paint::clipLamps() says. */
    virtual void meters (juce::Graphics&, juce::Rectangle<float>, const Display&, Clips, const Palette&);

    /** The typeface. Unset: the system's bold sans serif. */
    std::function<juce::Font (float size, float spacing)> font;

protected:
    juce::Font makeFont (float size, float spacing) const;
    /** The slot of a meter, filled up to `y`, with a mark at 0 dB. */
    virtual void meterBar (juce::Graphics&, juce::Rectangle<float> track, float y, float zero, const Palette&);
};

/** The pedals' own: one colour each, no shadows, no shine, cream ink. */
class Flat : public Skin
{
public:
    juce::String name() const override { return "Flat"; }
    Palette onPedal (const Palette&) const override;
    float corner() const override { return 14.0f; }
    juce::Colour menuFill (const Pedal&) const override;
    void body (juce::Graphics&, const Pedal&, const Palette&) override;
    void knob (juce::Graphics&, juce::Rectangle<float>, float, float, float, const Palette&) override;
    void toggle (juce::Graphics&, juce::Rectangle<float>, Style, bool, bool, const juce::String&, const Palette&) override;
    void lamp (juce::Graphics&, float, float, bool, juce::Colour, const Palette&) override;

    static juce::Colour colourOf (const Pedal&);
};

/** Painted metal: shaded bodies with a rim, cream knobs in a ring of ticks, glowing lamps. The functions of paint::. */
class Classic : public Skin
{
public:
    juce::String name() const override { return "Classic"; }
    void body (juce::Graphics&, const Pedal&, const Palette&) override;
    void knob (juce::Graphics&, juce::Rectangle<float>, float, float, float, const Palette&) override;
    void toggle (juce::Graphics&, juce::Rectangle<float>, Style, bool, bool, const juce::String&, const Palette&) override;
    void lamp (juce::Graphics&, float, float, bool, juce::Colour, const Palette&) override;
    void meters (juce::Graphics&, juce::Rectangle<float>, const Display&, Clips, const Palette&) override;
};

/** Lets a skin draw JUCE's sliders and toggle buttons. */
class Look : public juce::LookAndFeel_V4
{
public:
    Palette palette;
    std::shared_ptr<Skin> skin = std::make_shared<Classic>();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
};

//==============================================================================
/** The words under a knob, measured from its lower edge. */
struct Captions
{
    float labelY = 10, labelSize = 13, labelSpacing = 0.03f, valueY = 28, valueSize = 14;
    bool values = true;
};

struct BoardOptions
{
    Palette palette;
    int width = 600, height = 620;                      // without the strip
    std::vector<Pedal> pedals;                          // next to each other, with the same gap between any two
    juce::Rectangle<float> meter;                       // paint::meters(); empty: none
    juce::String orderParameter;                        // a choice made of chain::names(); empty: the pedals stay where they are
    int knobSize = 92;
    int framesPerSecond = 15;
    Captions captions;
    std::shared_ptr<Skin> skin;                         // empty: Flat
};

/** A control whose right clicks can be taken. JUCE's buttons would be pressed by them, and its sliders turned. */
template <typename Control> struct RightClickable : Control
{
    using Control::Control;
    std::function<bool()> rightClick;                   // true: taken
    void mouseDown (const juce::MouseEvent& e) override { taken = e.mods.isPopupMenu() && rightClick && rightClick(); if (! taken) Control::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! taken) Control::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (! std::exchange (taken, false)) Control::mouseUp (e); }

private:
    bool taken = false;
};

/** One or more pedals next to each other: Board and BoardPanel, below. Derive from one of them, add the controls in the constructor
    and draw what is special in paintPedal(). All positions are those of the pedals as built and without the order strip: the board
    moves what lies on a pedal along with it. */
template <typename Window>
class BasicBoard : public Window,
                   private juce::Timer
{
public:
    using State = juce::AudioProcessorValueTreeState;
    using Options = BoardOptions;
    using Board = BasicBoard;                           // so that a class derived from either can name its base in the usual way
    using BoardPanel = BasicBoard;

    static constexpr int stripHeight = 36;

    BasicBoard (juce::AudioProcessor&, State&, LevelMeter&, BoardOptions);
    ~BasicBoard() override;

    using Window::addAndMakeVisible, Window::repaint, Window::setLookAndFeel, Window::setMouseCursor, Window::setSize;

    /** Another look, at once. Null: Flat. */
    void setSkin (std::shared_ptr<Skin>);
    Skin& getSkin() const { return *look.skin; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

protected:
    // the skin's, for paintPedal() and paintBoard()
    void lamp (juce::Graphics& g, float x, float y, bool lit) { look.skin->lamp (g, x, y, lit, palette.lamp, palette); }
    void window (juce::Graphics& g, juce::Rectangle<float> r) { look.skin->window (g, r, palette); }
    void text (juce::Graphics& g, const juce::String& s, float centreX, float centreY, float size, juce::Colour c, float spacing = 0.06f) { look.skin->text (g, s, centreX, centreY, size, c, spacing); }

    // the controls, by the middle of each
    juce::Slider& knob (const juce::String& id, const juce::String& label, int x, int y);
    juce::ToggleButton& button (const juce::String& id, const juce::String& title, int x, int y, int size, Style = Style::foot);
    /** A footswitch that only calls you, already when it goes down (tap tempo). */
    juce::ToggleButton& push (const juce::String& title, int x, int y, int size, std::function<void()>);
    juce::ComboBox& choice (const juce::String& id, const juce::String& title, juce::Rectangle<int>);
    /** Any other component, to be moved with the pedal it lies on. The board doesn't own it. */
    void place (juce::Component&, juce::Rectangle<int>);

    /** On the pedal's body and under its captions. The Graphics is where the pedal is: draw at the positions as built. */
    virtual void paintPedal (juce::Graphics&, int pedal) = 0;
    /** On the background, before the pedals, in window coordinates. */
    virtual void paintBoard (juce::Graphics&) {}
    /** Under a knob. */
    virtual juce::String valueText (const juce::String& id) const;
    /** False dims the words under a knob that does nothing at the moment. */
    virtual bool isLit (const juce::String& id) const { juce::ignoreUnused (id); return true; }

    /** A right click on a knob, switch or menu. True: it is yours (a menu, MIDI Learn), and the control ignores it. */
    virtual bool rightClick (const juce::String& id, juce::Component&) { juce::ignoreUnused (id); return false; }

    float value (const juce::String& id) const { return state.getRawParameterValue (id)->load(); }
    bool on (const juce::String& id) const { return value (id) > 0.5f; }
    /** With a gesture around it, as for a click. */
    void set (const juce::String& id, float plainValue);

    const BoardOptions options;
    const Palette& palette;                             // in paintPedal() the skin's onPedal(), else the board's

private:
    struct Knob
    {
        juce::String id, label;
        int x, y, pedal;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<State::SliderAttachment> attachment;
    };
    struct Switch { std::unique_ptr<juce::ToggleButton> button; std::unique_ptr<State::ButtonAttachment> attachment; };
    struct Menu { std::unique_ptr<juce::ComboBox> box; std::unique_ptr<State::ComboBoxAttachment> attachment; int pedal; };
    struct Placed { juce::Component* component; juce::Rectangle<int> bounds; int pedal; };

    void timerCallback() override;
    int count() const { return (int) options.pedals.size(); }
    bool canMove() const { return options.orderParameter.isNotEmpty(); }
    int top() const { return canMove() ? stripHeight : 0; }
    int order() const { return canMove() ? (int) value (options.orderParameter) : 0; }
    void setOrder (int);
    std::vector<float> lefts() const;
    float shift (int pedal) const { return lefts()[(size_t) pedal] - options.pedals[(size_t) pedal].box.getX(); }
    int pedalAsBuilt (juce::Point<int>) const;
    int pedalAt (juce::Point<float>) const;
    juce::Rectangle<int> now (const Placed&) const;
    void paintStrip (juce::Graphics&);
    void colourMenus();
    void paintCaptions (juce::Graphics&, int pedal);

    State& state;
    LevelMeter& levels;
    Display shown;
    Look look;
    Palette current;
    std::vector<float> widths;
    float gap = 0;
    std::vector<Knob> knobs;
    std::vector<Switch> switches;
    std::vector<Menu> menus;
    std::vector<Placed> placed;
    std::vector<std::unique_ptr<juce::Button>> arrows;  // earlier, later for each pedal
    std::unique_ptr<juce::Button> clearClips;
    int laidOut = -1, dragged = -1, dropSlot = -1;      // dropSlot >= 0 while dragging

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BasicBoard)
};

/** For BoardPanel: a plain component. */
struct PanelWindow : juce::Component
{
    explicit PanelWindow (juce::AudioProcessor&) {}
};

extern template class BasicBoard<juce::AudioProcessorEditor>;
extern template class BasicBoard<PanelWindow>;

/** The whole window of a plug-in. */
using Board = BasicBoard<juce::AudioProcessorEditor>;
/** The same as a part of another window: a tab, a page. */
using BoardPanel = BasicBoard<PanelWindow>;

} // namespace ped
