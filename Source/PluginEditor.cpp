#include "PluginEditor.h"
#include <cmath>

static const char* kIds[5]   = { "compress", "distort", "bass", "treble", "output" };
static const char* kNames[5] = { "COMPRESS", "DISTORT", "BASS", "TREBLE", "OUTPUT" };
static const juce::uint32 kColours[5] = { 0xffff9f43, 0xffb06cff, 0xff4fc3f7, 0xffffd54f, 0xff66e08a };

VocalBuddyEditor::VocalBuddyEditor (VocalBuddyProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    makeFace();

    for (int i = 0; i < 5; ++i)
    {
        auto& k = knobs[i];

        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 20);
        k.slider.setNumDecimalPlacesToDisplay (0);
        k.slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (kColours[i]));
        k.slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff2b2b3d));
        k.slider.setColour (juce::Slider::thumbColourId, juce::Colours::white);
        k.slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
        k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (k.slider);

        k.label.setText (kNames[i], juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setColour (juce::Label::textColourId, juce::Colour (kColours[i]));
        addAndMakeVisible (k.label);

        k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            proc.apvts, kIds[i], k.slider);
    }

    setSize (740, 380);
    startTimerHz (30);
}

void VocalBuddyEditor::resized()
{
    auto area = getLocalBounds().reduced (14);
    area.removeFromTop (40);
    const int w = area.getWidth() / 5;

    for (int i = 0; i < 5; ++i)
    {
        auto col = area.removeFromLeft (w).reduced (6);
        stage[i] = col.removeFromTop (150);
        knobs[i].label.setBounds (col.removeFromTop (24));
        knobs[i].slider.setBounds (col);
    }
}

void VocalBuddyEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff15151f));

    g.setColour (juce::Colours::white);
    g.setFont (24.0f);
    g.drawText ("VOCAL BUDDY", 0, 8, getWidth(), 30, juce::Justification::centred);

    const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;

    for (int i = 0; i < 5; ++i)
    {
        auto b = stage[i].toFloat();
        g.setColour (juce::Colour (0xff1e1e2c));
        g.fillRoundedRectangle (b, 12.0f);

        const float v = (float) (knobs[i].slider.getValue() / 100.0);

        switch (i)
        {
            case 0: drawHammerGuy (g, b, v, t); break;
            case 1: drawPixelGuy  (g, b, v);    break;
            case 2: drawSpeaker   (g, b, v, t); break;
            case 3: drawSparkles  (g, b, v, t); break;
            default: drawBars     (g, b, v);    break;
        }
    }
}

// ---------------- characters ----------------

void VocalBuddyEditor::drawHammerGuy (juce::Graphics& g, juce::Rectangle<float> b, float v, double t)
{
    const float cx = b.getCentreX();
    const float ground = b.getBottom() - 8.0f;
    const float h = 56.0f * (1.0f - 0.65f * v);   // gets squished
    const float w = 50.0f * (1.0f + 0.6f * v);    // and wider

    juce::Rectangle<float> body (cx - w / 2.0f, ground - h, w, h);
    g.setColour (juce::Colour (kColours[0]));
    g.fillRoundedRectangle (body, 12.0f);

    // eyes: dots at first, X eyes when really squashed
    const float eyeY = body.getY() + h * 0.38f;
    const float eyeDx = w * 0.2f;
    g.setColour (juce::Colours::black);

    if (v > 0.7f)
    {
        for (float s : { -1.0f, 1.0f })
        {
            const float ex = cx + s * eyeDx;
            g.drawLine (ex - 4, eyeY - 4, ex + 4, eyeY + 4, 2.0f);
            g.drawLine (ex - 4, eyeY + 4, ex + 4, eyeY - 4, 2.0f);
        }
    }
    else
    {
        g.fillEllipse (cx - eyeDx - 3, eyeY - 3, 6, 6);
        g.fillEllipse (cx + eyeDx - 3, eyeY - 3, 6, 6);
    }

    // mouth: open when relaxed, flat line when squished
    const float my = body.getY() + h * 0.72f;
    if (v < 0.4f)
        g.fillEllipse (cx - 5, my - 3, 10, 6);
    else
        g.drawLine (cx - 6, my, cx + 6, my, 2.0f);

    // hammer: gets closer and swings faster as v goes up
    const float swing = v > 0.01f
        ? 0.5f * (1.0f + (float) std::sin (t * (3.0 + 6.0 * v))) * 12.0f * v
        : 0.0f;
    const float gap = 4.0f + (1.0f - v) * 20.0f + swing;
    const float headBottom = body.getY() - gap;

    g.setColour (juce::Colour (0xff8d6e63));
    g.drawLine (cx, headBottom - 8.0f, cx + 34.0f, headBottom - 44.0f, 6.0f);

    g.setColour (juce::Colour (0xffb0bec5));
    g.fillRoundedRectangle (cx - 22.0f, headBottom - 16.0f, 44.0f, 16.0f, 3.0f);
}

