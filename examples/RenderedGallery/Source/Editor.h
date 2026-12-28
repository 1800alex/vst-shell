#pragma once
#include "Processor.h"
#include <rendered_ui/rendered_ui.h>

/** What every page gets once per display frame. */
struct Live
{
    double dt = 0.0;
    std::array<float, 2> peak {}, hold {}, vuDb { -100.0f, -100.0f };   // peak and hold: 0..1 of a -48..0 dB bar
    juce::Colour tint;
    float glow = 1.0f;
};

/** The rendered assets, shared by every instance in the process. */
struct SharedKit
{
    rui::Kit kit { rui::Kit::folder (rui::Kit::findFolder()) };
};

class Page : public juce::Component
{
public:
    virtual void advance (const Live&) {}
};

class GalleryEditor : public st::EditorBase
{
public:
    explicit GalleryEditor (GalleryProcessor&);
    ~GalleryEditor() override;

    static constexpr int designWidth = 1080, designHeight = 720;
    static const juce::StringArray& pageNames();

    void showPage (int);
    /** One display frame. The clock calls it; the screenshot tool does so by hand. */
    void advance (double dt);

private:
    void layout (juce::Rectangle<int> body) override;

    GalleryProcessor& proc;
    juce::SharedResourcePointer<SharedKit> shared;
    juce::OwnedArray<st::PillButton> tabs;
    std::unique_ptr<Page> page;
    Live live;
    st::FrameClock clock { *this, [this] (double dt) { advance (dt); } };
};
