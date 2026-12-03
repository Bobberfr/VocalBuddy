#include "PluginEditor.h"
#include <cmath>

// order: TUNE, SPEED, COMPRESS, DISTORT, BASS, TREBLE, REVERB, OUTPUT
static const char* kIds[8]   = { "tune", "speed", "compress", "distort", "bass", "treble", "reverb", "output" };
static const char* kNames[8] = { "TUNE", "SPEED", "COMPRESS", "DISTORT", "BASS", "TREBLE", "REVERB", "OUTPUT" };
static const juce::uint32 kColours[8] = { 0xffff6fb5, 0xff26c6da, 0xffff9f43, 0xffb06cff,
                                          0xff4fc3f7, 0xffffd54f, 0xff9fa8da, 0xff66e08a };

VocalBuddyEditor::VocalBuddyEditor (VocalBuddyProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    makeFace();

    for (int i = 0; i < kNum; ++i)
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

    keyLabel.setText ("KEY", juce::dontSendNotification);
    scaleLabel.setText ("SCALE", juce::dontSendNotification);
    for (auto* l : { &keyLabel, &scaleLabel })
    {
        l->setColour (juce::Label::textColourId, juce::Colour (kColours[0]));
        addAndMakeVisible (l);
    }

    for (auto* box : { &keyBox, &scaleBox })
    {
        box->setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1e1e2c));
        box->setColour (juce::ComboBox::textColourId, juce::Colours::white);
        box->setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff2b2b3d));
        box->setColour (juce::ComboBox::arrowColourId, juce::Colour (kColours[0]));
        addAndMakeVisible (box);
    }

    keyBox.addItemList (proc.apvts.getParameter ("key")->getAllValueStrings(), 1);
    scaleBox.addItemList (proc.apvts.getParameter ("scale")->getAllValueStrings(), 1);

    keyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc.apvts, "key", keyBox);
    scaleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc.apvts, "scale", scaleBox);

    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.addItemList (VocalBuddyProcessor::getPresetNames(), 1);
    presetBox.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1e1e2c));
    presetBox.setColour (juce::ComboBox::textColourId, juce::Colours::white);
    presetBox.setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff2b2b3d));
    presetBox.setColour (juce::ComboBox::arrowColourId, juce::Colour (kColours[1]));
    presetBox.onChange = [this]()
    {
        const int id = presetBox.getSelectedId();
        if (id > 0)
        {
            proc.applyPreset (id - 1);
            presetBox.setSelectedId (0, juce::dontSendNotification);
        }
    };
    addAndMakeVisible (presetBox);

    setSize (1040, 400);
    startTimerHz (30);
}

void VocalBuddyEditor::timerCallback()
{
    const double v = knobs[1].slider.getValue() / 100.0;
    speedPhase += juce::MathConstants<double>::twoPi * (0.3 + 3.5 * v) / 30.0;
    repaint();
}

void VocalBuddyEditor::resized()
{
    keyLabel.setBounds (14, 10, 36, 22);
    keyBox.setBounds (50, 8, 64, 26);
    scaleLabel.setBounds (128, 10, 52, 22);
    scaleBox.setBounds (182, 8, 130, 26);
    presetBox.setBounds (getWidth() - 164, 8, 150, 26);

    auto area = getLocalBounds().reduced (14);
    area.removeFromTop (44);
    const int w = area.getWidth() / kNum;

    for (int i = 0; i < kNum; ++i)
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

    for (int i = 0; i < kNum; ++i)
    {
        auto b = stage[i].toFloat();
        g.setColour (juce::Colour (0xff1e1e2c));
        g.fillRoundedRectangle (b, 12.0f);

        const float v = (float) (knobs[i].slider.getValue() / 100.0);

        switch (i)
        {
            case 0: drawWobbleNote (g, b, v, t); break;
            case 1: drawSpeedBall  (g, b, v);    break;
            case 2: drawHammerGuy  (g, b, v, t); break;
            case 3: drawPixelGuy   (g, b, v);    break;
            case 4: drawSpeaker    (g, b, v, t); break;
            case 5: drawSparkles   (g, b, v, t); break;
            case 6: drawRipples    (g, b, v, t); break;
            default: drawBars      (g, b, v);    break;
        }
    }
}

// ---------------- characters ----------------

