#pragma once

#include "PluginProcessor.h"

class OpenRiderEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OpenRiderEditor(OpenRiderProcessor&);
    ~OpenRiderEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class KnobLook final : public juce::LookAndFeel_V4
    {
    public:
        void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    };

    void timerCallback() override;
    void drawTrace(juce::Graphics&, juce::Rectangle<float>) const;
    void drawMeter(juce::Graphics&, juce::Rectangle<float>, const juce::String&, float, juce::Colour, bool) const;

    OpenRiderProcessor& processor;
    KnobLook knobLook;
    juce::ComboBox targetMode, automation, envelope;
    juce::ToggleButton native { "Use track envelope" };
    juce::TextButton capture { "Arm envelope pass" };
    using SliderAttachment = OpenRiderProcessor::State::SliderAttachment;
    using ComboAttachment = OpenRiderProcessor::State::ComboBoxAttachment;
    using ButtonAttachment = OpenRiderProcessor::State::ButtonAttachment;
    std::array<juce::Slider, 7> sliders;
    std::array<juce::Label, 7> labels;
    std::array<std::unique_ptr<SliderAttachment>, 7> sliderAttachments;
    std::unique_ptr<ComboAttachment> targetAttachment, automationAttachment, envelopeAttachment;
    std::unique_ptr<ButtonAttachment> nativeAttachment;
    std::array<float, 180> history {};
    std::size_t writeIndex = 0;
    bool showReaper = false;
};
