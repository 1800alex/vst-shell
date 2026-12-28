// The pedal board: knobs and switches on parameters, reordering by arrow and by dragging, meters, and what is drawn.
#include <pedal_ui/pedal_ui.h>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

namespace
{
using namespace juce;

struct Processor : AudioProcessor
{
    Processor() : AudioProcessor (BusesProperties().withOutput ("Out", AudioChannelSet::stereo())), state (*this, nullptr, "STATE", layout()) {}
    static AudioProcessorValueTreeState::ParameterLayout layout()
    {
        AudioProcessorValueTreeState::ParameterLayout l;
        for (auto* id : { "a", "b" }) l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, id, 0.0f, 10.0f, 5.0f));
        for (auto* id : { "onA", "onB", "onC" }) l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, id, false));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "mode", StringArray { "x", "y" }, 0));
        StringArray names;
        for (const auto& n : ped::chain::names ({ "A", "B", "C" })) names.add (n);
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "order", 1 }, "Order", names, 0));
        return l;
    }
    const String getName() const override { return "Test"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    using AudioProcessor::processBlock;
    void processBlock (AudioBuffer<float>&, MidiBuffer&) override {}
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}
    void getStateInformation (MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    float plain (const char* id) const { return state.getRawParameterValue (id)->load(); }
    void set (const char* id, float v) { auto* p = state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); }

    AudioProcessorValueTreeState state;
    ped::LevelMeter levels;
};

ped::Board::Options options (bool reorder = true)
{
    ped::Board::Options o;
    o.width = 1000;
    o.height = 620;
    o.pedals = { { "A", { 30, 24, 200, 572 }, Colours::red, Colours::darkred, Colours::maroon },
                 { "B", { 260, 24, 300, 572 }, Colours::green, Colours::darkgreen, Colours::olive },
                 { "C", { 590, 24, 200, 572 }, Colours::blue, Colours::darkblue, Colours::navy } };
    o.meter = { 820, 24, ped::meterWidth, 572 };
    if (reorder) o.orderParameter = "order";
    return o;
}

template <typename Base> struct Pedals : Base
{
    using Base::knob, Base::button, Base::choice;
    Pedals (Processor& p, ped::BoardOptions o) : Base (p, p.state, p.levels, std::move (o))
    {
        knob ("a", "ALPHA", 130, 104);
        knob ("b", "BETA", 410, 104);
        button ("onA", "A engage", 130, 520, 84);
        button ("onB", "B engage", 410, 520, 84);
        button ("onC", "C engage", 690, 520, 84);
        choice ("mode", "Mode", { 600, 200, 100, 26 });
    }
    void paintPedal (Graphics& g, int pedal) override { painted.push_back (pedal); inPedal = this->palette.text; this->lamp (g, 130.0f, 460.0f, true); }
    using Base::palette;
    Colour inPedal;
    bool isLit (const String& id) const override { return id != dark; }
    bool rightClick (const String& id, Component&) override { clicked = id; return takes; }
    std::vector<int> painted;
    String dark, clicked;
    bool takes = false;
};
using Board = Pedals<ped::Board>;

template <typename T> T* find (Component& c, const String& title)
{
    for (auto* child : c.getChildren()) if (child->getTitle() == title) if (auto* t = dynamic_cast<T*> (child)) return t;
    return nullptr;
}

MouseEvent mouse (Component& c, Point<float> at, Point<float> from, bool dragged)
{
    return { Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), from, Time::getCurrentTime(), 1, dragged };
}
void drag (Component& c, Point<float> from, Point<float> to)
{
    c.mouseDown (mouse (c, from, from, false));
    c.mouseDrag (mouse (c, to, from, true));
    c.mouseUp (mouse (c, to, from, true));
}
Image shot (Component& c) { return c.createComponentSnapshot (c.getLocalBounds()); }
bool same (const Image& a, const Image& b)
{
    if (a.getBounds() != b.getBounds()) return false;
    for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) return false;
    return true;
}
}

TEST_CASE ("the level meter keeps the largest peak until it is taken, and clips until they are cleared")
{
    ped::LevelMeter m;
    const float quiet[] { 0.1f, -0.5f }, loud[] { 0.0f, -2.0f };
    m.input (quiet, quiet, 2);
    m.input (quiet, loud, 2);
    m.output (quiet, quiet, 2);
    const auto r = m.take();
    CHECK (r.inDb == Catch::Approx (6.0206f).margin (0.001));
    CHECK (r.outDb == Catch::Approx (-6.0206f).margin (0.001));
    CHECK (m.take().inDb == Catch::Approx (ped::floorDb));
    CHECK (m.clips().inDb == Catch::Approx (6.0206f).margin (0.001));
    CHECK (m.clips().outDb == Catch::Approx (0.0f));
    m.clearClips();
    CHECK (m.clips().inDb == Catch::Approx (0.0f));

    ped::Display d;
    d.update ({ -6.0f, -100.0f }, 10);
    d.update ({ -100.0f, -100.0f }, 10);
    CHECK (d.inDb == Catch::Approx (-9.6f));            // falls 36 dB in a second
}

