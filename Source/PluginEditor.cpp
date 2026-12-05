#include "PluginEditor.h"
#include <cmath>

// Knob order: left panel = 0-7, right panel = 8-15
static const char* kIds[16]   = { "tune", "speed", "pitch", "compress", "distort", "crush", "bits", "rate",
                                  "bass", "treble", "reverb", "delay", "echotime", "feedback", "mix", "output" };
static const char* kNames[16] = { "TUNE", "SPEED", "PITCH", "COMPRESS", "DISTORT", "CRUSH", "BIT DEPTH", "SAMPLE RATE",
                                  "BASS", "TREBLE", "REVERB", "DELAY", "ECHO TIME", "FEEDBACK", "DRY/WET", "OUTPUT" };
static const char* kTips[16] = {
    "AUTOTUNE: snaps your voice onto the notes of the Key/Scale you picked. 0 = off, 50 = fully on pitch, 100 = hard robot snap.",
    "How fast the autotune snaps. Low = smooth and natural, high = instant and robotic.",
    "Shifts your voice. Negative = deeper voice, positive = higher (chipmunk). Works even with Tune off.",
    "Evens out loud and quiet parts. Higher = more squashed and punchy.",
    "Overdrives the sound for grit and warmth.",
    "Blends in a pixelated, bitcrushed copy of your voice.",
    "Lower = fewer steps in the sound, more gritty and lo-fi.",
    "Lower = the sound loses high detail, like an old video game.",
    "Boosts or cuts the low frequencies (below 150 Hz).",
    "Boosts or cuts the high frequencies (above 6 kHz) for brightness or warmth.",
    "Adds a room or hall echo around your voice.",
    "Repeats your voice as echoes after you sing.",
    "How far apart the echo repeats are.",
    "How many repeats you hear before they fade out.",
    "Blend between your original voice (0) and the effects (100).",
    "Overall volume of the plugin."
};
static const juce::uint32 kColours[16] = {
    0xffe040fb, 0xffb388ff, 0xff40c4ff, 0xff9c27b0, 0xffd500f9, 0xffaa00ff, 0xff7c4dff, 0xff651fff,
    0xff8e24aa, 0xffce93d8, 0xffb39ddb, 0xffff80ab, 0xffea80fc, 0xffff4081, 0xffea80fc, 0xffe1bee7 };

static float hash01 (juce::uint32 n)
{
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return (float) (n & 0xffffu) / 65535.0f;
}

VocalBuddyEditor::VocalBuddyEditor (VocalBuddyProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    miku = juce::Image (juce::Image::ARGB, 400, 500, true);

    for (int i = 0; i < kNum; ++i)
    {
        auto& k = knobs[i];

        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f,
                                      juce::MathConstants<float>::pi * 2.8f, true);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 18);
        k.slider.setNumDecimalPlacesToDisplay (i == 2 ? 1 : 0);
        k.slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (kColours[i]));
        k.slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
        k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        k.slider.setTooltip (kTips[i]);
        addAndMakeVisible (k.slider);

        k.label.setText (kNames[i], juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setColour (juce::Label::textColourId, juce::Colour (kColours[i]));
        k.label.setTooltip (kTips[i]);
        addAndMakeVisible (k.label);

        k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            proc.apvts, kIds[i], k.slider);
    }

    keyLabel.setText ("KEY", juce::dontSendNotification);
    scaleLabel.setText ("SCALE", juce::dontSendNotification);
    for (auto* l : { &keyLabel, &scaleLabel })
    {
        l->setColour (juce::Label::textColourId, juce::Colour (0xffce93d8));
        addAndMakeVisible (l);
    }

    for (auto* box : { &keyBox, &scaleBox, &presetBox })
    {
        box->setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1a0a2a));
        box->setColour (juce::ComboBox::textColourId, juce::Colours::white);
        box->setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff5b2a8c));
        box->setColour (juce::ComboBox::arrowColourId, juce::Colour (0xffce93d8));
        addAndMakeVisible (box);
    }

    keyBox.setTooltip ("The musical key of your song. Autotune snaps to notes in this key.");
    scaleBox.setTooltip ("The set of notes allowed. Chromatic = every note, Pentatonic = fewer notes, bigger jumps.");
    presetBox.setTooltip ("One-click sound presets. Your Key and Scale stay as you set them.");

    keyBox.addItemList (proc.apvts.getParameter ("key")->getAllValueStrings(), 1);
    scaleBox.addItemList (proc.apvts.getParameter ("scale")->getAllValueStrings(), 1);

    keyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc.apvts, "key", keyBox);
    scaleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc.apvts, "scale", scaleBox);

    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.addItemList (VocalBuddyProcessor::getPresetNames(), 1);
    presetBox.onChange = [this]()
    {
        const int id = presetBox.getSelectedId();
        if (id > 0)
        {
            proc.applyPreset (id - 1);
            presetBox.setSelectedId (0, juce::dontSendNotification);
        }
    };

    setSize (1120, 560);
    startTimerHz (30);
}

