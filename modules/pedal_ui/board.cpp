namespace ped
{

/** Above a pedal: moves it one place earlier (left) or later (right). */
class OrderArrow : public juce::Button
{
public:
    OrderArrow (const Palette& p, int d) : juce::Button ({}), palette (p), dir ((float) d) {}

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1);
        const bool live = isEnabled();
        g.setColour (juce::Colour (down ? 0xff23333a : 0xff1a2529));
        g.fillRoundedRectangle (r, 6);
        g.setColour ((live ? palette.accent : palette.dim).withAlpha (live && over ? 1.0f : 0.6f));
        g.drawRoundedRectangle (r, 6, 1.2f);
        const auto c = r.getCentre();
        juce::Path chevron;
        chevron.startNewSubPath (c.x - 3.0f * dir, c.y - 6);
        chevron.lineTo (c.x + 3.0f * dir, c.y);
        chevron.lineTo (c.x - 3.0f * dir, c.y + 6);
        g.setColour (live ? palette.text : palette.dim.withAlpha (0.5f));
        g.strokePath (chevron, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    const Palette& palette;
    const float dir;
};

namespace
{
constexpr float stripY = 30;

/** Lies on the clip lamps and draws nothing: they are painted with the meters. */
struct ClearClips : juce::Button
{
    ClearClips() : juce::Button ("Clear clips")
    {
        setTitle ("Clear clips");
        setTooltip ("Clear the clip lamps");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void paintButton (juce::Graphics&, bool, bool) override {}
};
}

//==============================================================================
template <typename W>
BasicBoard<W>::BasicBoard (juce::AudioProcessor& p, State& s, LevelMeter& l, BoardOptions o)
    : W (p), options (std::move (o)), palette (current), state (s), levels (l), current (options.palette)
{
    jassert (! options.pedals.empty());
    look.skin = options.skin != nullptr ? options.skin : std::make_shared<Flat>();
    look.palette = look.skin->onPedal (options.palette);
    setLookAndFeel (&look);
    for (const auto& pedal : options.pedals) widths.push_back (pedal.box.getWidth());
    if (count() > 1) gap = options.pedals[1].box.getX() - options.pedals[0].box.getRight();

    if (canMove())
        for (int pedal = 0; pedal < count(); ++pedal)
            for (int dir : { -1, 1 })
            {
                auto a = std::make_unique<OrderArrow> (options.palette, dir);
                a->setTitle ("Move " + options.pedals[(size_t) pedal].name + (dir < 0 ? " earlier" : " later"));
                a->setTooltip (a->getTitle());
                a->onClick = [this, pedal, dir] { setOrder (chain::step (count(), order(), pedal, dir)); };
                addAndMakeVisible (*a);
                arrows.push_back (std::move (a));
            }
    if (! options.meter.isEmpty())
    {
        clearClips = std::make_unique<ClearClips>();
        clearClips->onClick = [this] { levels.clearClips(); repaint(); };
        clearClips->setBounds (paint::clipLamps (options.meter.translated (0, (float) top())).toNearestInt());
        addAndMakeVisible (*clearClips);
    }
    setSize (options.width, options.height + top());
    shown.update (levels.take(), (float) options.framesPerSecond);      // the first look, before the timer
    startTimerHz (options.framesPerSecond);
}

template <typename W>
BasicBoard<W>::~BasicBoard()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
template <typename W>
void BasicBoard<W>::place (juce::Component& c, juce::Rectangle<int> bounds)
{
    placed.push_back ({ &c, bounds, pedalAsBuilt (bounds.getCentre()) });
    addAndMakeVisible (c);
    c.setBounds (now (placed.back()));
}

template <typename W>
juce::Slider& BasicBoard<W>::knob (const juce::String& id, const juce::String& label, int x, int y)
{
    auto slider = std::make_unique<RightClickable<juce::Slider>> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
    slider->rightClick = [this, id, s = slider.get()] { return rightClick (id, *s); };
    slider->setRotaryParameters (juce::degreesToRadians (-140.0f), juce::degreesToRadians (140.0f), true);
    slider->setTitle (label);
    slider->setPaintingIsUnclipped (true);              // a skin's shadow or glow may reach beyond it
    place (*slider, juce::Rectangle<int> (options.knobSize, options.knobSize).withCentre ({ x, y }));
    auto attachment = std::make_unique<State::SliderAttachment> (state, id, *slider);
    knobs.push_back ({ id, label, x, y, pedalAsBuilt ({ x, y }), std::move (slider), std::move (attachment) });
    return *knobs.back().slider;
}

template <typename W>
juce::ToggleButton& BasicBoard<W>::button (const juce::String& id, const juce::String& title, int x, int y, int size, Style style)
{
    auto b = std::make_unique<RightClickable<juce::ToggleButton>>();
    b->rightClick = [this, id, c = b.get()] { return rightClick (id, *c); };
    setStyle (*b, style);
    b->setTitle (title);
    b->setPaintingIsUnclipped (true);
    place (*b, juce::Rectangle<int> (size, size).withCentre ({ x, y }));
    auto attachment = std::make_unique<State::ButtonAttachment> (state, id, *b);
    switches.push_back ({ std::move (b), std::move (attachment) });
    return *switches.back().button;
}

template <typename W>
juce::ToggleButton& BasicBoard<W>::push (const juce::String& title, int x, int y, int size, std::function<void()> f)
{
    auto b = std::make_unique<juce::ToggleButton>();
    setStyle (*b, Style::foot);
    b->setTitle (title);
    b->setPaintingIsUnclipped (true);
    b->setClickingTogglesState (false);
    b->setTriggeredOnMouseDown (true);
    b->onClick = std::move (f);
    place (*b, juce::Rectangle<int> (size, size).withCentre ({ x, y }));
    switches.push_back ({ std::move (b), nullptr });
    return *switches.back().button;
}

template <typename W>
juce::ComboBox& BasicBoard<W>::choice (const juce::String& id, const juce::String& title, juce::Rectangle<int> bounds)
{
    auto box = std::make_unique<RightClickable<juce::ComboBox>>();
    box->rightClick = [this, id, c = box.get()] { return rightClick (id, *c); };
    box->addItemList (state.getParameter (id)->getAllValueStrings(), 1);
    box->setTitle (title);
    const int pedal = pedalAsBuilt (bounds.getCentre());
    place (*box, bounds);
    auto attachment = std::make_unique<State::ComboBoxAttachment> (state, id, *box);
    menus.push_back ({ std::move (box), std::move (attachment), pedal });
    colourMenus();
    return *menus.back().box;
}

template <typename W>
void BasicBoard<W>::colourMenus()
{
    for (auto& m : menus)
    {
        m.box->setColour (juce::ComboBox::backgroundColourId, m.pedal >= 0 ? look.skin->menuFill (options.pedals[(size_t) m.pedal]) : options.palette.background);
        const auto& p = m.pedal >= 0 ? look.palette : options.palette;
        m.box->setColour (juce::ComboBox::textColourId, p.text);
        m.box->setColour (juce::ComboBox::outlineColourId, p.accent.withAlpha (0.6f));
        m.box->setColour (juce::ComboBox::arrowColourId, p.accent);
    }
}

template <typename W>
void BasicBoard<W>::setSkin (std::shared_ptr<Skin> s)
{
    look.skin = s != nullptr ? std::move (s) : std::make_shared<Flat>();
    look.palette = look.skin->onPedal (options.palette);
    colourMenus();
    for (const auto& p : placed) p.component->repaint();
    repaint();
}

template <typename W>
juce::String BasicBoard<W>::valueText (const juce::String& id) const { return state.getParameter (id)->getCurrentValueAsText(); }

template <typename W>
void BasicBoard<W>::set (const juce::String& id, float plain)
{
    auto* parameter = state.getParameter (id);
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (plain));
    parameter->endChangeGesture();
}

//==============================================================================
template <typename W>
std::vector<float> BasicBoard<W>::lefts() const { return chain::lefts (widths, order(), options.pedals[0].box.getX(), gap); }

template <typename W>
int BasicBoard<W>::pedalAsBuilt (juce::Point<int> at) const
{
    for (int p = 0; p < count(); ++p)
        if (const auto& box = options.pedals[(size_t) p].box; (float) at.x >= box.getX() && (float) at.x < box.getRight()) return p;
    return -1;
}

template <typename W>
int BasicBoard<W>::pedalAt (juce::Point<float> at) const
{
    const auto x = lefts();
    for (int p = 0; p < count(); ++p)
        if (options.pedals[(size_t) p].box.withX (x[(size_t) p]).translated (0, (float) top()).contains (at)) return p;
    return -1;
}

template <typename W>
juce::Rectangle<int> BasicBoard<W>::now (const Placed& p) const
{
    return p.bounds.translated (p.pedal >= 0 ? juce::roundToInt (shift (p.pedal)) : 0, top());
}

template <typename W>
void BasicBoard<W>::setOrder (int index)
{
    if (index == order()) return;
    set (options.orderParameter, (float) index);
    resized();
    repaint();
}

template <typename W>
void BasicBoard<W>::resized()
{
    laidOut = order();
    for (const auto& p : placed) p.component->setBounds (now (p));
    if (! canMove()) return;
    const auto x = lefts();
    for (int p = 0; p < count(); ++p)
    {
        const int cx = juce::roundToInt (x[(size_t) p] + 0.5f * widths[(size_t) p]), slot = chain::slotOf (count(), laidOut, p);
        auto &earlier = *arrows[(size_t) (2 * p)], &later = *arrows[(size_t) (2 * p + 1)];
        earlier.setBounds (juce::Rectangle<int> (30, 24).withCentre ({ cx - 36, (int) stripY }));
        later.setBounds (juce::Rectangle<int> (30, 24).withCentre ({ cx + 36, (int) stripY }));
        earlier.setEnabled (slot > 0);
        later.setEnabled (slot < count() - 1);
    }
}

template <typename W>
void BasicBoard<W>::timerCallback()
{
    shown.update (levels.take(), (float) options.framesPerSecond);
    if (order() != laidOut) resized();                  // the host has moved it: automation, undo, a preset
    repaint();
}

//==============================================================================
template <typename W>
void BasicBoard<W>::mouseDown (const juce::MouseEvent& e)
{
    dragged = canMove() ? pedalAt (e.position) : -1;
    dropSlot = -1;
}

template <typename W>
void BasicBoard<W>::mouseDrag (const juce::MouseEvent& e)
{
    if (dragged < 0 || (dropSlot < 0 && e.getDistanceFromDragStart() < 8)) return;
    dropSlot = chain::dropSlot (widths, order(), dragged, e.position.x, options.pedals[0].box.getX(), gap);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    repaint();
}

template <typename W>
void BasicBoard<W>::mouseUp (const juce::MouseEvent&)
{
    if (dragged >= 0 && dropSlot >= 0) setOrder (chain::moved (count(), order(), dragged, dropSlot));
    dragged = dropSlot = -1;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
}

//==============================================================================
template <typename W>
void BasicBoard<W>::paintStrip (juce::Graphics& g)
{
    // each pedal's place in the chain, and arrows between them for the way of the signal
    const auto x = lefts();
    const auto o = chain::order (count(), order());
    for (int slot = 0; slot < count(); ++slot)
    {
        const auto p = (size_t) o[(size_t) slot];
        const float cx = x[p] + 0.5f * widths[p];
        g.setColour (palette.accent);
        g.fillEllipse (cx - 13, stripY - 13, 26, 26);
        text (g, juce::String (slot + 1), cx, stripY, 15, palette.background, 0.0f);
        if (slot == 0) continue;
        const float gx = x[p] - 0.5f * gap, half = juce::jmin (9.0f, 0.4f * gap);
        juce::Path arrow;
        arrow.addArrow ({ gx - half, stripY, gx + half, stripY }, 2.0f, 9, 7);
        g.setColour (palette.dim);
        g.fillPath (arrow);
    }
}

template <typename W>
void BasicBoard<W>::paintCaptions (juce::Graphics& g, int pedal)
{
    const auto& c = options.captions;
    for (const auto& k : knobs)
    {
        if (k.pedal != pedal) continue;
        const bool lit = isLit (k.id);
        const float below = (float) k.y + (float) options.knobSize * 0.5f;
        text (g, k.label, (float) k.x, below + c.labelY, c.labelSize, lit ? palette.text : palette.dim, c.labelSpacing);
        if (c.values) text (g, valueText (k.id), (float) k.x, below + c.valueY, c.valueSize, lit ? palette.accent : palette.dim, 0.0f);
    }
}

template <typename W>
void BasicBoard<W>::paint (juce::Graphics& g)
{
    g.fillAll (palette.background);
    if (! options.meter.isEmpty()) look.skin->meters (g, options.meter.translated (0, (float) top()), shown, levels.clips(), look.palette);
    if (canMove()) paintStrip (g);
    paintBoard (g);

    for (int p = 0; p < count(); ++p)
    {
        const juce::Graphics::ScopedSaveState saved (g);
        g.addTransform (juce::AffineTransform::translation (shift (p), (float) top()));
        const juce::ScopedValueSetter<Palette> inks (current, look.palette, options.palette);
        look.skin->body (g, options.pedals[(size_t) p], palette);
        paintPedal (g, p);
        paintCaptions (g, p);
    }

    if (dragged < 0 || dropSlot < 0) return;            // the pedal being moved, and where it will land
    const auto box = options.pedals[(size_t) dragged].box.translated (shift (dragged), (float) top());
    g.setColour (palette.text.withAlpha (0.9f));
    g.drawRoundedRectangle (box.reduced (2), look.skin->corner() - 1.0f, 3);
    if (dropSlot == chain::slotOf (count(), order(), dragged)) return;
    const float x = chain::gapX (widths, order(), dragged, dropSlot, options.pedals[0].box.getX(), gap);
    g.setColour (palette.accent);
    g.fillRoundedRectangle (x - 3, box.getY(), 6, box.getHeight(), 3);
}

template class BasicBoard<juce::AudioProcessorEditor>;
template class BasicBoard<PanelWindow>;

} // namespace ped