TEST_CASE ("knobs, switches and menus work on their parameters")
{
    Processor p;
    Board b (p, options());
    find<Slider> (b, "ALPHA")->setValue (7.5, sendNotificationSync);
    CHECK (p.plain ("a") == Catch::Approx (7.5f));
    find<Button> (b, "B engage")->triggerClick();
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    CHECK (p.plain ("onB") == Catch::Approx (1.0f));
    find<ComboBox> (b, "Mode")->setSelectedId (2, sendNotificationSync);
    CHECK (p.plain ("mode") == Catch::Approx (1.0f));
}

TEST_CASE ("the arrows move a pedal with everything on it")
{
    Processor p;
    Board b (p, options());
    auto* knob = find<Slider> (b, "ALPHA");
    const auto was = knob->getBounds();
    CHECK (was.getCentre() == Point<int> (130, 104 + ped::Board::stripHeight));
    CHECK_FALSE (find<Button> (b, "Move A earlier")->isEnabled());
    CHECK_FALSE (find<Button> (b, "Move C later")->isEnabled());
    find<Button> (b, "Move A later")->onClick();
    CHECK (ped::chain::order (3, (int) p.plain ("order")) == ped::chain::Order { 1, 0, 2 });
    CHECK (knob->getX() == was.getX() + 330);           // B is 300 wide, and the gap 30
    CHECK (find<Button> (b, "Move A earlier")->isEnabled());
    CHECK (find<ComboBox> (b, "Mode")->getX() == 600);  // C has stayed
    CHECK (find<Button> (b, "Move A earlier")->getTooltip() == "Move A earlier");
}

TEST_CASE ("a pedal is dragged by its face, and a click leaves it where it is")
{
    Processor p;
    Board b (p, options());
    drag (b, { 690, 440 }, { 40, 440 });
    CHECK (ped::chain::order (3, (int) p.plain ("order")) == ped::chain::Order { 2, 0, 1 });
    drag (b, { 100, 440 }, { 104, 440 });
    CHECK (ped::chain::order (3, (int) p.plain ("order")) == ped::chain::Order { 2, 0, 1 });
    drag (b, { 5, 5 }, { 900, 5 });                     // beside the pedals
    CHECK (ped::chain::order (3, (int) p.plain ("order")) == ped::chain::Order { 2, 0, 1 });
}

TEST_CASE ("an order from the host moves the controls, too")
{
    Processor p;
    Board b (p, options());
    p.set ("order", (float) ped::chain::indexOf ({ 2, 1, 0 }));
    MessageManager::getInstance()->runDispatchLoopUntil (200);
    CHECK (find<Slider> (b, "ALPHA")->getBounds().getCentreX() == 130 + 200 + 300 + 60);
}

TEST_CASE ("without an order there is no strip, and nothing to drag")
{
    Processor p;
    Board b (p, options (false));
    CHECK (find<Slider> (b, "ALPHA")->getBounds().getCentre() == Point<int> (130, 104));
    CHECK (find<Button> (b, "Move A later") == nullptr);
    drag (b, { 690, 440 }, { 40, 440 });
    CHECK (p.plain ("order") == Catch::Approx (0.0f));
}

TEST_CASE ("every pedal is painted once, and values, lamps and dimmed captions show")
{
    Processor p;
    Board b (p, options());
    const auto off = shot (b);
    CHECK (b.painted == std::vector<int> { 0, 1, 2 });
    p.set ("a", 9.0f);
    const auto turned = shot (b);
    CHECK_FALSE (same (off, turned));
    b.dark = "a";
    CHECK_FALSE (same (turned, shot (b)));
}

TEST_CASE ("a right click can be taken, and then does nothing else")
{
    Processor p;
    Board b (p, options());
    const auto press = [] (Component& c)
    {
        const auto at = c.getLocalBounds().getCentre().toFloat();
        const MouseEvent e (Desktop::getInstance().getMainMouseSource(), at, ModifierKeys::rightButtonModifier, 1.0f, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), at, Time::getCurrentTime(), 1, false);
        c.mouseDown (e);
        c.mouseUp (e);
        MessageManager::getInstance()->runDispatchLoopUntil (20);
    };
    b.takes = true;
    press (*find<Button> (b, "A engage"));
    CHECK (b.clicked == "onA");
    press (*find<Slider> (b, "BETA"));
    CHECK (b.clicked == "b");
    press (*find<ComboBox> (b, "Mode"));
    CHECK (b.clicked == "mode");
    CHECK (p.plain ("onA") == Catch::Approx (0.0f));
    CHECK (p.plain ("b") == Catch::Approx (5.0f));
}

