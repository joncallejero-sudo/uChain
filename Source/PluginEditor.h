#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

//==============================================================================
class UChainLookAndFeel : public juce::LookAndFeel_V4
{
public:
    UChainLookAndFeel();

    juce::Colour accent { 0xff9d5cff };

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
};

//==============================================================================
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
          const juce::String& title, const juce::String& tooltip);
    void resized() override;

    juce::Slider slider;
    juce::Label label;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
class MeterPanel : public juce::Component
{
public:
    void paint (juce::Graphics&) override;

    float in = -100.0f, out = -100.0f, gr = 0.0f, deess = 0.0f, gate = 0.0f;
    float autoGain = 0.0f, noise = -100.0f;
    bool autoGainOn = true;
    juce::Colour accent { 0xff9d5cff };

private:
    void drawBar (juce::Graphics&, juce::Rectangle<float> r, float norm, juce::Colour c, bool fromTop, const juce::String& name, const juce::String& value);
};

//==============================================================================
class UChainAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit UChainAudioProcessorEditor (UChainAudioProcessor&);
    ~UChainAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectStyle (int index);
    int currentStyle() const;

    UChainAudioProcessor& proc;
    UChainLookAndFeel lnf;
    juce::TooltipWindow tooltipWindow { this, 500 };

    juce::ComboBox presetBox;
    std::array<juce::TextButton, 4> styleButtons;

    Knob rescue, gate, deess, punch, warmth, air, width, delay, reverb, input, output, mix;

    juce::ComboBox syncBox;
    juce::ToggleButton autoGainButton { "AUTO GAIN" }, limiterButton { "LIMIT" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> syncAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAttachment, limiterAttachment;

    MeterPanel meters;

    juce::Rectangle<int> cleanSection, toneSection, spaceSection, levelSection;
    int shownStyle = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UChainAudioProcessorEditor)
};