float VocalBuddyEditor::norm (int i) const
{
    const float v = (float) knobs[i].slider.getValue();
    return i == 2 ? (v + 12.0f) / 24.0f : v / 100.0f;
}

void VocalBuddyEditor::resized()
{
    keyLabel.setBounds (14, 12, 36, 22);
    keyBox.setBounds (50, 10, 64, 26);
    scaleLabel.setBounds (124, 12, 50, 22);
    scaleBox.setBounds (176, 10, 140, 26);
    presetBox.setBounds (getWidth() - 164, 10, 150, 26);

    const int top = 58, cw = 130, ch = 118;

    panelL = juce::Rectangle<int> (14, top, cw * 2, ch * 4);
    panelR = juce::Rectangle<int> (getWidth() - 14 - cw * 2, top, cw * 2, ch * 4);
    stage  = juce::Rectangle<int> (panelL.getRight() + 10, top,
                                   panelR.getX() - panelL.getRight() - 20, ch * 4);

    for (int i = 0; i < 8; ++i)
    {
        const int col = i % 2, row = i / 2;

        auto cellL = juce::Rectangle<int> (panelL.getX() + col * cw, top + row * ch, cw, ch).reduced (4);
        knobs[i].label.setBounds (cellL.removeFromTop (20));
        knobs[i].slider.setBounds (cellL);

        auto cellR = juce::Rectangle<int> (panelR.getX() + col * cw, top + row * ch, cw, ch).reduced (4);
        knobs[i + 8].label.setBounds (cellR.removeFromTop (20));
        knobs[i + 8].slider.setBounds (cellR);
    }
}

// ======================= PAINT =======================