TEST_CASE ("the clip lamps are cleared by a click")
{
    Processor p;
    const float loud[] { 1.5f };
    p.levels.input (loud, loud, 1);
    Board b (p, options());
    auto* clear = find<Button> (b, "Clear clips");
    REQUIRE (clear != nullptr);
    CHECK (clear->getY() > ped::Board::stripHeight);
    CHECK (p.levels.clips().inDb > 3.0f);
    clear->onClick();
    CHECK (p.levels.clips().inDb == Catch::Approx (0.0f));
}

TEST_CASE ("a board inside another window is the same board")
{
    Processor p;
    Pedals<ped::BoardPanel> panel (p, options());
    CHECK (dynamic_cast<AudioProcessorEditor*> (static_cast<Component*> (&panel)) == nullptr);
    CHECK (panel.getBounds() == Rectangle<int> (1000, 620 + ped::Board::stripHeight));
    {
        Board window (p, options());
        CHECK (same (shot (panel), shot (window)));
    }
    find<Button> (panel, "Move A later")->onClick();
    CHECK (ped::chain::order (3, (int) p.plain ("order")) == ped::chain::Order { 1, 0, 2 });
    drag (panel, { 690, 440 }, { 40, 440 });
    CHECK (ped::chain::order (3, (int) p.plain ("order")) == ped::chain::Order { 2, 1, 0 });
}

TEST_CASE ("a board changes its skin in place, and starts flat")
{
    Processor p;
    Board b (p, options());
    CHECK (b.getSkin().name() == "Flat");
    const auto flat = shot (b);
    auto* knob = find<Slider> (b, "ALPHA");
    const auto where = knob->getBounds();
    const auto menu = find<ComboBox> (b, "Mode")->findColour (ComboBox::backgroundColourId);

    struct Red : ped::Flat                              // one of one's own: only what differs
    {
        String name() const override { return "Red"; }
        ped::Palette onPedal (const ped::Palette& p) const override { auto q = p; q.text = Colours::red; return q; }
        void lamp (Graphics&, float, float, bool, Colour, const ped::Palette&) override { ++lamps; }
        int lamps = 0;
    };
    const auto red = std::make_shared<Red>();
    b.setSkin (red);
    CHECK_FALSE (same (flat, shot (b)));
    CHECK (red->lamps > 0);                             // lamp() in paintPedal() is the skin's
    CHECK (b.inPedal == Colours::red);                  // and so is the palette there ...
    CHECK (b.palette.text == ped::Palette().text);      // ... but not beside the pedals

    struct Shine : ped::Flat                            // a shadow or a glow may reach beyond the control
    {
        void knob (Graphics& g, Rectangle<float> r, float, float, float, const ped::Palette&) override { g.setColour (Colours::lime); g.fillRect (r.expanded (10)); }
    };
    b.setSkin (std::make_shared<Shine>());
    CHECK (shot (b).getPixelAt (where.getX() - 5, where.getCentreY()) == Colours::lime);

    b.setSkin (std::make_shared<ped::Classic>());
    CHECK (b.getSkin().name() == "Classic");
    CHECK_FALSE (same (flat, shot (b)));
    CHECK (find<ComboBox> (b, "Mode")->findColour (ComboBox::backgroundColourId) != menu);
    CHECK (find<Slider> (b, "ALPHA") == knob);
    CHECK (knob->getBounds() == where);
    find<Button> (b, "Move A later")->onClick();
    CHECK (knob->getX() == where.getX() + 330);
    find<Button> (b, "Move A earlier")->onClick();
    b.setSkin (nullptr);                                // the pedals' own
    CHECK (same (flat, shot (b)));

    auto o = options();
    o.skin = std::make_shared<ped::Classic>();
    Board classic (p, o);
    CHECK (classic.getSkin().name() == "Classic");
}

TEST_CASE ("a palette recolours the look")
{
    ped::Look look;
    ToggleButton foot, small;
    ped::setStyle (foot, ped::Style::foot);
    ped::setStyle (small, ped::Style::small);
    for (auto* b : { &foot, &small }) { b->setBounds (0, 0, 84, 84); b->setLookAndFeel (&look); b->setToggleState (true, dontSendNotification); }
    const auto a = shot (small);
    CHECK_FALSE (same (a, shot (foot)));
    look.palette.accent = Colours::cyan;
    CHECK_FALSE (same (a, shot (small)));
    for (auto* b : { &foot, &small }) b->setLookAndFeel (nullptr);
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    return Catch::Session().run (argc, argv);
}
