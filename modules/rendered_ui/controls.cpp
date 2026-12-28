namespace rui
{

namespace
{
    void drawMissing (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& name)
    {
        g.setColour (juce::Colours::magenta.withAlpha (0.6f));
        g.drawRect (r);
        g.drawFittedText (name + " missing", r, juce::Justification::centred, 2);
    }

    juce::String keyOf (std::initializer_list<juce::var> parts)
    {
        juce::String k;
        for (const auto& p : parts) k << p.toString() << '|';
        return k;
    }

    /** Glow in steps that can't be told apart, so a slowly moving value doesn't make a new picture for nothing. */
    int steps (float v) { return juce::roundToInt (v * 128.0f); }

    juce::Image single (const Layer& layer, int frame, float gain = 1.0f)
    {
        Canvas c (layer.width, layer.height);
        if (layer.isLight()) c.addLight (layer, frame, juce::Colours::white, gain);
        else                 c.drawBase (layer, frame);
        return c.resolve (0.0f);
    }
}

//==============================================================================
Knob::Knob (Kit& k, const juce::String& name) : juce::Slider (RotaryHorizontalVerticalDrag, NoTextBox), kit (k)
{
    setItem (name);
}

void Knob::setItem (const juce::String& name)
{
    item = kit.get (name);
    picture.clear();
    repaint();
}

int Knob::frameFor (double proportion, int frames) noexcept
{
    return juce::jlimit (0, frames - 1, juce::roundToInt (proportion * (frames - 1)));
}

void Knob::paint (juce::Graphics& g)
{
    if (item == nullptr) return drawMissing (g, getLocalBounds(), getName());
    const double p = valueToProportionOfLength (getValue());
    const int frame = frameFor (p, item->base().frames);
    const auto* light = item->layer ("light");
    const bool ring = item->number ("ring", 0.0f) > 0.0f;
    const float brightness = isEnabled() ? glow : 0.0f;
    // the ring has a frame per number of lit lamps; between two of them the next lamp fades in
    const float lamps = light != nullptr && ring ? (float) p * (float) (light->frames - 1) : 0.0f;

    picture.draw (g, fit (*item, getLocalBounds().toFloat()),
                  keyOf ({ item->name, frame, juce::roundToInt (lamps * 16.0f), steps (brightness), (int) tint.getARGB() }), [&]
    {
        Canvas c (item->base().width, item->base().height);
        c.drawBase (item->base(), frame);
        if (light != nullptr && ring)
        {
            const int whole = (int) lamps;
            const float part = lamps - (float) whole;
            c.addLight (*light, whole, tint, brightness * (1.0f - part));
            if (part > 0.0f) c.addLight (*light, whole + 1, tint, brightness * part);
        }
        else if (light != nullptr)
            c.addLight (*light, frameFor (p, light->frames), tint, brightness);
        return c.resolve();
    });
}

//==============================================================================
Button::Button (Kit& k, const juce::String& name, const juce::String& title) : juce::Button (title), kit (k)
{
    setClickingTogglesState (true);
    setItem (name);
}

void Button::setItem (const juce::String& name)
{
    item = kit.get (name);
    picture.clear();
    repaint();
}

void Button::advance (double dt)
{
    const float goal = getToggleState() ? 1.0f : 0.0f;
    const auto approach = [goal, dt] (float& v, float speed)
    {
        if (juce::approximatelyEqual (v, goal)) return false;
        v += (goal - v) * (1.0f - std::exp (-speed * (float) dt));
        if (std::abs (goal - v) < 0.004f) v = goal;
        return true;
    };
    const bool a = approach (lamp, 28.0f), b = approach (lever, 45.0f);
    if (a || b) repaint();
}

void Button::paintButton (juce::Graphics& g, bool, bool down)
{
    if (item == nullptr) return drawMissing (g, getLocalBounds(), getName());
    const int frames = item->base().frames;
    const int frame = item->type == "switch" ? Knob::frameFor (lever, frames) : down ? frames - 1 : 0;
    const float brightness = lamp * glow;
    picture.draw (g, fit (*item, getLocalBounds().toFloat()), keyOf ({ item->name, frame, steps (brightness), (int) tint.getARGB() }), [&]
    {
        Canvas c (item->base().width, item->base().height);
        c.drawBase (item->base(), frame);
        if (const auto* light = item->layer ("light")) c.addLight (*light, frame, tint, brightness);
        return c.resolve();
    });
}

//==============================================================================
Fader::Fader (Kit& k) : juce::Slider (LinearVertical, NoTextBox), kit (k)
{
    setSliderSnapsToMousePosition (false);
}

void Fader::resized()
{
    juce::Slider::resized();
    if (auto item = kit.get ("fader_cap"))
        capHeight = juce::jmin ((float) getHeight() * 0.42f, (float) getWidth() * item->naturalSize().y / item->naturalSize().x);
}

void Fader::paint (juce::Graphics& g)
{
    const auto capItem = kit.get ("fader_cap"), slotItem = kit.get ("fader_slot");
    if (capItem == nullptr || slotItem == nullptr) return drawMissing (g, getLocalBounds(), "fader");
    const auto area = getLocalBounds().toFloat();
    const float capWidth = capHeight * capItem->naturalSize().x / capItem->naturalSize().y;
    const auto& s = slotItem->base();
    const float slotWidth = capWidth * slotItem->naturalSize().x / capItem->naturalSize().x;
    slot.drawSized (g, area.withSizeKeepingCentre (slotWidth, area.getHeight()), "slot", [&s] (int w, int h)
    {
        return nineSlice (single (s, 0), w, h, juce::BorderSize<int> (s.width, 0, s.width, 0), (float) w / (float) s.width);
    });
    const float travel = area.getHeight() - capHeight;
    const float y = area.getY() + travel * (1.0f - (float) valueToProportionOfLength (getValue()));
    cap.draw (g, { area.getCentreX() - capWidth / 2, y, capWidth, capHeight }, "cap", [&] { return single (capItem->base(), 0); });
}

//==============================================================================
Led::Led (Kit& k, const juce::String& name) : kit (k), itemName (name) { setInterceptsMouseClicks (false, false); }

void Led::setLevel (float v)
{
    if (steps (v) == steps (level)) return;
    level = v;
    repaint();
}

void Led::paint (juce::Graphics& g)
{
    const auto item = kit.get (itemName);
    if (item == nullptr) return drawMissing (g, getLocalBounds(), itemName);
    picture.draw (g, fit (*item, getLocalBounds().toFloat()), keyOf ({ steps (level), (int) tint.getARGB() }), [&]
    {
        Canvas c (item->base().width, item->base().height);
        c.drawBase (item->base(), 0);
        if (const auto* light = item->layer ("light")) c.addLight (*light, 0, tint, level);
        return c.resolve();
    });
}

//==============================================================================
BarMeter::BarMeter (Kit& k) : kit (k)
{
    setInterceptsMouseClicks (false, false);
    colourAt = [] (float p) { return p > 0.88f ? juce::Colour (0xffff2414) : p > 0.68f ? juce::Colour (0xffffa412) : juce::Colour (0xff2dff5a); };
}

void BarMeter::setLevel (float level, float peak)
{
    const auto item = kit.get ("led_bar");
    const int n = item != nullptr && item->layer ("light") != nullptr ? item->layer ("light")->frames : 0;
    const int l = juce::jlimit (0, n * 8, juce::roundToInt (level * (float) n * 8.0f));
    const int p = peak <= 0.0f ? -1 : juce::jlimit (0, n - 1, (int) std::ceil (peak * (float) n) - 1);
    if (l == level8 && p == peakSegment) return;
    level8 = l; peakSegment = p;
    repaint();
}

void BarMeter::paint (juce::Graphics& g)
{
    const auto item = kit.get ("led_bar");
    const auto* light = item != nullptr ? item->layer ("light") : nullptr;
    if (light == nullptr) return drawMissing (g, getLocalBounds(), "led_bar");
    picture.draw (g, fit (*item, getLocalBounds().toFloat()), keyOf ({ level8, peakSegment }), [&]
    {
        Canvas c (item->base().width, item->base().height);
        c.drawBase (item->base(), 0);
        for (int i = 0; i < light->frames; ++i)
        {
            const float on = i == peakSegment ? 1.0f : juce::jlimit (0.0f, 1.0f, (float) (level8 - i * 8) / 8.0f);
            c.addLight (*light, i, colourAt ((float) (i + 1) / (float) light->frames), on);
        }
        return c.resolve();
    });
}

//==============================================================================
Digits::Digits (Kit& k, const juce::String& name, int n) : kit (k), itemName (name), count (n) { setInterceptsMouseClicks (false, false); }

void Digits::setText (const juce::String& t)
{
    if (t == text) return;
    text = t;
    repaint();
}

int Digits::segmentsFor (juce::juce_wchar c) noexcept
{
    //                            gfedcba
    switch (juce::CharacterFunctions::toUpperCase (c))
    {
        case '0': case 'O': return 0b0111111;
        case '1': case 'I': return 0b0000110;
        case '2': return 0b1011011;
        case '3': return 0b1001111;
        case '4': return 0b1100110;
        case '5': case 'S': return 0b1101101;
        case '6': return 0b1111101;
        case '7': return 0b0000111;
        case '8': return 0b1111111;
        case '9': return 0b1101111;
        case 'A': return 0b1110111;
        case 'B': return 0b1111100;
        case 'C': return 0b0111001;
        case 'D': return 0b1011110;
        case 'E': return 0b1111001;
        case 'F': return 0b1110001;
        case 'H': return 0b1110110;
        case 'L': return 0b0111000;
        case 'N': return 0b1010100;
        case 'P': return 0b1110011;
        case 'R': return 0b1010000;
        case 'T': return 0b1111000;
        case 'U': return 0b0111110;
        case '-': return 0b1000000;
        default:  return 0;
    }
}

std::vector<int> Digits::layoutSegments (const juce::String& t, int count)
{
    std::vector<int> cells;
    for (auto p = t.getCharPointer(); ! p.isEmpty();)
    {
        const auto c = p.getAndAdvance();
        if (c != '.')                                       cells.push_back (segmentsFor (c));
        else if (cells.empty() || (cells.back() & 128) != 0) cells.push_back (128);
        else                                                cells.back() |= 128;
    }
    if ((int) cells.size() > count) cells.erase (cells.begin(), cells.end() - count);
    cells.insert (cells.begin(), (size_t) (count - (int) cells.size()), 0);
    return cells;
}

void Digits::paint (juce::Graphics& g)
{
    const auto item = kit.get (itemName);
    const auto* light = item != nullptr ? item->layer ("light") : nullptr;
    if (light == nullptr) return drawMissing (g, getLocalBounds(), itemName);
    const auto& base = item->base();
    const int pitch = juce::roundToInt (item->number ("pitch", 1.0f) * (float) base.width);
    const int w = pitch * (count - 1) + base.width;
    const float s = juce::jmin ((float) getWidth() / (float) w, (float) getHeight() / (float) base.height);
    const auto area = getLocalBounds().toFloat().withSizeKeepingCentre ((float) w * s, (float) base.height * s);

    picture.draw (g, area, keyOf ({ text, steps (glow), (int) tint.getARGB() }), [&]
    {
        Canvas c (w, base.height);
        for (int i = 0; i < count; ++i) c.drawBase (base, 0, { i * pitch, 0 });
        if (item->type == "segments")
        {
            const auto cells = layoutSegments (text, count);
            for (int i = 0; i < count; ++i)
                for (int seg = 0; seg < juce::jmin (8, light->frames); ++seg)
                    if ((cells[(size_t) i] >> seg & 1) != 0) c.addLight (*light, seg, tint, glow, { i * pitch, 0 });
        }
        else
        {
            const auto shown = text.retainCharacters (item->meta["digits"].toString());
            for (int i = 0; i < juce::jmin (count, shown.length()); ++i)
                c.addLight (*light, item->meta["digits"].toString().indexOfChar (shown[shown.length() - 1 - i]), tint, glow, { (count - 1 - i) * pitch, 0 });
        }
        return c.resolve();
    });
}

//==============================================================================
GlassDisplay::GlassDisplay (Kit& k, const juce::String& name) : kit (k), itemName (name) {}

juce::BorderSize<int> GlassDisplay::spriteBorder (const Item& item) const
{
    const auto& b = item.base();
    const auto& win = item.meta["window"];
    const int x = juce::roundToInt ((float) win[0] * (float) b.width), y = juce::roundToInt ((float) win[1] * (float) b.height);
    return { y, x, y, x };
}

juce::Rectangle<int> GlassDisplay::getWindow() const
{
    const auto item = kit.get (itemName);
    if (item == nullptr) return getLocalBounds().reduced (10);
    const auto b = spriteBorder (*item);
    return getLocalBounds().reduced ((int) std::ceil ((float) b.getLeft() / item->scale), (int) std::ceil ((float) b.getTop() / item->scale));
}

void GlassDisplay::paint (juce::Graphics& g)
{
    const auto item = kit.get (itemName);
    if (item == nullptr) return drawMissing (g, getLocalBounds(), itemName);
    const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
    frame.drawSized (g, getLocalBounds().toFloat(), "frame", [&] (int w, int h)
    {
        // a little more than the rim, so the inner shadow isn't stretched either
        const auto b = spriteBorder (*item);
        const int more = juce::roundToInt (4.0f * item->scale);
        return nineSlice (single (item->base(), 0), w, h, { b.getTop() + more, b.getLeft() + more, b.getBottom() + more, b.getRight() + more }, s / item->scale);
    });
    if (backlight.getPerceivedBrightness() > 0.0f)
    {
        const auto r = getWindow().toFloat();
        g.setGradientFill (juce::ColourGradient (backlight.withAlpha (0.55f), r.getCentreX(), r.getBottom(), backlight.withAlpha (0.10f), r.getX(), r.getY() - r.getHeight() * 0.3f, true));
        g.fillRoundedRectangle (r, 2.0f);
    }
}

void GlassDisplay::paintOverChildren (juce::Graphics& g)
{
    const auto item = kit.get (itemName);
    const auto* layer = item != nullptr ? item->layer ("glass") : nullptr;
    if (layer == nullptr) return;
    const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
    glass.drawSized (g, getLocalBounds().toFloat(), keyOf ({ steps (reflection) }), [&] (int w, int h)
    {
        const auto b = spriteBorder (*item);
        const int more = juce::roundToInt (4.0f * item->scale);
        return nineSlice (single (*layer, 0, reflection), w, h, { b.getTop() + more, b.getLeft() + more, b.getBottom() + more, b.getRight() + more }, s / item->scale);
    });
}

//==============================================================================
VuMeter::VuMeter (Kit& k) : kit (k) { setInterceptsMouseClicks (false, false); }

float VuMeter::positionFor (float db) noexcept
{
    return juce::jlimit (0.0f, 1.0f, std::pow (10.0f, (db - 3.0f) / 20.0f));
}

void VuMeter::advance (double dt)
{
    // a second-order movement: 99% after 300 ms with about 1.5% overshoot, the VU standard
    constexpr float omega = 15.2f, damping = 0.81f;
    for (double left = juce::jmin (dt, 0.1); left > 0.0; left -= 0.002)
    {
        const float h = (float) juce::jmin (left, 0.002);
        speed += h * (omega * omega * (target - position) - 2.0f * damping * omega * speed);
        position += h * speed;
        if (position < 0.0f) { position = 0.0f; speed = 0.0f; }
        if (position > 1.0f) { position = 1.0f; speed = 0.0f; }
    }
    const auto item = kit.get ("vu_meter");
    const auto* n = item != nullptr ? item->layer ("needle") : nullptr;
    if (n != nullptr && Knob::frameFor (position, n->frames) != shownFrame) repaint();
}

void VuMeter::paint (juce::Graphics& g)
{
    const auto item = kit.get ("vu_meter");
    const auto* light = item != nullptr ? item->layer ("light") : nullptr;
    const auto* hand = item != nullptr ? item->layer ("needle") : nullptr;
    const auto* pane = item != nullptr ? item->layer ("glass") : nullptr;
    if (light == nullptr || hand == nullptr || pane == nullptr) return drawMissing (g, getLocalBounds(), "vu_meter");
    const auto area = fit (*item, getLocalBounds().toFloat());
    face.draw (g, area, keyOf ({ steps (glow), (int) tint.getARGB() }), [&]
    {
        Canvas c (item->base().width, item->base().height);
        c.drawBase (item->base(), 0);
        c.addLight (*light, 0, tint, glow);
        return c.resolve (0.6f);                                       // printed paper: the ink has to stay readable
    });
    shownFrame = Knob::frameFor (position, hand->frames);
    needle.draw (g, area, juce::String (shownFrame), [&] { return single (*hand, shownFrame); });
    glass.draw (g, area, "glass", [&] { return single (*pane, 0); });
}

//==============================================================================
Panel::Panel (Kit& k, const juce::String& name) : kit (k), itemName (name) { setOpaque (true); }

void Panel::paint (juce::Graphics& g)
{
    const auto item = kit.get (itemName);
    if (item == nullptr) { g.fillAll (juce::Colours::black); return drawMissing (g, getLocalBounds(), itemName); }
    const auto& b = item->base();
    sheet.drawSized (g, getLocalBounds().toFloat(), itemName, [&] (int w, int h)
    {
        // cover: cut the sheet to the panel's proportions first
        const float s = juce::jmax ((float) w / (float) b.width, (float) h / (float) b.height);
        const auto part = juce::Rectangle<int> (b.width, b.height).withSizeKeepingCentre (juce::jmin (b.width, juce::roundToInt ((float) w / s)), juce::jmin (b.height, juce::roundToInt ((float) h / s)));
        return shrink (b.sheet.getClippedImage (part).createCopy(), w, h);
    });
    const auto screw = kit.get ("screw");
    if (! screws || screw == nullptr) return;
    const auto size = screw->naturalSize();
    const auto r = getLocalBounds().toFloat().reduced (4.0f);
    for (int i = 0; i < 4; ++i)
        corner[(size_t) i].draw (g, { (i & 1) != 0 ? r.getRight() - size.x : r.getX(), (i & 2) != 0 ? r.getBottom() - size.y : r.getY(), size.x, size.y },
                                 "screw", [&] { return single (screw->base(), i); });
}

void Ornament::paint (juce::Graphics& g)
{
    const auto item = kit.get (itemName);
    if (item == nullptr) return drawMissing (g, getLocalBounds(), itemName);
    picture.draw (g, fit (*item, getLocalBounds().toFloat()), itemName, [&] { return single (item->base(), 0); });
}

} // namespace rui