void VocalBuddyEditor::makeFace()
{
    faceImage = juce::Image (juce::Image::ARGB, 64, 64, true);
    juce::Graphics gi (faceImage);

    gi.setColour (juce::Colour (kColours[1]));
    gi.fillRoundedRectangle (6.0f, 6.0f, 52.0f, 52.0f, 10.0f);

    gi.setColour (juce::Colours::white);
    gi.fillEllipse (17.0f, 20.0f, 12.0f, 12.0f);
    gi.fillEllipse (35.0f, 20.0f, 12.0f, 12.0f);

    gi.setColour (juce::Colours::black);
    gi.fillEllipse (21.0f, 24.0f, 5.0f, 5.0f);
    gi.fillEllipse (39.0f, 24.0f, 5.0f, 5.0f);

    juce::Path smile;
    smile.addCentredArc (32.0f, 38.0f, 12.0f, 8.0f, 0.0f,
                         juce::MathConstants<float>::pi * 0.7f,
                         juce::MathConstants<float>::pi * 1.3f, true);
    gi.strokePath (smile, juce::PathStrokeType (2.5f));
}

void VocalBuddyEditor::drawPixelGuy (juce::Graphics& g, juce::Rectangle<float> b, float v)
{
    const float size = 96.0f;
    auto area = juce::Rectangle<float> (size, size).withCentre (b.getCentre());

    // fewer pixels as the knob goes up: 64x64 down to about 5x5
    const int n = juce::jlimit (5, 64, (int) std::round (64.0f * (1.0f - 0.92f * v)));
    auto small = faceImage.rescaled (n, n, juce::Graphics::mediumResamplingQuality);
    const float cell = size / (float) n;

    for (int y = 0; y < n; ++y)
    {
        for (int x = 0; x < n; ++x)
        {
            auto c = small.getPixelAt (x, y);
            if (c.getAlpha() < 20)
                continue;

            g.setColour (c.interpolatedWith (juce::Colours::red, v * 0.35f));
            g.fillRect (area.getX() + (float) x * cell, area.getY() + (float) y * cell,
                        cell + 0.5f, cell + 0.5f);
        }
    }
}

void VocalBuddyEditor::drawSpeaker (juce::Graphics& g, juce::Rectangle<float> b, float v, double t)
{
    auto box = juce::Rectangle<float> (84.0f, 100.0f).withCentre (b.getCentre());
    g.setColour (juce::Colour (0xff2b2b3d));
    g.fillRoundedRectangle (box, 10.0f);

    const auto c = box.getCentre();
    const float pulse = 1.0f + 0.12f * v * (float) std::sin (t * 14.0);
    const float r = (12.0f + 22.0f * v) * pulse;

    g.setColour (juce::Colour (kColours[2]));
    g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c));
    g.setColour (juce::Colour (0xff15151f));
    g.fillEllipse (juce::Rectangle<float> (r * 0.7f, r * 0.7f).withCentre (c));
}

void VocalBuddyEditor::drawSparkles (juce::Graphics& g, juce::Rectangle<float> b, float v, double t)
{
    g.setColour (juce::Colour (kColours[3]).withAlpha (0.35f));
    {
        juce::Path p;
        p.addStar (b.getCentre(), 4, 4.0f, 14.0f);
        g.fillPath (p);
    }

    const int count = (int) std::round (v * 8.0f);
    const int w = (int) b.getWidth() - 40;
    const int h = (int) b.getHeight() - 40;

    for (int k = 0; k < count; ++k)
    {
        const float x = b.getX() + 20.0f + (float) ((k * 37) % w);
        const float y = b.getY() + 16.0f + (float) ((k * 53) % h);
        const float r = 5.0f + 7.0f * (0.5f + 0.5f * (float) std::sin (t * 4.0 + k));

        juce::Path p;
        p.addStar ({ x, y }, 4, r * 0.3f, r);
        g.setColour (juce::Colour (kColours[3]));
        g.fillPath (p);
    }
}

void VocalBuddyEditor::drawBars (juce::Graphics& g, juce::Rectangle<float> b, float v)
{
    const float barW = 14.0f, gapW = 8.0f;
    const float total = 5 * barW + 4 * gapW;
    const float x0 = b.getCentreX() - total / 2.0f;
    const float ground = b.getBottom() - 20.0f;

    for (int k = 0; k < 5; ++k)
    {
        const float h = 20.0f + 18.0f * (float) k;
        const bool lit = v * 5.0f > (float) k + 0.2f;
        g.setColour (lit ? juce::Colour (kColours[4]) : juce::Colour (0xff2b2b3d));
        g.fillRoundedRectangle (x0 + (float) k * (barW + gapW), ground - h, barW, h, 4.0f);
    }
}
