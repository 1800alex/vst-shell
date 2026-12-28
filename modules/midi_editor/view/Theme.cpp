namespace med
{

const std::vector<std::pair<const char*, juce::Colour Theme::*>>& themeColours()
{
   #define MED_COLOUR(x) { #x, &Theme::x }
    static const std::vector<std::pair<const char*, juce::Colour Theme::*>> all {
        MED_COLOUR (rowLight), MED_COLOUR (rowDark), MED_COLOUR (rowRoot), MED_COLOUR (rowLine), MED_COLOUR (lineStep), MED_COLOUR (lineBeat),
        MED_COLOUR (lineBar), MED_COLOUR (outside), MED_COLOUR (noteSoft), MED_COLOUR (noteHard), MED_COLOUR (noteSelected), MED_COLOUR (noteText),
        MED_COLOUR (noteEdge), MED_COLOUR (ghost), MED_COLOUR (keyWhite), MED_COLOUR (keyBlack), MED_COLOUR (keyDown), MED_COLOUR (keyText),
        MED_COLOUR (keyLine), MED_COLOUR (ruler), MED_COLOUR (rulerText), MED_COLOUR (loop), MED_COLOUR (playhead), MED_COLOUR (cursor),
        MED_COLOUR (bar), MED_COLOUR (button), MED_COLOUR (buttonOn), MED_COLOUR (text), MED_COLOUR (textDim), MED_COLOUR (lane), MED_COLOUR (accent) };
   #undef MED_COLOUR
    return all;
}

const std::vector<std::pair<const char*, float Theme::*>>& themeNumbers()
{
    static const std::vector<std::pair<const char*, float Theme::*>> all {
        { "noteRadius", &Theme::noteRadius }, { "glow", &Theme::glow }, { "shine", &Theme::shine }, { "depth", &Theme::depth } };
    return all;
}

juce::Font Theme::makeFont (float height, bool bold) const
{
    return font ? font (height, bold) : juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Colour Theme::note (int velocity, bool selected) const
{
    const auto c = noteSoft.interpolatedWith (noteHard, juce::jlimit (0.0f, 1.0f, (float) (velocity - 20) / 100.0f));
    return selected ? noteSelected.interpolatedWith (c, 0.12f) : c;
}

Theme Theme::withAccent (juce::Colour c) const
{
    auto t = *this;
    const auto tone = [&] (juce::Colour old, float sat)     // the new hue at the old lightness
    {
        const auto wanted = old.getPerceivedBrightness();
        auto n = c.withMultipliedSaturation (sat).withAlpha (1.0f);
        const auto is = n.getPerceivedBrightness();
        n = is > wanted ? n.interpolatedWith (juce::Colours::black, 1.0f - wanted / juce::jmax (0.01f, is))
                        : n.interpolatedWith (juce::Colours::white, (wanted - is) / juce::jmax (0.01f, 1.0f - is));
        return n.withAlpha (old.getAlpha());
    };
    for (auto m : { &Theme::noteSoft, &Theme::noteHard, &Theme::keyDown, &Theme::loop, &Theme::accent }) t.*m = tone (t.*m, 1.0f);
    t.buttonOn = tone (buttonOn, 0.8f);
    // the colour for what is selected may now be too near: then another one that shows on these rows
    const auto far = [] (juce::Colour a, juce::Colour b) { return std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()); };
    const bool dark = t.rowLight.getPerceivedBrightness() < 0.5f;
    for (auto other : dark ? std::array { juce::Colours::white, juce::Colour (0xff6fe0ff), juce::Colour (0xffffc25a) }
                           : std::array { juce::Colour (0xffd8571a), juce::Colour (0xff1f3fd0), juce::Colour (0xff202020) })
        if (far (t.noteSelected, t.noteHard) <= 190) t.noteSelected = other;
    return t;
}

juce::var Theme::toJson() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("name", name);
    for (const auto& [key, member] : themeColours()) o->setProperty (key, (this->*member).toString());
    for (const auto& [key, member] : themeNumbers()) o->setProperty (key, this->*member);
    juce::Array<juce::var> list;
    for (const auto& c : tags) list.add (c.toString());
    if (! list.isEmpty()) o->setProperty ("tags", list);
    return o;
}

