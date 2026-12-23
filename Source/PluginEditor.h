#pragma once
// Low Lock window: shiny black and neon red, same family as MIDI Clone and Breakdown Mute.
#include "PluginProcessor.h"

class NeonLook : public juce::LookAndFeel_V4
{
public:
    NeonLook();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
};

class AutoButton : public juce::Component
{
public:
    explicit AutoButton (LowLockProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    LowLockProcessor& proc;
};

class ScopeView : public juce::Component
{
public:
    explicit ScopeView (LowLockProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    LowLockProcessor& proc;
};

class DuckView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DuckView (LowLockProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (10.0f, 12.0f); }
    juce::Point<float> handle (int) const;     // 0 = depth + hold, 1 = curve, 2 = length
    int nearest (juce::Point<float>) const;
    void change (const char* id, double v);
    LowLockProcessor& proc;
    int hover = -1, drag = -1;
};

class LowLockEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LowLockEditor (LowLockProcessor&);
    ~LowLockEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    using APVTS = juce::AudioProcessorValueTreeState;
    void timerCallback() override;
    void knob (juce::Slider&, const char* id, const juce::String& suffix, int decimals);
    void toggle (juce::TextButton&, const char* id, const juce::String& tip);

    LowLockProcessor& proc;
    NeonLook look;
    AutoButton autoButton;
    ScopeView scope;
    DuckView duckView;
    juce::Slider delay, rotate, amount, length, hold, curve, split, gain;
    juce::TextButton flip { "FLIP" }, mono { "MONO SUB" }, autoPhase { "AUTO" }, autoDuck { "AUTO" }, autoLevel { "AUTO" };
    juce::TextButton bypass { "BYPASS" }, undo { "UNDO AUTO" }, reset { "RESET ALL" };
    juce::ComboBox trigger, range, type;
    juce::OwnedArray<APVTS::SliderAttachment> sliderLinks;
    juce::OwnedArray<APVTS::ButtonAttachment> buttonLinks;
    juce::OwnedArray<APVTS::ComboBoxAttachment> boxLinks;
    juce::Rectangle<int> top, autoArea, scopeArea, phaseArea, duckArea, levelArea, footer;
    juce::TooltipWindow tips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowLockEditor)
};
