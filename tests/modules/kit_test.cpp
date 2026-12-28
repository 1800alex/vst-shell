#include <rendered_ui/rendered_ui.h>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

using Catch::Approx;

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    return Catch::Session().run (argc, argv);
}

namespace
{
juce::MemoryBlock png (const juce::Image& im)
{
    juce::MemoryOutputStream out;
    juce::PNGImageFormat().writeImageToStream (im, out);
    return out.getMemoryBlock();
}

/** Two 4x4 frames: opaque mid grey and transparent; light with one pixel lit in frame 0 and none in frame 1. */
rui::Kit::Source tiny (int* reads = nullptr)
{
    juce::Image base (juce::Image::ARGB, 8, 4, true, juce::SoftwareImageType()), light (juce::Image::RGB, 8, 4, true, juce::SoftwareImageType());
    base.clear ({ 0, 0, 4, 4 }, juce::Colour (0xff808080));
    light.setPixelAt (1, 2, juce::Colours::white);
    std::map<juce::String, juce::MemoryBlock> files { { "t.png", png (base) }, { "t.light.png", png (light) } };
    const juce::String json = R"({"name":"t","type":"led","scale":2,"layers":{
        "base":{"kind":"base","file":"t.png","width":4,"height":4,"frames":2,"cols":2},
        "light":{"kind":"light","file":"t.light.png","peak":2.0,"width":4,"height":4,"frames":2,"cols":2}}})";
    files["t.json"] = juce::MemoryBlock (json.toRawUTF8(), json.getNumBytesAsUTF8());
    files["broken.json"] = juce::MemoryBlock (json.replace ("t.png", "gone.png").toRawUTF8(), json.replace ("t.png", "gone.png").getNumBytesAsUTF8());
    return [files, reads] (const juce::String& n) { if (reads != nullptr) ++*reads; const auto it = files.find (n); return it == files.end() ? juce::MemoryBlock() : it->second; };
}

juce::PixelARGB raw (const juce::Image& im, int x, int y)
{
    const juce::Image::BitmapData d (im, juce::Image::BitmapData::readOnly);
    return *reinterpret_cast<const juce::PixelARGB*> (d.getPixelPointer (x, y));
}
}

TEST_CASE ("kit loads an item once, and says so when it can't")
{
    int reads = 0;
    rui::Kit kit (tiny (&reads));
    const auto item = kit.get ("t");
    REQUIRE (item != nullptr);
    CHECK (item->naturalSize() == juce::Point<float> (2.0f, 2.0f));
    CHECK (item->layer ("light")->lit[0] == juce::Rectangle<int> (1, 2, 1, 1));
    CHECK (item->layer ("light")->lit[1].isEmpty());
    const int before = reads;
    CHECK (kit.get ("t") == item);
    CHECK (reads == before);
    kit.clear();
    CHECK (kit.get ("t") != item);
    CHECK (kit.get ("nothing") == nullptr);
    CHECK (kit.get ("broken") == nullptr);
}

TEST_CASE ("light adds up, takes the tint, and leaves the rest alone")
{
    rui::Kit kit (tiny());
    const auto item = kit.get ("t");
    const auto& light = *item->layer ("light");
    const auto red = [&] (std::vector<float> gains)
    {
        rui::Canvas c (4, 4);
        c.drawBase (item->base(), 0);
        for (float g : gains) c.addLight (light, 0, juce::Colour (0xffff0000), g);
        return c.resolve (0.0f);
    };
    CHECK (raw (red ({ 0.1f, 0.2f }), 1, 2).getRed() == raw (red ({ 0.3f }), 1, 2).getRed());
    // grey 128 is 0.216 linear, plus 0.3 x peak 2 = 0.816, which is sRGB 233
    CHECK ((int) raw (red ({ 0.3f }), 1, 2).getRed() == Approx (233).margin (1));
    CHECK (raw (red ({ 0.3f }), 1, 2).getGreen() == 128);
    CHECK (raw (red ({ 0.3f }), 0, 0).getRed() == 128);
    // beyond what red can show it burns towards white
    CHECK (raw (red ({ 2.0f }), 1, 2).getGreen() > 200);
}