void VocalBuddyEditor::paint (juce::Graphics& g)
{
    const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;

    const float tune  = norm (0),  speed = norm (1), pitch = (float) knobs[2].slider.getValue();
    const float comp  = norm (3),  dist  = norm (4), crush = norm (5), bits = norm (6), rate = norm (7);
    const float bass  = norm (8),  treble = norm (9), rev = norm (10), delay = norm (11);
    const float echo  = norm (12), fb    = norm (13), mix = norm (14), out = norm (15);

    // SAMPLE RATE: the picture steps at a lower frame rate, like a low-rate sample
    const float fps = 30.0f - 24.0f * rate;
    const double tAnim = rate > 0.05f ? std::floor (t * fps) / fps : t;

    // COMPRESS and CRUSH both squish Miku; the bigger one wins
    const float s = 1.0f - (1.0f - comp) * (1.0f - crush);
    const float goo = juce::jlimit (0.0f, 1.0f, (s - 0.85f) / 0.15f);

    // background
    juce::ColourGradient bg (juce::Colour (0xff2a0a4a), (float) stage.getCentreX(), (float) stage.getCentreY(),
                             juce::Colour (0xff050008), 0.0f, 0.0f, true);
    g.setGradientFill (bg);
    g.fillAll();

    drawGoo (g, goo);

    // REVERB: rings spread out from Miku
    if (rev > 0.02f && goo < 0.5f)
    {
        const auto c = stage.toFloat().getCentre();
        for (int k = 0; k < 3; ++k)
        {
            const float phase = (float) std::fmod (t * 0.35 + (double) k / 3.0, 1.0);
            const float radius = 150.0f + phase * (60.0f + 200.0f * rev);
            g.setColour (juce::Colour (kColours[9]).withAlpha ((1.0f - phase) * rev * 0.7f));
            g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 1.6f).withCentre (c), 3.0f);
        }
    }

    // knob panels
    g.setColour (juce::Colour (0xff0a0212).withAlpha (0.6f));
    g.fillRoundedRectangle (panelL.toFloat(), 14.0f);
    g.fillRoundedRectangle (panelR.toFloat(), 14.0f);
    g.setColour (juce::Colour (0xff3b1566));
    g.drawRoundedRectangle (panelL.toFloat(), 14.0f, 1.5f);
    g.drawRoundedRectangle (panelR.toFloat(), 14.0f, 1.5f);

    // pose for this frame
    MikuPose p;
    p.sx = 1.0f + 0.6f * s;
    p.sy = 1.0f - 0.75f * s;
    p.scale = juce::jlimit (0.6f, 1.4f, 1.0f - 0.025f * pitch);
    p.sway = std::sin ((float) tAnim * (1.5f + 4.0f * speed)) * (0.4f + 0.6f * speed);
    p.mouth = juce::jlimit (0.0f, 1.0f, out * (0.7f + 0.3f * std::sin ((float) tAnim * 10.0f)));
    p.lock = juce::jlimit (0.0f, 1.0f, (tune - 0.3f) / 0.2f);
    p.wander = (1.0f - p.lock) * std::sin ((float) tAnim * 2.3f);
    p.blush = juce::jlimit (0.0f, 1.0f, tune * 0.6f + out * 0.3f);
    p.xEyes = s > 0.65f;
    p.shake = dist > 0.05f ? (hash01 ((juce::uint32) frameCount * 2654435761u) - 0.5f) * dist * 14.0f : 0.0f;

    // draw Miku into a picture
    miku.clear (miku.getBounds(), juce::Colours::transparentBlack);
    {
        juce::Graphics gi (miku);
        renderMiku (gi, tAnim, p);
    }

    const auto sF = stage.toFloat();
    const float h = sF.getHeight();
    const auto dest = juce::Rectangle<float> (h * 0.8f, h).withCentre (sF.getCentre());

    // OUTPUT: glowing aura gets brighter
    {
        juce::ColourGradient aura (juce::Colour (0xffb44cff).withAlpha (0.10f + 0.35f * out), sF.getCentreX(), dest.getCentreY(),
                                   juce::Colours::transparentBlack, sF.getX(), dest.getCentreY(), true);
        g.setGradientFill (aura);
        g.fillRect (sF);
    }

    // DELAY: ghost copies of Miku trail behind her and fade with Feedback
    const int nGhost = juce::jlimit (0, 4, (int) std::round (delay * 4.0f));
    const float spacing = 20.0f + echo * 50.0f;
    for (int k = nGhost; k >= 1; --k)
    {
        const float a = delay * std::pow (0.2f + 0.7f * fb, (float) k) * 0.8f;
        g.setOpacity (a);
        g.drawImage (miku, dest.translated (-(float) k * spacing, 0.0f));
    }
    g.setOpacity (1.0f);

    // main Miku, with DISTORT glitch and CRUSH pixels
    const float alphaMain = (0.45f + 0.55f * mix) * (1.0f - goo);
    if (alphaMain > 0.01f)
    {
        // DISTORT: slices shift sideways and magenta/blue bars flash
        if (dist > 0.03f)
        {
            const int bands = 20;
            const int srcH = 500 / bands;
            const int dstH = (int) std::ceil (dest.getHeight() / (float) bands);
            const juce::uint32 seed = (juce::uint32) (frameCount / 3);

            g.setOpacity (alphaMain * (1.0f - crush));
            for (int b = 0; b < bands; ++b)
            {
                float off = 0.0f;
                if (hash01 (seed * 131u + (juce::uint32) b * 7919u) < dist * 0.5f)
                    off = (hash01 (seed * 977u + (juce::uint32) b * 104729u) - 0.5f) * dist * 70.0f;

                g.drawImage (miku, (int) (dest.getX() + off), (int) dest.getY() + b * dstH,
                             (int) dest.getWidth(), dstH, 0, b * srcH, 400, srcH);
            }

            if (hash01 (seed * 3u) < dist)
            {
                const int by = (int) (dest.getY() + dest.getHeight() * hash01 (seed * 7u));
                g.setColour (juce::Colour (0xffff2bd6).withAlpha (0.35f * dist));
                g.fillRect (dest.getX(), (float) by, dest.getWidth(), 6.0f);
            }
        }
        else
        {
            g.setOpacity (alphaMain * (1.0f - crush));
            g.drawImage (miku, dest);
        }

        // CRUSH / BIT DEPTH / SAMPLE RATE: chunky pixels with fewer colours
        if (crush > 0.02f)
        {
            const int n = juce::jlimit (8, 80, (int) std::round (juce::jmap (rate, 80.0f, 8.0f)));
            const int levels = juce::jlimit (2, 32, (int) std::round (juce::jmap (bits, 32.0f, 2.0f)));
            const float lv = (float) (levels - 1);
            const float cell = dest.getWidth() / (float) n;
            auto small = miku.rescaled (n, n, juce::Graphics::mediumResamplingQuality);

            for (int y = 0; y < n; ++y)
            {
                for (int x = 0; x < n; ++x)
                {
                    const auto c = small.getPixelAt (x, y);
                    if (c.getAlpha() < 24)
                        continue;

                    const auto q = juce::Colour::fromFloatRGBA (std::round (c.getFloatRed()   * lv) / lv,
                                                                std::round (c.getFloatGreen() * lv) / lv,
                                                                std::round (c.getFloatBlue()  * lv) / lv,
                                                                c.getFloatAlpha());
                    g.setColour (q.withMultipliedAlpha (alphaMain * crush));
                    g.fillRect (dest.getX() + (float) x * cell, dest.getY() + (float) y * cell,
                                cell + 0.6f, cell + 0.6f);
                }
            }
        }
        g.setOpacity (1.0f);
    }

    // BASS: shock rings pulse out from Miku's feet
    if (bass > 0.02f)
    {
        for (int k = 0; k < 2; ++k)
        {
            const float ph = (float) std::fmod (t * (0.8 + bass) + k * 0.5, 1.0);
            const float rx = 40.0f + ph * 160.0f * bass;
            g.setColour (juce::Colour (kColours[8]).withAlpha ((1.0f - ph) * bass));
            g.drawEllipse (juce::Rectangle<float> (rx * 2.0f, rx * 0.35f).withCentre ({ sF.getCentreX(), dest.getBottom() - 12.0f }), 4.0f);
        }
    }

    // TREBLE: sparkles twinkle around Miku
    const int sparks = (int) std::round (treble * 14.0f);
    for (int k = 0; k < sparks; ++k)
    {
        const float x = dest.getX() + dest.getWidth() * hash01 ((juce::uint32) (k * 7 + 1));
        const float y = dest.getY() + dest.getHeight() * hash01 ((juce::uint32) (k * 7 + 2));
        const float r = 4.0f + 7.0f * (0.5f + 0.5f * (float) std::sin (t * 4.0 + k));

        juce::Path star;
        star.addStar ({ x, y }, 4, r * 0.3f, r);
        g.setColour (juce::Colour (kColours[5]).withAlpha (0.9f));
        g.fillPath (star);
    }

    // TUNE: music notes float up from Miku's head
    const int notes = (int) std::round (tune * 5.0f);
    for (int k = 0; k < notes; ++k)
    {
        const float ph = (float) std::fmod (t * 0.5 + k / (double) juce::jmax (1, notes), 1.0);
        const float nx = sF.getCentreX() + (k % 2 ? -1.0f : 1.0f) * (90.0f + 20.0f * std::sin ((float) t * 3.0f + k));
        const float ny = dest.getY() + 90.0f - ph * 180.0f;
        g.setColour (juce::Colour (kColours[0]).withAlpha ((1.0f - ph) * tune));
        g.fillEllipse (nx - 6.0f, ny - 5.0f, 12.0f, 10.0f);
        g.drawLine (nx + 5.0f, ny, nx + 5.0f, ny - 22.0f, 2.0f);
    }

    g.setColour (juce::Colour (0xffe0aaff));
    g.setFont (24.0f);
    g.drawText ("VOCAL BUDDY", 0, 10, getWidth(), 30, juce::Justification::centred);
}

