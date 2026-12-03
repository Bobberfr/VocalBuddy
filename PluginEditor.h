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
    void timerCallback() override;

    void makeFace();
    void drawWobbleNote (juce::Graphics&, juce::Rectangle<float>, float v, double t);
    void drawSpeedBall  (juce::Graphics&, juce::Rectangle<float>, float v);
    void drawHammerGuy  (juce::Graphics&, juce::Rectangle<float>, float v, double t);
    void drawPixelGuy   (juce::Graphics&, juce::Rectangle<float>, float v);
    void drawSpeaker    (juce::Graphics&, juce::Rectangle<float>, float v, double t);
    void drawSparkles   (juce::Graphics&, juce::Rectangle<float>, float v, double t);
    void drawRipples    (juce::Graphics&, juce::Rectangle<float>, float v, double t);
    void drawBars       (juce::Graphics&, juce::Rectangle<float>, float v);

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    static constexpr int kNum = 8;

    VocalBuddyProcessor& proc;
    Knob knobs[kNum];
    juce::Rectangle<int> stage[kNum];
    juce::Image faceImage;
    double speedPhase = 0.0;

    juce::ComboBox keyBox, scaleBox, presetBox;
    juce::Label keyLabel, scaleLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalBuddyEditor)
};
