#pragma once
#include "PluginProcessor.h"

// Glowing purple knobs
class PurpleLook : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (4.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        const auto c = bounds.getCentre();
        const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);
        const float angle = startAngle + pos * (endAngle - startAngle);
        const float arcR = radius - 3.0f;

        juce::Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colour (0xff2a1040));
        g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path val;
        val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (accent.withAlpha (0.25f));
        g.strokePath (val, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (val, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float bodyR = radius - 11.0f;
        g.setColour (juce::Colour (0xff12001f));
        g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (juce::Colour (0xff4a1a7a));
        g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.5f);

        juce::Path pointer;
        pointer.addRoundedRectangle (-1.5f, -bodyR + 3.0f, 3.0f, bodyR * 0.5f, 1.5f);
        pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (c.x, c.y));
        g.setColour (juce::Colours::white);
        g.fillPath (pointer);
    }
};

// Values that control how Miku is drawn each frame
struct MikuPose
{
    float sx = 1.0f, sy = 1.0f;   // squash (compress / crush)
    float scale = 1.0f;           // size (pitch: high = small, deep = big)
    float bob = 0.0f;             // vertical bounce (pitch, speed)
    float sway = 0.0f;            // twin-tail swing (speed)
    float lag = 0.0f;             // tails follow the sway a little late (spring)
    float armAng = 0.0f;          // arm wave (speed)
    float mouth = 0.0f;           // mouth open (output)
    float lock = 0.0f;            // 0 = wandering eyes, 1 = locked robot eyes (tune)
    float wander = 0.0f;
    float blush = 0.0f;
    float shake = 0.0f;           // horizontal jitter (distort)
    bool  xEyes = false;          // squashed too far
};

class VocalBuddyEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit VocalBuddyEditor (VocalBuddyProcessor&);
    ~VocalBuddyEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { ++frameCount; repaint(); }

    float norm (int i) const;
    void renderMiku (juce::Graphics& g, double t, const MikuPose& p);

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    static constexpr int kNum = 16;

    PurpleLook lnf;
    juce::TooltipWindow tip { this, 400 };

    VocalBuddyProcessor& proc;
    Knob knobs[kNum];
    juce::Rectangle<int> stage, panelL, panelR;
    juce::Image miku;
    int frameCount = 0;
    float tailLag = 0.0f;
    float displayLevel = 0.0f;

    juce::ComboBox keyBox, scaleBox, presetBox;
    juce::Label keyLabel, scaleLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalBuddyEditor)
};
