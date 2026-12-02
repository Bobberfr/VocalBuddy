#pragma once
#include "PluginProcessor.h"

class VocalBuddyEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit VocalBuddyEditor (VocalBuddyProcessor&);
    ~VocalBuddyEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { repaint(); }

    void makeFace();
    void drawHammerGuy (juce::Graphics&, juce::Rectangle<float>, float v, double t);
    void drawPixelGuy  (juce::Graphics&, juce::Rectangle<float>, float v);
    void drawSpeaker   (juce::Graphics&, juce::Rectangle<float>, float v, double t);
    void drawSparkles  (juce::Graphics&, juce::Rectangle<float>, float v, double t);
    void drawBars      (juce::Graphics&, juce::Rectangle<float>, float v);

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    VocalBuddyProcessor& proc;
    Knob knobs[5];
    juce::Rectangle<int> stage[5];
    juce::Image faceImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalBuddyEditor)
};
