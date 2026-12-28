/*******************************************************************************
 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 rendered_ui
  vendor:             Alex
  version:            0.1.0
  name:               Rendered UI
  description:        Controls drawn from Blender renders, with lamps that can be tinted and dimmed at run time.
  dependencies:       juce_gui_basics
  minimumCppStandard: 20

 END_JUCE_MODULE_DECLARATION
*******************************************************************************/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

/** Nothing in here knows about st-shell or a plug-in: any JUCE 8 or 9 project can use the module with its asset folder.
    How the pictures are stored: docs/RENDERED_UI.md. */
namespace rui
{

/** Next to a lamp the unlit parts look darker, as they do to an eye. Keeps lit colours saturated.
    Equal to EYE in tools/blender/contact_sheet.py. */
inline constexpr float eyeAdaptation = 1.5f;

//==============================================================================
/** One picture strip of an item. `base` layers are colour with alpha, `light` layers are linear grey. */
struct Layer
{
    int width = 0, height = 0, frames = 0, cols = 1;
    float peak = 1.0f;                                  // light: the linear value stored as 255
    juce::Image sheet;                                  // base
    std::vector<juce::uint8> light;                     // light: cols * width pixels to a row
    std::vector<juce::Rectangle<int>> lit;              // light: per frame, the part that isn't black

    bool isLight() const noexcept { return ! light.empty(); }
    juce::Point<int> origin (int frame) const noexcept { return { (frame % cols) * width, (frame / cols) * height }; }
};

/** A rendered object: its strips and what the renderer wrote down about it. */
struct Item
{
    juce::String name, type;
    juce::var meta;
    float scale = 2.0f;                                 // sprite pixels per design pixel
    std::map<juce::String, Layer> layers;

    const Layer* layer (const juce::String& n) const { auto it = layers.find (n); return it == layers.end() ? nullptr : &it->second; }
    const Layer& base() const { return layers.at ("base"); }
    float number (const juce::Identifier& key, float fallback) const { return meta.hasProperty (key) ? (float) meta[key] : fallback; }
    /** Size it was designed for, in design pixels (shadow and glow margin included). */
    juce::Point<float> naturalSize() const { return { (float) base().width / scale, (float) base().height / scale }; }
};

/** Loads items on first use and keeps them. Share one between all controls (and all instances: put it into a
    juce::SharedResourcePointer). Message thread only. */
class Kit
{
public:
    /** Gives the bytes of a file ("knob_brass.json"); an empty block when there is none. */
    using Source = std::function<juce::MemoryBlock (const juce::String& fileName)>;

    static Source folder (const juce::File&);
    /** Where st_add_rendered_kit() (cmake/RenderedKit.cmake) put the pictures: Contents/Resources/kit in the bundle this code
        runs in, or a folder "kit" next to the program. The environment variable RENDERED_KIT_DIR comes first, for trying out
        new renders. An invalid File if there is none: everything then draws its magenta "missing" box. */
    static juce::File findFolder();
    static juce::File findFolder (const juce::File& executable);

    explicit Kit (Source s) : source (std::move (s)) {}

    /** nullptr when the item doesn't exist or is broken: controls then draw a plain placeholder. */
    std::shared_ptr<const Item> get (const juce::String& name);
    /** Forgets everything, so changed files are read again (new renders while the plug-in is open). */
    void clear() { items.clear(); }

private:
    Source source;
    std::map<juce::String, std::shared_ptr<const Item>> items;
};

//==============================================================================
/** Puts base pictures and any number of lamps together. Light is summed in linear light, like the real thing. */
class Canvas
{
public:
    Canvas (int width, int height);

    void drawBase (const Layer&, int frame, juce::Point<int> at = {});
    void addLight (const Layer&, int frame, juce::Colour tint, float gain, juce::Point<int> at = {});

    /** The finished picture. Where nothing opaque lies under a glow, a pixel's alpha is its brightest channel: drawn
        normally that is a "screen" blend, so the glow lights up whatever is behind the control and can't overflow.
        (Colour without alpha would be a true "add", but JUCE 9 lets such pixels wrap round.) */
    juce::Image resolve (float adaptation = eyeAdaptation) const;

private:
    int w, h;
    juce::Image base;
    std::vector<float> glow;        // r g b, linear
    std::vector<float> amount;      // untinted light, for the adaptation
    juce::Rectangle<int> touched;
};

/** Averages a picture down (JUCE's own scaling skips pixels below half size, which makes metal glitter). */
juce::Image shrink (const juce::Image&, int width, int height);

/** Stretches the middle and keeps the corners. `border` is in source pixels, `cornerScale` maps them to the target. */
juce::Image nineSlice (const juce::Image&, int width, int height, juce::BorderSize<int> border, float cornerScale);

/** A picture kept at exactly the size of the screen's pixels, made anew when its key or size changes. */
class CachedPicture
{
public:
    void draw (juce::Graphics&, juce::Rectangle<float> area, const juce::String& key, const std::function<juce::Image()>& make);
    /** The same for pictures that are made to measure: `make` gets the size in physical pixels. */
    void drawSized (juce::Graphics&, juce::Rectangle<float> area, const juce::String& key, const std::function<juce::Image (int, int)>& make);
    void clear() { image = {}; }

private:
    juce::Image image;
    juce::String key;
    int w = 0, h = 0;
};

/** The largest rectangle with the item's proportions in the middle of `area`. */
juce::Rectangle<float> fit (const Item&, juce::Rectangle<float> area);

//==============================================================================
/** A slider with a rendered knob: attach it to parameters like any juce::Slider. */
class Knob : public juce::Slider
{
public:
    Knob (Kit&, const juce::String& item);