// TUNE: a note rolls along a wobbly line. The more tune, the straighter the line.
void VocalBuddyEditor::drawWobbleNote (juce::Graphics& g, juce::Rectangle<float> b, float v, double t)
{
    const float left = b.getX() + 14.0f;
    const float right = b.getRight() - 14.0f;
    const float y0 = b.getCentreY();
    const float amp = (1.0f - v) * 18.0f;
    const float tt = (float) t;

    g.setColour (juce::Colour (0xff2b2b3d));
    for (int k = -1; k <= 1; ++k)
        g.drawLine (left, y0 + (float) k * 22.0f, right, y0 + (float) k * 22.0f, 1.0f);

    juce::Path p;
    bool first = true;
    for (float x = left; x <= right; x += 3.0f)
    {
        const float y = y0 + amp * std::sin ((x - left) * 0.09f + tt * 5.0f);
        if (first) { p.startNewSubPath (x, y); first = false; }
        else       { p.lineTo (x, y); }
    }
    g.setColour (juce::Colour (kColours[0]).withAlpha (0.5f));
    g.strokePath (p, juce::PathStrokeType (2.5f));

    const float frac = (float) std::fmod (t * 0.4, 1.0);
    const float bx = left + frac * (right - left);
    const float by = y0 + amp * std::sin ((bx - left) * 0.09f + tt * 5.0f);
    g.setColour (juce::Colour (kColours[0]));
    g.fillEllipse (bx - 7.0f, by - 7.0f, 14.0f, 14.0f);
}

// SPEED: a ball bounces side to side faster as you turn it up.
void VocalBuddyEditor::drawSpeedBall (juce::Graphics& g, juce::Rectangle<float> b, float v)
{
    const float left = b.getX() + 20.0f;
    const float right = b.getRight() - 20.0f;
    const float y0 = b.getCentreY();

    g.setColour (juce::Colour (0xff2b2b3d));
    g.drawLine (left, y0, right, y0, 3.0f);

    for (int k = 3; k >= 0; --k)
    {
        const double ph = speedPhase - (double) k * 0.25 * (0.3 + 2.0 * (double) v);
        const float p = 0.5f + 0.5f * (float) std::sin (ph);
        const float bx = left + p * (right - left);
        const float size = k == 0 ? 16.0f : 12.0f;

        g.setColour (juce::Colour (kColours[1]).withAlpha (k == 0 ? 1.0f : 0.4f / (float) k));
        g.fillEllipse (bx - size / 2.0f, y0 - size / 2.0f, size, size);
    }
}

void VocalBuddyEditor::drawHammerGuy (juce::Graphics& g, juce::Rectangle<float> b, float v, double t)
{
    const float cx = b.getCentreX();
    const float ground = b.getBottom() - 8.0f;
    const float h = 56.0f * (1.0f - 0.65f * v);   // gets squished
    const float w = 50.0f * (1.0f + 0.6f * v);    // and wider

    juce::Rectangle<float> body (cx - w / 2.0f, ground - h, w, h);
    g.setColour (juce::Colour (kColours[2]));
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

    gi.setColour (juce::Colour (kColours[3]));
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

    g.setColour (juce::Colour (kColours[4]));
    g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c));
    g.setColour (juce::Colour (0xff15151f));
    g.fillEllipse (juce::Rectangle<float> (r * 0.7f, r * 0.7f).withCentre (c));
}

void VocalBuddyEditor::drawSparkles (juce::Graphics& g, juce::Rectangle<float> b, float v, double t)
{
    g.setColour (juce::Colour (kColours[5]).withAlpha (0.35f));
    {
        juce::Path p;
        p.addStar (b.getCentre(), 4, 4.0f, 14.0f);
        g.fillPath (p);
    }

    const int count = (int) std::round (v * 8.0f);
    const int w = juce::jmax (1, (int) b.getWidth() - 40);
    const int h = juce::jmax (1, (int) b.getHeight() - 40);

    for (int k = 0; k < count; ++k)
    {
        const float x = b.getX() + 20.0f + (float) ((k * 37) % w);
        const float y = b.getY() + 16.0f + (float) ((k * 53) % h);
        const float r = 5.0f + 7.0f * (0.5f + 0.5f * (float) std::sin (t * 4.0 + k));

        juce::Path p;
        p.addStar ({ x, y }, 4, r * 0.3f, r);
        g.setColour (juce::Colour (kColours[5]));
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
        g.setColour (lit ? juce::Colour (kColours[7]) : juce::Colour (0xff2b2b3d));
        g.fillRoundedRectangle (x0 + (float) k * (barW + gapW), ground - h, barW, h, 4.0f);
    }
}

// REVERB: a glowing dot sends out echo rings. More reverb = bigger, longer-lasting rings.
void VocalBuddyEditor::drawRipples (juce::Graphics& g, juce::Rectangle<float> b, float v, double t)
{
    const auto c = b.getCentre();

    for (int k = 0; k < 4; ++k)
    {
        const float phase = (float) std::fmod (t * 0.5 + (double) k * 0.25, 1.0);
        const float radius = phase * (18.0f + 52.0f * v);
        const float alpha = (1.0f - phase) * v;

        if (alpha < 0.02f)
            continue;

        g.setColour (juce::Colour (kColours[6]).withAlpha (alpha));
        g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c), 3.0f);
    }

    g.setColour (juce::Colour (kColours[6]));
    g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (c));
}
