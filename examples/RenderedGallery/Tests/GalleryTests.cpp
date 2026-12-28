// The plug-in as a whole: sound stays sane, state survives, every page opens, draws, and costs little when nothing moves.
//   RenderedGalleryTests                                    the tests
//   RenderedGalleryTests --snapshot DIR [name=value ...]    every page as a PNG at 2x; parameters, play=1, theme=Neon, lane=74, pedals=Vintage
#include "Editor.h"
#include "Pages.h"
#include "TestSignal.h"
#include <iostream>
#include <thread>

static int failures = 0;
#define CHECK(x) do { if (! (x)) { ++failures; std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; } } while (false)

static int snapshots (const juce::File& dir, const juce::StringArray& settings)
{
    GalleryProcessor p;
    for (const auto& a : settings)
    {
        const auto key = a.upToFirstOccurrenceOf ("=", false, false), v = a.fromFirstOccurrenceOf ("=", false, false);
        if (key == "theme") p.uiState.setProperty ("midiTheme", v, nullptr);
        else if (key == "pedals") p.uiState.setProperty ("pedalStyle", v, nullptr);
        else if (key == "lane") p.uiState.setProperty ("lane", v.getIntValue(), nullptr);
        else if (key == "play") p.playing = v.getIntValue() != 0;
        else if (auto* q = p.apvts.getParameter (key)) q->setValueNotifyingHost (q->convertTo0to1 (v.getFloatValue()));
        else { std::cerr << "unknown: " << a << "\n"; return 2; }
    }
    p.prepareToPlay (48000, 512);
    TestSignal signal;
    signal.run (p, 100);
    dir.createDirectory();
    for (int page = 0; page < GalleryEditor::pageNames().size(); ++page)
    {
        std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
        auto& editor = dynamic_cast<GalleryEditor&> (*e);
        editor.relayout();
        editor.showPage (page);
        for (int f = 0; f < 60; ++f) { signal.run (p, 2); editor.advance (1.0 / 60.0); }
        const auto file = dir.getChildFile (GalleryEditor::pageNames()[page].toLowerCase().replaceCharacter (' ', '-') + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        if (! out.openedOk() || ! juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f), out)) return 1;
        std::cout << file.getFullPathName() << "\n";
        p.editorBeingDeleted (e.get());
    }
    return 0;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::StringArray args (argv + 1, argc - 1);
    if (args.size() >= 2 && args[0] == "--snapshot")
    {
        auto settings = args;
        settings.removeRange (0, 2);
        return snapshots (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]), settings);
    }
    GalleryProcessor p;
    const auto set = [&p] (const char* id, float v) { auto& q = p.param (id); q.setValueNotifyingHost (q.convertTo0to1 (v)); };

    CHECK (! st::UpdateCheck::isEnabled());             // ST_UPDATE_CHECK=0
    CHECK (rui::Kit::findFolder().getChildFile ("knob_halo.json").existsAsFile());

    for (int size : { 1, 7, 64, 333, 2048 })
    {
        p.prepareToPlay (48000, size);
        set ("drive", 36.0f); set ("boost", 1.0f); set ("output", 0.0f);
        juce::AudioBuffer<float> b (2, size);
        juce::MidiBuffer midi;
        juce::Random r (3);
        for (int k = 0; k < 20; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < size; ++i) b.setSample (c, i, r.nextFloat() * 2 - 1);
            p.processBlock (b, midi);
            for (int c = 0; c < 2; ++c) { const float m = b.getMagnitude (c, 0, size); CHECK (std::isfinite (m) && m < 8.0f); }
        }
    }
    {   // power off = bit-exact bypass
        set ("power", 0.0f);
        juce::AudioBuffer<float> b (2, 64); juce::MidiBuffer midi;
        b.clear(); b.setSample (0, 5, 0.3f);
        p.processBlock (b, midi);
        CHECK (juce::exactlyEqual (b.getSample (0, 5), 0.3f) && juce::exactlyEqual (b.getSample (1, 5), 0.0f));
        set ("power", 1.0f);
    }
    {
        set ("drive", 7.5f);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        set ("drive", 30.0f);
        p.setStateInformation (state.getData(), (int) state.getSize());
        CHECK (std::abs (p.apvts.getRawParameterValue ("drive")->load() - 7.5f) < 0.02f);
    }

    {   // the clip plays, is undone in one list with the knobs, and comes back with the session
        p.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        const auto loudest = [&] (int blocks) { float m = 0; for (int i = 0; i < blocks; ++i) { b.clear(); p.processBlock (b, midi); m = juce::jmax (m, b.getMagnitude (0, 512)); } return m; };
        loudest (200);
        CHECK (loudest (20) < 1.0e-3f);
        p.playing = true;
        CHECK (loudest (100) > 0.05f);
        p.playing = false;
        loudest (300);
        CHECK (loudest (20) < 1.0e-3f);                 // nothing hangs
        p.audition (60, 100, 0); CHECK (loudest (20) > 0.01f);
        p.audition (60, 0, 0); loudest (300); CHECK (loudest (20) < 1.0e-3f);

        const auto before = med::encode (p.clip.get());
        p.clip.edit ("One more", [] (med::Content& c) { c.notes.push_back ({ 0, 0, 100, 100 }); });
        const auto after = med::encode (p.clip.get());
        CHECK (p.undoManager.getUndoDescription() == "One more");
        juce::MemoryBlock state;
        p.getStateInformation (state);
        p.undoLastStep();
        CHECK (med::encode (p.clip.get()) == before);
        p.redoLastStep();
        CHECK (med::encode (p.clip.get()) == after);
        p.undoLastStep();
        GalleryProcessor other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        CHECK (med::encode (other.clip.get()) == after);
        p.setStateInformation (state.getData(), (int) state.getSize());
        CHECK (med::encode (p.clip.get()) == after);

        GalleryProcessor third;                         // a host that restores on a thread of its own
        third.prepareToPlay (48000, 512);
        std::thread ([&] { third.setStateInformation (state.getData(), (int) state.getSize()); }).join();
        CHECK (third.takeSession());
        third.stateRestored();                          // (the message loop would call it)
        CHECK (med::encode (third.clip.get()) == after);

        // in the host's time: from bar 2 on, at its tempo, and round the loop
        struct Host : juce::AudioPlayHead { double ppq = 4.0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (true); i.setBpm (150.0); i.setPpqPosition (ppq); return i; } } host;
        third.setPlayHead (&host);
        third.loopOn = true; third.loopStart = 0.0; third.loopEnd = 8.0 * med::ppq;
        third.processBlock (b, midi);
        CHECK (std::abs (third.position - (4.0 + 512.0 / 48000.0 * 2.5) * med::ppq) < 0.01);
        CHECK (third.running);
        host.ppq = 21.0;
        third.processBlock (b, midi);
        CHECK (std::abs (third.position - (5.0 + 512.0 / 48000.0 * 2.5) * med::ppq) < 0.01);
        third.setPlayHead (nullptr);
        third.processBlock (b, midi);
        CHECK (! third.running);
    }

    {   // the pedals: each switch and the order are heard
        const auto render = [] (std::vector<std::pair<const char*, float>> values, const crv::Curve* curve = nullptr, juce::MidiBuffer midi = {})
        {
            GalleryProcessor q;
            q.setNonRealtime (true);                    // controllers arrive in the block
            for (const auto& [id, v] : values) { auto& x = q.param (id); x.setValueNotifyingHost (x.convertTo0to1 (v)); }
            if (curve != nullptr) q.setCurve (*curve);
            q.prepareToPlay (48000, 512);
            juce::AudioBuffer<float> b (2, 512), all (2, 512 * 250);
            for (int k = 0; k < 250; ++k)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const float t = (float) (k * 512 + i) / 48000.0f;
                    b.setSample (0, i, 0.3f * std::sin (1382.3f * t));
                    b.setSample (1, i, 0.2f * std::sin (2073.5f * t));
                }
                q.processBlock (b, midi);
                midi.clear();
                for (int c = 0; c < 2; ++c) all.copyFrom (c, k * 512, b, c, 0, 512);
            }
            return all;
        };
        const auto apart = [] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
        {
            float d = 0;
            for (int c = 0; c < 2; ++c) for (int i = 24000; i < a.getNumSamples(); ++i) d = juce::jmax (d, std::abs (a.getSample (c, i) - b.getSample (c, i)));
            return d;
        };
        const std::vector<std::pair<const char*, float>> base { { "drive", 24.0f }, { "tone", 60.0f }, { "width", 170.0f } };
        const auto with = [&] (const char* id, float v) { auto x = base; x.push_back ({ id, v }); return x; };
        const auto plain = render (base);
        CHECK (apart (plain, render (base)) < 1.0e-6f);
        for (const auto* id : { "driveOn", "widthOn", "toneOn" }) CHECK (apart (plain, render (with (id, 0.0f))) > 0.01f);
        CHECK (apart (plain, render (with ("order", 5.0f))) > 0.01f);        // the tone before the drive

        // a controller learnt for the drive switch: off at 0
        GalleryProcessor q;
        q.setNonRealtime (true);
        q.prepareToPlay (48000, 64);
        CHECK (q.acceptsMidi());
        q.midiLearn.learn ("driveOn");
        juce::AudioBuffer<float> b (2, 64);
        b.clear();
        juce::MidiBuffer cc;
        cc.addEvent (juce::MidiMessage::controllerEvent (1, 80, 0), 0);
        q.processBlock (b, cc);
        CHECK (q.apvts.getRawParameterValue ("driveOn")->load() < 0.5f);
        q.midiLearn.bind ("width", 81);                 // (tells the session, too)

        // the curve: heard only when it is on, one step to undo, saved with the session
        const crv::Curve up { { { 0, 0 }, { 1, 1 } } }, flat { { { 0, 0 }, { 1, 0 } } };
        auto on = base;
        on.push_back ({ "curveOn", 1.0f });
        on.push_back ({ "curveDepth", 24.0f });
        CHECK (apart (render (base, &up), plain) < 1.0e-6f);
        CHECK (apart (render (on, &flat), plain) < 1.0e-4f);
        CHECK (apart (render (on, &up), plain) > 0.01f);
        const auto was = q.getCurve();
        q.editCurve (was, up);
        CHECK (q.getCurve() == up);
        CHECK (q.undoManager.getUndoDescription() == "Curve");
        q.undoLastStep();
        CHECK (q.getCurve() == was);
        q.redoLastStep();
        CHECK (q.getCurve() == up);
        juce::MemoryBlock state;
        q.getStateInformation (state);
        GalleryProcessor r, thread;
        r.setStateInformation (state.getData(), (int) state.getSize());
        CHECK (crv::encode (r.getCurve()) == crv::encode (up));
        CHECK (r.midiLearn.controllerOf ("driveOn") == 80 && r.midiLearn.controllerOf ("width") == 81);
        std::thread ([&] { thread.setStateInformation (state.getData(), (int) state.getSize()); }).join();
        CHECK (thread.midiLearn.controllerOf ("driveOn") == 80);             // at once, for a render
        CHECK (thread.takeSession());
        thread.stateRestored();
        CHECK (crv::encode (thread.getCurve()) == crv::encode (up));

        // it goes round once a bar, also without the transport: at 100 bpm a bar is 2.4 s
        r.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> c (2, 512);
        juce::MidiBuffer none;
        const double from = r.curvePosition;
        for (int k = 0; k < 75; ++k) { c.clear(); r.processBlock (c, none); }
        const double moved = r.curvePosition - from;
        CHECK (std::abs (moved - std::floor (moved) - 75 * 512 / 48000.0 / 2.4) < 0.001);
    }

    p.prepareToPlay (48000, 512);
    TestSignal signal;
    signal.run (p, 60);
    for (int page = 0; page < GalleryEditor::pageNames().size(); ++page)
    {
        std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
        auto& editor = dynamic_cast<GalleryEditor&> (*e);
        editor.relayout();
        editor.showPage (page);
        const auto shot = [&]
        {
            const auto t = juce::Time::getMillisecondCounterHiRes();
            const auto im = editor.createComponentSnapshot (editor.getLocalBounds());
            return std::pair (im, juce::Time::getMillisecondCounterHiRes() - t);
        };
        for (int f = 0; f < 5; ++f) { signal.run (p, 2); editor.advance (1.0 / 60.0); }
        const auto [first, cold] = shot();
        double warm = 0.0;
        juce::Image last;
        for (int f = 0; f < 20; ++f)
        {
            signal.run (p, 2);
            editor.advance (1.0 / 60.0);
            auto [im, ms] = shot();
            warm += ms / 20.0;
            last = im;
        }
        std::cout << GalleryEditor::pageNames()[page] << ": first picture " << cold << " ms, then " << warm << " ms for the whole page while playing\n";
        CHECK (warm < 100.0);

        // turning a knob must show, on every page
        set ("drive", 30.0f);
        for (int f = 0; f < 5; ++f) editor.advance (1.0 / 60.0);
        const auto turned = shot().first;
        int different = 0;
        for (int y = 0; y < last.getHeight(); y += 2) for (int x = 0; x < last.getWidth() / 5; x += 2) different += last.getPixelAt (x, y) != turned.getPixelAt (x, y);
        CHECK (different > 200);
        // no control may have fallen back to the magenta "missing" frame
        int magenta = 0;
        for (int y = 0; y < last.getHeight(); ++y) for (int x = 0; x < last.getWidth(); ++x) { const auto c = last.getPixelAt (x, y); magenta += c.getRed() > 140 && c.getBlue() > 140 && c.getGreen() < 60 && std::abs (c.getRed() - c.getBlue()) < 6; }
        CHECK (magenta < 40);
        set ("drive", 7.5f);
        p.editorBeingDeleted (e.get());
    }
    {   // the pedals in every style: all different, none with a missing picture, and the last one is remembered
        const auto open = [&]
        {
            std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
            auto& editor = dynamic_cast<GalleryEditor&> (*e);
            editor.relayout();
            editor.showPage (GalleryEditor::pageNames().indexOf ("Pedals"));
            for (int f = 0; f < 3; ++f) editor.advance (1.0 / 60.0);
            const auto im = editor.createComponentSnapshot (editor.getLocalBounds());
            p.editorBeingDeleted (e.get());
            return im;
        };
        std::vector<juce::Image> seen;
        const juce::Rectangle<int> pedals (30, 140, 890, 480);
        for (const auto& name : pedalStyles())
        {
            p.uiState.setProperty ("pedalStyle", name, nullptr);
            const auto im = open();
            const auto apart = [&] (const juce::Image& other)
            {
                int n = 0;
                for (int y = pedals.getY(); y < pedals.getBottom(); y += 3) for (int x = pedals.getX(); x < pedals.getRight(); x += 3) n += im.getPixelAt (x, y) != other.getPixelAt (x, y);
                return n;
            };
            for (const auto& other : seen) CHECK (apart (other) > 5000);
            int magenta = 0;
            for (int y = 0; y < im.getHeight(); ++y) for (int x = 0; x < im.getWidth(); ++x) { const auto c = im.getPixelAt (x, y); magenta += c.getRed() > 140 && c.getBlue() > 140 && c.getGreen() < 60 && std::abs (c.getRed() - c.getBlue()) < 6; }
            CHECK (magenta < 40);
            seen.push_back (im);
        }
        CHECK (seen.size() == 6);
        p.uiState.removeProperty ("pedalStyle", nullptr);
    }
    std::cout << (failures == 0 ? "all passed\n" : "FAILURES\n");
    return failures == 0 ? 0 : 1;
}