// ======================= MIKU =======================

// Draws Miku in a 400x500 picture. Her local origin is her head centre.
void VocalBuddyEditor::renderMiku (juce::Graphics& g, double t, const MikuPose& p)
{
    const float tt = (float) t;

    // squish and size, anchored at her feet (local y = 210 sits at picture y = 350)
    g.addTransform (juce::AffineTransform::scale (p.sx * p.scale, p.sy * p.scale)
                        .translated (200.0f + p.shake, 350.0f - 210.0f * p.sy * p.scale));

    const juce::Colour hair (0xff39c5bb), hairDark (0xff1b8a84), skin (0xffffe9e0);
    const juce::Colour outline (0xff0a1420), grey (0xff9a9aab), greyDark (0xff5f5f74);
    const juce::Colour black (0xff161624);

    // twin tails (speed makes the tips swing)
    for (int side = -1; side <= 1; side += 2)
    {
        const float s = (float) side;
        const float sw = p.sway * 12.0f;

        juce::Path tail;
        tail.startNewSubPath (s * 48.0f, -30.0f);
        tail.cubicTo (s * 120.0f, -10.0f, s * 105.0f + sw, 90.0f, s * 70.0f + sw * 1.5f, 175.0f);
        tail.lineTo (s * 50.0f + sw, 160.0f);
        tail.cubicTo (s * 70.0f, 100.0f, s * 40.0f, 30.0f, s * 22.0f, 10.0f);
        tail.closeSubPath();

        g.setColour (hair);
        g.fillPath (tail);
        g.setColour (outline);
        g.strokePath (tail, juce::PathStrokeType (3.0f));
    }

    // back hair
    g.setColour (hair);
    g.fillEllipse (-76.0f, -122.0f, 152.0f, 170.0f);
    g.setColour (outline);
    g.drawEllipse (-76.0f, -122.0f, 152.0f, 170.0f, 3.0f);

    // neck
    g.setColour (skin);
    g.fillRect (-14.0f, 68.0f, 28.0f, 40.0f);

    // sleeves and cuffs
    for (int side = -1; side <= 1; side += 2)
    {
        const float x = side < 0 ? -104.0f : 68.0f;
        g.setColour (black);
        g.fillRoundedRectangle (x, 135.0f, 36.0f, 78.0f, 12.0f);
        g.setColour (hair);
        g.fillRoundedRectangle (x - 2.0f, 196.0f, 40.0f, 14.0f, 5.0f);
    }

    // shirt
    juce::Path shirt;
    shirt.startNewSubPath (-60.0f, 100.0f);
    shirt.lineTo (60.0f, 100.0f);
    shirt.lineTo (80.0f, 205.0f);
    shirt.lineTo (-80.0f, 205.0f);
    shirt.closeSubPath();
    g.setColour (grey);
    g.fillPath (shirt);
    g.setColour (outline);
    g.strokePath (shirt, juce::PathStrokeType (3.0f));

    // collar wedges
    g.setColour (greyDark);
    g.fillPath (juce::Path ([] { juce::Path q; q.addTriangle (-62.0f, 98.0f, -10.0f, 100.0f, -30.0f, 140.0f); return q; }()));
    g.fillPath (juce::Path ([] { juce::Path q; q.addTriangle (62.0f, 98.0f, 10.0f, 100.0f, 30.0f, 140.0f); return q; }()));

    // tie
    juce::Path tie;
    tie.startNewSubPath (-9.0f, 104.0f);
    tie.lineTo (9.0f, 104.0f);
    tie.lineTo (14.0f, 172.0f);
    tie.lineTo (0.0f, 196.0f);
    tie.lineTo (-14.0f, 172.0f);
    tie.closeSubPath();
    g.setColour (hair);
    g.fillPath (tie);
    g.setColour (outline);
    g.strokePath (tie, juce::PathStrokeType (2.0f));

    // face
    g.setColour (skin);
    g.fillEllipse (-50.0f, -36.0f, 100.0f, 112.0f);
    g.setColour (outline);
    g.drawEllipse (-50.0f, -36.0f, 100.0f, 112.0f, 2.0f);

    // bangs
    g.setColour (hair);
    g.fillEllipse (-64.0f, -96.0f, 128.0f, 108.0f);
    g.setColour (outline);
    g.drawEllipse (-64.0f, -96.0f, 128.0f, 108.0f, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillEllipse (-30.0f, -82.0f, 30.0f, 12.0f);

    // side locks
    g.setColour (hair);
    g.fillRoundedRectangle (-66.0f, -8.0f, 20.0f, 84.0f, 9.0f);
    g.fillRoundedRectangle (46.0f, -8.0f, 20.0f, 84.0f, 9.0f);

    // eyes
    for (int side = -1; side <= 1; side += 2)
    {
        const float s = (float) side;
        const float ex = s * 26.0f, ey = 22.0f;

        if (p.xEyes)
        {
            g.setColour (outline);
            g.drawLine (ex - 6.0f, ey - 6.0f, ex + 6.0f, ey + 6.0f, 3.0f);
            g.drawLine (ex - 6.0f, ey + 6.0f, ex + 6.0f, ey - 6.0f, 3.0f);
            continue;
        }

        g.setColour (juce::Colours::white);
        g.fillEllipse (ex - 13.0f, ey - 14.0f, 26.0f, 28.0f);

        g.setColour (hair);
        g.fillEllipse (ex - 10.0f, ey - 11.0f, 20.0f, 22.0f);

        // pupil: a wandering dot when tune is low, a locked square when tune is high
        const float px = ex + p.wander * 5.0f, py = ey - 1.0f;
        g.setColour (juce::Colour (0xff0a0a16));
        if (p.lock > 0.5f)
            g.fillRect (ex - 4.0f, ey - 4.0f, 8.0f, 8.0f);
        else
            g.fillEllipse (px - 4.5f, py - 4.5f, 9.0f, 9.0f);

        g.setColour (juce::Colours::white);
        g.fillEllipse (ex - 6.0f, ey - 8.0f, 5.0f, 5.0f);

        // eyelid and lash
        g.setColour (outline);
        g.drawLine (ex - 14.0f * s, ey - 12.0f, ex + 14.0f * s, ey - 12.0f, 3.0f);
        g.drawLine (ex + 14.0f * s, ey - 12.0f, ex + 20.0f * s, ey - 18.0f, 2.0f);
    }

    // blush
    for (int side = -1; side <= 1; side += 2)
    {
        g.setColour (juce::Colour (0xffff7aa8).withAlpha (0.5f * p.blush));
        g.fillEllipse ((float) side * 38.0f - 11.0f, 40.0f, 22.0f, 10.0f);
    }

    // mouth: a flat line when squished, otherwise opens with Output
    if (p.xEyes)
    {
        g.setColour (outline);
        g.drawLine (-6.0f, 62.0f, 6.0f, 62.0f, 2.5f);
    }
    else
    {
        const float mw = 10.0f + 16.0f * p.mouth;
        const float mh = 2.0f + 16.0f * p.mouth;
        g.setColour (juce::Colour (0xff3a0a2a));
        g.fillEllipse (-mw / 2.0f, 62.0f - mh / 2.0f, mw, mh);
        if (mh > 10.0f)
        {
            g.setColour (juce::Colour (0xffff6f9c));
            g.fillEllipse (-mw * 0.3f, 62.0f, mw * 0.6f, mh * 0.4f);
        }
    }

    // SPEED: small motion marks behind her when speed is high
    if (p.sway * p.sway > 0.6f)
    {
        g.setColour (hair.withAlpha (0.4f));
        g.drawLine (-110.0f, -40.0f + tt * 0.0f, -95.0f, -40.0f, 3.0f);
        g.drawLine (110.0f, -40.0f, 95.0f, -40.0f, 3.0f);
    }
}

// At the top of the squish Miku bursts into purple goo that splatters over the window
void VocalBuddyEditor::drawGoo (juce::Graphics& g, float goo)
{
    if (goo <= 0.001f)
        return;

    const float e = 1.0f - std::pow (1.0f - goo, 3.0f);
    const float W = (float) getWidth(), H = (float) getHeight();
    const float ox = (float) stage.getCentreX();
    const float oy = (float) stage.getBottom() - 50.0f;

    g.setColour (juce::Colour (0xff2d0a4e));
    g.fillEllipse (ox - 190.0f * e - 4.0f, oy - 12.0f * e - 4.0f, 380.0f * e + 8.0f, 40.0f * e + 8.0f);
    g.setColour (juce::Colour (0xff8a2be2));
    g.fillEllipse (ox - 190.0f * e, oy - 12.0f * e, 380.0f * e, 40.0f * e);

    for (int i = 0; i < 40; ++i)
    {
        const float fx = hash01 ((juce::uint32) (i * 7 + 1)) * W;
        const float fy = hash01 ((juce::uint32) (i * 7 + 2)) * H;
        const float r3 = hash01 ((juce::uint32) (i * 7 + 3));
        const float R = 6.0f + 36.0f * r3 * r3;

        const float x = ox + (fx - ox) * e;
        const float y = oy + (fy - oy) * e;
        const float r = R * e;

        g.setColour (juce::Colour (0xff8a2be2).withAlpha (0.5f * (1.0f - e)));
        g.drawLine (ox, oy, x, y, 1.0f + R * 0.25f * (1.0f - e));

        g.setColour (juce::Colour (0xff2d0a4e));
        g.fillEllipse (x - r - 3.0f, y - r - 3.0f, 2.0f * r + 6.0f, 2.0f * r + 6.0f);
        g.setColour (juce::Colour (0xff9b3df5));
        g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
        g.setColour (juce::Colour (0x66ffffff));
        g.fillEllipse (x - r * 0.5f, y - r * 0.6f, r * 0.45f, r * 0.35f);
    }
}