TEST_CASE ("a glow lights up whatever lies behind the control, and never wraps round")
{
    rui::Kit kit (tiny());
    const auto item = kit.get ("t");
    for (float gain : { 0.02f, 0.05f, 0.3f, 1.0f, 5.0f })
        for (auto format : { juce::Image::ARGB, juce::Image::RGB })
            for (auto behind : { 0xff000000, 0xff404040, 0xffc0c0c0, 0xffffffff })
                for (float scale : { 1.0f, 0.5f })
                {
                    INFO ("gain " << gain << " format " << (int) format << " behind " << (behind & 255) << " scale " << scale);
                    rui::Canvas c (4, 4);
                    c.drawBase (item->base(), 1);       // the transparent frame
                    c.addLight (*item->layer ("light"), 0, juce::Colour (0xff2060ff), gain);
                    const auto glow = c.resolve();
                    const auto p = raw (glow, 1, 2);
                    // valid premultiplied colour: anything else is up to the renderer (JUCE 9 overflows, 8 clamps)
                    CHECK (p.getAlpha() == juce::jmax (p.getRed(), p.getGreen(), p.getBlue()));
                    CHECK (p.getBlue() > 30);

                    juce::Image back (format, 4, 4, true, juce::SoftwareImageType());
                    juce::Graphics g (back);
                    g.fillAll (juce::Colour (behind));
                    const auto one = rui::shrink (glow.getClippedImage ({ 1, 2, 1, 1 }).createCopy(), 4, 4);
                    g.drawImageTransformed (one, juce::AffineTransform::scale (scale));
                    const auto lit = back.getPixelAt (0, 0);
                    CHECK ((int) lit.getBlue() >= (int) (behind & 255) - 2);                         // brighter in its colour
                    CHECK ((int) lit.getBlue() == Approx (p.getBlue() + (behind & 255) * (255 - p.getAlpha()) / 255.0).margin (2));
                    CHECK ((int) lit.getRed() == Approx (p.getRed() + (behind & 255) * (255 - p.getAlpha()) / 255.0).margin (2));
                }
}

TEST_CASE ("shrink averages every source pixel")
{
    juce::Image im (juce::Image::ARGB, 6, 6, true, juce::SoftwareImageType());
    {
        juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < 6; ++y)
            for (int x = 0; x < 6; ++x)
                reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y))->setARGB (90, x % 3 == 0 ? 90 : 0, 30, 0);
    }
    const auto small = rui::shrink (im, 2, 2);
    for (int i = 0; i < 4; ++i)
    {
        CHECK (raw (small, i % 2, i / 2).getRed() == 30);
        CHECK (raw (small, i % 2, i / 2).getGreen() == 30);
        CHECK (raw (small, i % 2, i / 2).getAlpha() == 90);
    }
    const auto big = rui::shrink (im, 12, 12);
    CHECK (raw (big, 11, 11).getGreen() == 30);
}

TEST_CASE ("nine-slice keeps corners and stretches the middle")
{
    juce::Image im (juce::Image::ARGB, 10, 10, true, juce::SoftwareImageType());
    im.clear (im.getBounds(), juce::Colours::blue);
    im.clear ({ 2, 2, 6, 6 }, juce::Colours::red);
    const auto out = rui::nineSlice (im, 40, 20, { 2, 2, 2, 2 }, 1.0f);
    CHECK (out.getPixelAt (1, 10) == juce::Colours::blue);
    CHECK (out.getPixelAt (2, 2) == juce::Colours::red);
    CHECK (out.getPixelAt (37, 17) == juce::Colours::red);
    CHECK (out.getPixelAt (38, 10) == juce::Colours::blue);
}

TEST_CASE ("knob frames cover the travel")
{
    CHECK (rui::Knob::frameFor (0.0, 128) == 0);
    CHECK (rui::Knob::frameFor (0.5, 129) == 64);
    CHECK (rui::Knob::frameFor (1.0, 128) == 127);
    CHECK (rui::Knob::frameFor (1.7, 128) == 127);
}

