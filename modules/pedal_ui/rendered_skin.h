#pragma once
#include "pedal_ui.h"
#include <rendered_ui/rendered_ui.h>

/** Pedals from the pictures of rendered_ui. Include it where st::pedal_ui and st::rendered_ui are both linked; the kit needs the items
    that the finish names. The kit has to outlive the skin. */
namespace ped
{

/** What a rendered pedal is made of: names of items. */
struct Finish
{
    juce::String name, panel, knob, lamp, small;
    juce::String foot = "footswitch", slide = "switch_toggle", number = "button_square";
    bool painted = false;                               // the panel takes the pedal's colour, else it keeps its own
    bool darkInk = false;                               // for bright metal: dark words with a light lower edge

    static Finish vintage() { return { .name = "Vintage", .panel = "panel_silver", .knob = "knob_brass", .lamp = "led_jewel", .small = "switch_toggle", .darkInk = true }; }
    static Finish modern()  { return { .name = "Modern", .panel = "panel_black", .knob = "knob_halo", .lamp = "led_round", .small = "button_square" }; }
    /** Powder-coated boxes, each in its colour. */
    static Finish powder()  { return { .name = "Powder", .panel = "panel_powder", .knob = "knob_fluted", .lamp = "led_jewel", .small = "switch_toggle", .painted = true }; }
};

class RenderedSkin : public Skin
{
public:
    RenderedSkin (rui::Kit& k, Finish f) : kit (k), finish (std::move (f)) {}

    juce::String name() const override { return finish.name; }
    float corner() const override { return 16.0f; }
    juce::Colour menuFill (const Pedal& p) const override { return finish.darkInk ? juce::Colour (0xffc9cbce) : finish.painted ? p.bottom : juce::Colour (0xff17181b); }

    Palette onPedal (const Palette& p) const override
    {
        auto q = p;
        if (finish.painted) { q.accent = p.text; q.dim = p.text.withAlpha (0.5f); }
        if (! finish.darkInk) return q;
        q.text = juce::Colour (0xff1a1b1e);
        q.dim = juce::Colour (0xff62656a);
        q.accent = juce::Colour (0xff3a3c40);
        q.switchOff = juce::Colour (0xff9a9da2);
        return q;
    }

    void body (juce::Graphics& g, const Pedal& p, const Palette&) override
    {
        juce::DropShadow (juce::Colour (0xaa000000), 20, { 0, 6 }).drawForRectangle (g, p.box.toNearestInt());
        slot ("body", p.box).drawSized (g, p.box, p.top.toString(), [&] (int w, int h) { return makeBody (w, h, (float) w / p.box.getWidth(), p.top); });
    }

    void knob (juce::Graphics& g, juce::Rectangle<float> area, float position, float, float, const Palette& p) override
    {
        const auto item = kit.get (finish.knob);
        if (item == nullptr) return missing (g, area);
        // the picture has room for its shadow around it: let the knob fill the square it is given, as the other skins' do
        const float radius = item->number ("radius", 0.4f), grow = item->number ("ring", 0.0f) > 0.0f ? 0.36f : 0.42f;
        const auto to = rui::fit (*item, area.withSizeKeepingCentre (area.getWidth() * juce::jmax (1.0f, grow / radius), area.getHeight() * juce::jmax (1.0f, grow / radius)));
        const int frame = rui::Knob::frameFor (position, item->base().frames);
        const auto* light = item->layer ("light");
        const int lit = light != nullptr ? rui::Knob::frameFor (position, light->frames) : 0;
        slot ("knob", { (float) frame, (float) lit, area.getWidth(), 0 }).draw (g, to, p.accent.toString(), [&]
        {
            rui::Canvas c (item->base().width, item->base().height);
            c.drawBase (item->base(), frame);
            if (light != nullptr) c.addLight (*light, lit, p.accent, 1.0f);
            return c.resolve();
        });
    }

    void toggle (juce::Graphics& g, juce::Rectangle<float> area, Style style, bool on, bool down, const juce::String& words, const Palette& p) override
    {
        if (style == Style::small && finish.small == "switch_toggle") area = area.withSizeKeepingCentre (area.getWidth(), area.getHeight() * 1.25f);     // (tall and thin)
        picture (g, area, style == Style::foot ? finish.foot : style == Style::slide ? finish.slide : style == Style::number ? finish.number : finish.small, on, down, p.accent);
        if (style == Style::number) Skin::text (g, words, area.getCentreX(), area.getCentreY(), 15, juce::Colours::white, 0.0f);
    }

    void lamp (juce::Graphics& g, float x, float y, bool lit, juce::Colour colour, const Palette&) override
    {
        const auto item = kit.get (finish.lamp);
        const float across = 24.0f / (item != nullptr ? item->number ("radius", 0.25f) * 2.0f : 0.5f);
        picture (g, juce::Rectangle<float> (across, across).withCentre ({ x, y }), finish.lamp, lit, false, colour);
    }

    void text (juce::Graphics& g, const juce::String& s, float x, float y, float size, juce::Colour c, float spacing) override
    {
        if (finish.darkInk && c.getPerceivedBrightness() < 0.5f) Skin::text (g, s, x, y + 1, size, juce::Colours::white.withAlpha (0.45f), spacing);
        Skin::text (g, s, x, y, size, c, spacing);
    }

