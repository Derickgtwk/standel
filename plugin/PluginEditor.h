#pragma once

#include "PluginProcessor.h"

// Editor drawn after the front panel of the 1950s Standel 25L15: green
// hammertone tray with gold walls and gold silkscreen, black chicken-head
// knobs, chrome bat toggle, ribbed aluminium trim and silver-fleck tolex.
// Everything is drawn procedurally (no bitmaps) so it stays sharp at any size.

namespace standel_ui
{
struct Fonts
{
    juce::Typeface::Ptr label, script;
    static Fonts& get();
};

class PanelLook final : public juce::LookAndFeel_V4
{
public:
    PanelLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip,
                     const juce::Rectangle<float>& body) override;
    juce::Font getSliderPopupFont (juce::Slider&) override;
    int getSliderPopupPlacement (juce::Slider&) override;
};

// Big black chicken-head knob (main panel) or small chrome knob (utility plate)
class Knob final : public juce::Slider
{
public:
    enum Style { chickenHead, smallChrome, selector };
    Knob (Style s) : style (s) {}
    Style style;
    juce::String getTextFromValue (double v) override;
    std::function<juce::String (double)> formatter;
};

// Chrome bat-handle toggle
class Toggle final : public juce::ToggleButton
{
public:
    explicit Toggle (bool small) : isSmall (small) {}
    bool isSmall;
};
} // namespace standel_ui

class StandelEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit StandelEditor (StandelProcessor&);
    ~StandelEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseW = 1200, baseH = 712;

private:
    void timerCallback() override;

    StandelProcessor& proc;
    standel_ui::PanelLook look;

    standel_ui::Knob volume { standel_ui::Knob::chickenHead }, treble { standel_ui::Knob::chickenHead },
        bass { standel_ui::Knob::chickenHead }, contour { standel_ui::Knob::chickenHead },
        hiCut { standel_ui::Knob::chickenHead };
    standel_ui::Knob inGain { standel_ui::Knob::smallChrome }, outGain { standel_ui::Knob::smallChrome };
    standel_ui::Knob quality { standel_ui::Knob::selector };
    standel_ui::Toggle power { false }, load { true };

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SA>> sliderAtt;
    std::vector<std::unique_ptr<BA>> buttonAtt;

    juce::Image background;
    float backgroundScale = 0.0f;
    bool needsRender = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StandelEditor)
};