static bool isColour (const juce::String& s) { return s.length() == 8 && s.containsOnly ("0123456789abcdefABCDEF"); }

Theme Theme::fromJson (const juce::var& v, Theme t)
{
    if (v.hasProperty ("name")) t.name = v["name"].toString();
    for (const auto& [key, member] : themeColours())
        if (const auto s = v[key].toString(); isColour (s)) t.*member = juce::Colour::fromString (s);
    if (const auto* list = v["tags"].getArray())
    {
        t.tags.clear();
        for (const auto& c : *list) if (isColour (c.toString())) t.tags.push_back (juce::Colour::fromString (c.toString()));
    }
    for (const auto& [key, member] : themeNumbers())
        if (v.hasProperty (key)) t.*member = juce::jlimit (0.0f, 20.0f, (float) v[key]);
    return t;
}

const std::vector<Theme>& Theme::presets()
{
    static const auto all = []
    {
        const auto c = [] (juce::uint32 argb) { return juce::Colour (argb); };
        std::vector<Theme> v;
        v.push_back ({});                               // Graphite

        Theme neon;
        neon.name = "Neon";
        neon.rowLight = c (0xff110f1f); neon.rowDark = c (0xff0c0a17); neon.rowRoot = c (0xff1a1436); neon.rowLine = c (0xff0a0813);
        neon.lineStep = c (0xff191530); neon.lineBeat = c (0xff241d47); neon.lineBar = c (0xff4b3a94);
        neon.noteSoft = c (0xff7a2cff); neon.noteHard = c (0xffff4fd0); neon.noteSelected = c (0xff3df5ff); neon.noteText = c (0xff0a0512); neon.noteEdge = c (0xff1a0b30);
        neon.keyWhite = c (0xff2a2350); neon.keyBlack = c (0xff0b0915); neon.keyDown = c (0xff3df5ff); neon.keyText = c (0xffb8a9ff); neon.keyLine = c (0xff120e26);
        neon.ruler = c (0xff0d0a1a); neon.rulerText = c (0xffa89bdf); neon.loop = c (0xffff4fd0); neon.playhead = c (0xff3df5ff); neon.cursor = c (0xffffe45c);
        neon.bar = c (0xff0b0916); neon.button = c (0xff1b1635); neon.buttonOn = c (0xff6a1fb8); neon.text = c (0xffece7ff); neon.textDim = c (0xff9489c4);
        neon.lane = c (0xff0c0a17); neon.accent = c (0xffff4fd0);
        neon.noteRadius = 5.0f; neon.glow = 0.9f; neon.shine = 0.25f; neon.depth = 0.2f;
        v.push_back (neon);

        Theme paper;
        paper.name = "Paper";
        paper.rowLight = c (0xfffbfaf7); paper.rowDark = c (0xfff1efe9); paper.rowRoot = c (0xffe6eef3); paper.rowLine = c (0xffe6e3db);
        paper.lineStep = c (0xffe4e1d8); paper.lineBeat = c (0xffcfcbc0); paper.lineBar = c (0xff8f8b80); paper.outside = c (0x28000000);
        paper.noteSoft = c (0xffa9cbe0); paper.noteHard = c (0xff2f86b8); paper.noteSelected = c (0xfff0883a); paper.noteText = c (0xff10181d); paper.noteEdge = c (0xff2b4f63); paper.ghost = c (0x30000000);
        paper.keyWhite = c (0xffffffff); paper.keyBlack = c (0xff33363a); paper.keyDown = c (0xff66b4dc); paper.keyText = c (0xff6a675f); paper.keyLine = c (0xffc9c6bd);
        paper.ruler = c (0xffefece4); paper.rulerText = c (0xff5d5a52); paper.loop = c (0xff2f86b8); paper.playhead = c (0xffd2342a); paper.cursor = c (0xffc76a12);
        paper.bar = c (0xffe9e6dd); paper.button = c (0xfff8f6f0); paper.buttonOn = c (0xffb9d9ea); paper.text = c (0xff26282b); paper.textDim = c (0xff66635b);
        paper.lane = c (0xfff6f4ee); paper.accent = c (0xff2f86b8);
        paper.noteRadius = 2.0f; paper.shine = 0.0f; paper.depth = 0.15f;
        v.push_back (paper);

        Theme tape;
        tape.name = "Tape";
        tape.rowLight = c (0xff3a2c22); tape.rowDark = c (0xff30241c); tape.rowRoot = c (0xff4a3524); tape.rowLine = c (0xff261c16);
        tape.lineStep = c (0xff443428); tape.lineBeat = c (0xff57432f); tape.lineBar = c (0xff8a6b45);
        tape.noteSoft = c (0xffb0683a); tape.noteHard = c (0xffffc46b); tape.noteSelected = c (0xfffff8ec); tape.noteText = c (0xff22150c); tape.noteEdge = c (0xff1c120b);
        tape.keyWhite = c (0xffefe3c8); tape.keyBlack = c (0xff2b1d14); tape.keyDown = c (0xffe08a3c); tape.keyText = c (0xff6b563c); tape.keyLine = c (0xffa8946f);
        tape.ruler = c (0xff2a1f18); tape.rulerText = c (0xffd2b88e); tape.loop = c (0xffe08a3c); tape.playhead = c (0xfff6ead0); tape.cursor = c (0xffff6a3a);
        tape.bar = c (0xff241a14); tape.button = c (0xff423127); tape.buttonOn = c (0xff8f4f20); tape.text = c (0xfff3e5c8); tape.textDim = c (0xffb59c78);
        tape.lane = c (0xff281d16); tape.accent = c (0xffe08a3c);
        tape.noteRadius = 2.0f; tape.shine = 0.55f; tape.depth = 0.8f;
        v.push_back (tape);

        Theme phosphor;
        phosphor.name = "Phosphor";
        phosphor.rowLight = c (0xff06110a); phosphor.rowDark = c (0xff040c07); phosphor.rowRoot = c (0xff0a1d10); phosphor.rowLine = c (0xff030905);
        phosphor.lineStep = c (0xff0a1a10); phosphor.lineBeat = c (0xff0f2a18); phosphor.lineBar = c (0xff1f5c34);
        phosphor.noteSoft = c (0xff1c7a3c); phosphor.noteHard = c (0xff5cff94); phosphor.noteSelected = c (0xffeafff0); phosphor.noteText = c (0xff021006); phosphor.noteEdge = c (0xff02140a); phosphor.ghost = c (0x3050ff90);
        phosphor.keyWhite = c (0xff123a20); phosphor.keyBlack = c (0xff030a05); phosphor.keyDown = c (0xff5cff94); phosphor.keyText = c (0xff7ee6a0); phosphor.keyLine = c (0xff051509);
        phosphor.ruler = c (0xff040c07); phosphor.rulerText = c (0xff58c77c); phosphor.loop = c (0xff3fe078); phosphor.playhead = c (0xffeafff0); phosphor.cursor = c (0xffffd75c);
        phosphor.bar = c (0xff040c07); phosphor.button = c (0xff0b2013); phosphor.buttonOn = c (0xff17582e); phosphor.text = c (0xffb5ffcb); phosphor.textDim = c (0xff56a873);
        phosphor.lane = c (0xff040c07); phosphor.accent = c (0xff3fe078);
        phosphor.noteRadius = 1.0f; phosphor.glow = 0.7f; phosphor.shine = 0.0f; phosphor.depth = 0.0f;
        v.push_back (phosphor);
        return v;
    }();
    return all;
}

Theme Theme::preset (const juce::String& wanted)
{
    for (const auto& t : presets()) if (t.name == wanted) return t;
    return presets().front();
}

} // namespace med