TEST_CASE ("segment text is right-aligned and points share a digit")
{
    using D = rui::Digits;
    CHECK (D::layoutSegments ("-6.0", 4) == std::vector<int> { 0, D::segmentsFor ('-'), D::segmentsFor ('6') | 128, D::segmentsFor ('0') });
    CHECK (D::layoutSegments ("12345", 3) == std::vector<int> { D::segmentsFor ('3'), D::segmentsFor ('4'), D::segmentsFor ('5') });
    CHECK (D::layoutSegments (".5", 2) == std::vector<int> { 128, D::segmentsFor ('5') });
    CHECK (D::segmentsFor ('8') == 127);
    CHECK (D::segmentsFor ('?') == 0);
}

TEST_CASE ("VU needle follows the scale and the ballistics standard")
{
    CHECK (rui::VuMeter::positionFor (3.0f) == Approx (1.0f));
    CHECK (rui::VuMeter::positionFor (0.0f) == Approx (0.7079f).margin (0.001));
    CHECK (rui::VuMeter::positionFor (-100.0f) < 0.001f);

    // IEC 60268-17: from rest to 99% of 0 VU in 300 ms (+-10%), then 1 to 1.5% too far
    for (double frame : { 1.0 / 60.0, 1.0 / 144.0 })
    {
        rui::Kit none ([] (const juce::String&) { return juce::MemoryBlock(); });
        rui::VuMeter meter (none);
        meter.setLevel (0.0f);
        const float goal = rui::VuMeter::positionFor (0.0f);
        double t = 0.0, reached = 0.0;
        float top = 0.0f;
        for (; t < 1.0; t += frame)
        {
            meter.advance (frame);
            if (reached == 0.0 && meter.getPosition() >= 0.99f * goal) reached = t + frame;
            top = juce::jmax (top, meter.getPosition());
        }
        CHECK (reached == Approx (0.3).margin (0.03));
        CHECK (top / goal > 1.009f);
        CHECK (top / goal < 1.016f);
    }
}

// ---- the real assets

TEST_CASE ("every rendered item loads and every control finds what it needs", "[assets]")
{
    const auto dir = rui::Kit::findFolder();             // put there by st_add_rendered_kit()
    rui::Kit kit (rui::Kit::folder (dir));
    const auto files = dir.findChildFiles (juce::File::findFiles, false, "*.json");
    REQUIRE (files.size() >= 28);
    for (const auto& f : files)
    {
        INFO (f.getFileName());
        const auto item = kit.get (f.getFileNameWithoutExtension());
        REQUIRE (item != nullptr);
        const auto lit = item->layer ("light");
        for (int i = 0; lit != nullptr && i < lit->frames; ++i)
        {
            INFO ("light frame " << i);
            CHECK (lit->lit[(size_t) i].isEmpty() == (item->number ("ring", 0.0f) > 0.0f && i == 0));
        }
        if (item->type == "knob")     CHECK (item->base().frames == 128);
        if (item->type == "segments") CHECK (lit->frames == 8);
        if (item->type == "digits")   CHECK (lit->frames == item->meta["digits"].toString().length());
        if (item->type == "display")  CHECK (item->layer ("glass") != nullptr);
    }
}

TEST_CASE ("the kit is found in a bundle, next to a program, or not at all")
{
    const juce::TemporaryFile temp ("kit");
    const auto root = temp.getFile();
    const auto exe = root.getChildFile ("My Plugin.vst3/Contents/x86_64-linux/My Plugin.so");
    REQUIRE (exe.create().wasOk());
    CHECK (rui::Kit::findFolder (exe) == juce::File());
    const auto beside = exe.getSiblingFile ("kit"), bundled = root.getChildFile ("My Plugin.vst3/Contents/Resources/kit");
    REQUIRE (beside.createDirectory().wasOk());
    CHECK (rui::Kit::findFolder (exe) == beside);
    REQUIRE (bundled.createDirectory().wasOk());
    CHECK (rui::Kit::findFolder (exe) == bundled);
    root.deleteRecursively();
}