    void window (juce::Graphics& g, juce::Rectangle<float> r, const Palette& p) override
    {
        if (! finish.darkInk) return Skin::window (g, r, p);
        g.setColour (juce::Colour (0xffe9e6dc));            // a paper scale, let into the metal
        g.fillRoundedRectangle (r, 6);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::black.withAlpha (0.28f), r.getY(), juce::Colours::transparentBlack, r.getY() + 10));
        g.fillRoundedRectangle (r, 6);
        g.setColour (juce::Colour (0xff3a3c40));
        g.drawRoundedRectangle (r, 6, 1.6f);
    }

protected:
    void meterBar (juce::Graphics& g, juce::Rectangle<float> track, float y, float zero, const Palette& p) override
    {
        g.setColour (juce::Colour (0xff0b0c0e));
        g.fillRoundedRectangle (track.expanded (2), 4);
        for (float top = track.getBottom() - 6; top >= track.getY(); top -= 7)
        {
            const bool lit = top + 6 > y;
            const auto colour = top < zero ? juce::Colour (0xffff3a20) : p.lamp.interpolatedWith (juce::Colours::white, 0.25f);
            g.setColour (lit ? colour : colour.withAlpha (0.14f));
            g.fillRoundedRectangle (track.getX(), top, track.getWidth(), 5, 1.2f);
        }
    }

private:
    /** One kept picture for each thing in each place and state; a fader ride on many knobs must not keep them all for ever. */
    rui::CachedPicture& slot (const char* what, juce::Rectangle<float> where)
    {
        if (pictures.size() > 300) pictures.clear();
        return pictures[juce::String (what) + "|" + where.toString()];
    }

    void picture (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& name, bool on, bool down, juce::Colour tint)
    {
        const auto item = kit.get (name);
        if (item == nullptr) return missing (g, area);
        const int last = item->base().frames - 1, frame = item->type == "switch" ? (on ? last : 0) : down ? last : 0;
        slot (name.toRawUTF8(), { (float) frame, on ? 1.0f : 0.0f, area.getWidth(), area.getHeight() }).draw (g, rui::fit (*item, area), tint.toString(), [&]
        {
            rui::Canvas c (item->base().width, item->base().height);
            c.drawBase (item->base(), frame);
            if (const auto* light = item->layer ("light"); light != nullptr && on) c.addLight (*light, juce::jmin (frame, light->frames - 1), tint, 1.0f);
            return c.resolve();
        });
    }

    /** The sheet cut to a box with round corners, its upper edge in the light. */
    juce::Image makeBody (int w, int h, float scale, juce::Colour paint)
    {
        juce::Image out (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        juce::Graphics g (out);
        const auto item = kit.get (finish.panel);
        const auto box = out.getBounds().toFloat();
        if (item == nullptr) { missing (g, box); return out; }
        const auto& sheet = item->base();
        auto material = sheet.sheet.getClippedImage ({ 0, 0, sheet.width, sheet.height }).createCopy();
        if (finish.painted) tintSheet (material, paint);
        const float cover = juce::jmax (scale / item->scale, box.getWidth() / (float) sheet.width, box.getHeight() / (float) sheet.height);
        const float r = corner() * scale;
        g.setFillType (juce::FillType (material, juce::AffineTransform::scale (cover)));
        g.fillRoundedRectangle (box, r);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.10f), 0, juce::Colours::black.withAlpha (finish.darkInk ? 0.12f : 0.28f), box.getBottom()));
        g.fillRoundedRectangle (box, r);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.55f), 0, juce::Colours::black.withAlpha (0.5f), box.getBottom()));
        g.drawRoundedRectangle (box.reduced (1.2f * scale), r - 1.2f * scale, 1.6f * scale);
        return out;
    }

    /** Keeps the grain of the sheet and gives it a colour. */
    static void tintSheet (juce::Image& im, juce::Colour paint)
    {
        juce::Image::BitmapData d (im, juce::Image::BitmapData::readWrite);
        double sum = 0;
        for (int y = 0; y < d.height; y += 4) for (int x = 0; x < d.width; x += 4) sum += d.getPixelColour (x, y).getPerceivedBrightness();
        const float mean = juce::jmax (0.02f, (float) (sum / (((d.height + 3) / 4) * ((d.width + 3) / 4))));
        for (int y = 0; y < d.height; ++y)
            for (int x = 0; x < d.width; ++x)
            {
                const float v = juce::jlimit (0.5f, 1.8f, d.getPixelColour (x, y).getPerceivedBrightness() / mean);
                d.setPixelColour (x, y, juce::Colour::fromFloatRGBA (juce::jmin (1.0f, paint.getFloatRed() * v), juce::jmin (1.0f, paint.getFloatGreen() * v), juce::jmin (1.0f, paint.getFloatBlue() * v), 1.0f));
            }
    }

    static void missing (juce::Graphics& g, juce::Rectangle<float> r) { g.setColour (juce::Colours::magenta.withAlpha (0.6f)); g.drawRect (r); }

    rui::Kit& kit;
    const Finish finish;
    std::map<juce::String, rui::CachedPicture> pictures;
};

} // namespace ped
