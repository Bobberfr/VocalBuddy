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

// Current knob values, each scaled to 0..1
struct MonsterVals
{
    float tune = 0.0f, speed = 0.4f;
    float comp = 0.3f, dist = 0.0f, crush = 0.0f, bits = 0.4f, rate = 0.4f;
    float bass = 0.5f, treble = 0.5f, reverb = 0.0f;
    float delay = 0.0f, echo = 0.4f, fb = 0.4f, mix = 1.0f, out = 0.5f, gate = 0.0f;
};

// Values the monster needs each frame
struct MonsterPose
{
    float out = 0.5f, dist = 0.0f, tune = 0.0f, speed = 0.4f;
    float bass = 0.5f, treble = 0.5f, beat = 0.0f;
    float lock = 0.0f, wander = 0.0f, tilt = 0.0f;
    bool  xEyes = false;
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
    void buildBackdrop();
    void drawAutoPitchPanel (juce::Graphics& g);
    void renderMonster (juce::Graphics& g, double t, const MonsterPose& p);
    void paintMonster  (juce::Graphics& g, juce::Rectangle<float> dest, double t,
                        const MonsterPose& p, float goo, const MonsterVals& v);
    void drawChamber   (juce::Graphics& g, juce::Rectangle<float> area, float s, float beat,
                        float bass, float treble, double t, float highRatio, float bandLevel);
    void drawPress     (juce::Graphics& g, juce::Rectangle<float> area, float bottomY, float s);
    void drawGoo       (juce::Graphics& g, float goo);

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
    juce::Image monsterImg;
    juce::Image backdrop;

    // AUTOPITCH controls and its scrolling pitch trace
    juce::Slider apKnobs[3];
    juce::Label apLabels[3];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> apAtt[3];
    juce::ToggleButton apOnBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> apOnAtt;
    std::array<float, 120> apTrace {};
    std::array<float, 120> apTraceTarget {};
    int apTraceHead = 0;          // cached static background (grid, glow, vignette, scanlines)
    int frameCount = 0;
    float smoothLow = 0.0f, smoothHigh = 0.0f, smoothLevel = 0.0f;

    juce::ComboBox keyBox, scaleBox, presetBox;
    juce::Label keyLabel, scaleLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalBuddyEditor)
};