    void setItem (const juce::String&);
    void setTint (juce::Colour c) { tint = c; repaint(); }
    /** Brightness of its lamp or ring, 0..1 and beyond. */
    void setGlow (float g) { glow = g; repaint(); }

    void paint (juce::Graphics&) override;
    static int frameFor (double proportion, int frames) noexcept;

private:
    Kit& kit;
    std::shared_ptr<const Item> item;
    juce::Colour tint { 0xff35c8ff };
    float glow = 1.0f;
    CachedPicture picture;
};

/** Push buttons and switches. Buttons (item type "button") move while pressed, switches with their toggle state. */
class Button : public juce::Button
{
public:
    Button (Kit&, const juce::String& item, const juce::String& name = {});

    void setItem (const juce::String&);
    void setTint (juce::Colour c) { tint = c; repaint(); }
    void setGlow (float g) { glow = g; repaint(); }
    /** Moves lamps and levers towards their state. Call it once per display frame. */
    void advance (double dt);

    void paintButton (juce::Graphics&, bool, bool down) override;

private:
    Kit& kit;
    std::shared_ptr<const Item> item;
    juce::Colour tint { 0xffff5a1f };
    float glow = 1.0f, lamp = 0.0f, lever = 0.0f;
    CachedPicture picture;
};

/** A vertical fader: rendered cap on a rendered slot. */
class Fader : public juce::Slider
{
public:
    explicit Fader (Kit&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Kit& kit;
    CachedPicture slot, cap;
    float capHeight = 0.0f;
};

/** A lamp. */
class Led : public juce::Component
{
public:
    Led (Kit&, const juce::String& item = "led_round");
    void setTint (juce::Colour c) { tint = c; repaint(); }
    void setLevel (float);
    void paint (juce::Graphics&) override;

private:
    Kit& kit;
    juce::String itemName;
    juce::Colour tint { 0xffff3b1f };
    float level = 0.0f;
    CachedPicture picture;
};

/** The 20-segment bar: level and held peak from 0 to 1. */
class BarMeter : public juce::Component
{
public:
    explicit BarMeter (Kit&);
    void setLevel (float level, float peak);
    /** Colour of a segment by its position (0..1). Default: green, amber, red. */
    std::function<juce::Colour (float)> colourAt;
    void paint (juce::Graphics&) override;

private:
    Kit& kit;
    int level8 = 0, peakSegment = -1;                   // level in eighths of a segment
    CachedPicture picture;
};

/** A row of 7-segment digits or nixie tubes. Without a background of its own (put segments on a GlassDisplay). */
class Digits : public juce::Component
{
public:
    Digits (Kit&, const juce::String& item, int count);
    /** Right-aligned. Segments show digits, a few letters, '-' and '.', nixies only digits. */
    void setText (const juce::String&);
    void setTint (juce::Colour c) { tint = c; repaint(); }
    void setGlow (float g) { glow = g; repaint(); }
    void paint (juce::Graphics&) override;

    /** Bits a..g and the point (bit 7). Unknown characters are dark. */
    static int segmentsFor (juce::juce_wchar) noexcept;
    /** One entry per place, points merged into the digit before them. */
    static std::vector<int> layoutSegments (const juce::String&, int count);

private:
    Kit& kit;
    juce::String itemName, text;
    const int count;
    juce::Colour tint { 0xffff2a12 };
    float glow = 1.0f;
    CachedPicture picture;
};

/** A window with a bezel and a pane of glass. Children live behind the glass; any size and shape. */
class GlassDisplay : public juce::Component
{
public:
    explicit GlassDisplay (Kit&, const juce::String& item = "display_wide");
    /** The clear part, in local coordinates: put children there. */
    juce::Rectangle<int> getWindow() const;
    /** Colour of the lit background, black for a dark display. */
    void setBacklight (juce::Colour c) { backlight = c; repaint(); }
    void setReflection (float r) { reflection = r; repaint(); }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;

private:
    juce::BorderSize<int> spriteBorder (const Item&) const;
    Kit& kit;
    juce::String itemName;
    juce::Colour backlight { 0xff000000 };
    float reflection = 1.0f;
    CachedPicture frame, glass;
};

/** A VU meter with a real needle. Feed it dB relative to 0 VU, it does the 300 ms ballistics. */
class VuMeter : public juce::Component
{
public:
    explicit VuMeter (Kit&);
    void setLamp (juce::Colour c, float brightness) { tint = c; glow = brightness; repaint(); }
    void setLevel (float db) { target = positionFor (db); }
    void advance (double dt);
    void paint (juce::Graphics&) override;

    /** Needle travel 0..1 for a level: linear in voltage, as on the printed scale. */
    static float positionFor (float db) noexcept;
    float getPosition() const noexcept { return position; }

private:
    Kit& kit;
    juce::Colour tint { 0xffffb458 };
    float glow = 1.0f, target = 0.0f, position = 0.0f, speed = 0.0f;
    int shownFrame = -1;
    CachedPicture face, needle, glass;
};

/** A sheet of material with optional screws in the corners. */
class Panel : public juce::Component
{
public:
    Panel (Kit&, const juce::String& item = "panel_black");
    void setItem (const juce::String& n) { itemName = n; repaint(); }
    void setScrews (bool b) { screws = b; repaint(); }
    void paint (juce::Graphics&) override;

private:
    Kit& kit;
    juce::String itemName;
    bool screws = true;
    CachedPicture sheet;
    std::array<CachedPicture, 4> corner;
};

/** Any item that only has to be there (a jack, a screw). */
class Ornament : public juce::Component
{
public:
    Ornament (Kit& k, juce::String n) : kit (k), itemName (std::move (n)) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;

private:
    Kit& kit;
    juce::String itemName;
    CachedPicture picture;
};

} // namespace rui
