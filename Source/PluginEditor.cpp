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
    "Evens out loud and quiet parts. Higher = Miku squashes flat and bounces back.",
    "Overdrives the sound for grit. Miku glitches and splits into colour slices.",
    "Blends in a pixelated, bitcrushed copy of your voice.",
    "Lower = fewer steps in the sound, more gritty and lo-fi. Shows as fewer colours.",
    "Lower = the sound loses high detail, like an old video game. Miku stutters.",
    "Boosts or cuts the low frequencies (below 150 Hz). Shock rings pulse at her feet.",
    "Boosts or cuts the high frequencies (above 6 kHz). Sparkles burst out.",
    "Adds a room or hall echo. Rings spread out behind her.",
    "Repeats your voice as echoes. Ghost copies of Miku trail behind her.",
    "How far apart the echo repeats are.",
    "How many repeats you hear before they fade out.",
    "Blend between your original voice (0) and the effects (100).",
    "Overall volume. The bars at the bottom show the live level."
};
static const juce::uint32 kColours[16] = {
    0xffe040fb, 0xffb388ff, 0xff40c4ff, 0xff9c27b0, 0xffd500f9, 0xffaa00ff, 0xff7c4dff, 0xff651fff,
    0xff8e24aa, 0xffce93d8, 0xffb39ddb, 0xffff80ab, 0xffea80fc, 0xffff4081, 0xffea80fc, 0xffe1bee7 };

static const char* kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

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
    miku = juce::Image (juce::Image::ARGB, 400, 700, true);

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
    const float W = (float) getWidth(), H = (float) getHeight();

    const float tune  = norm (0),  speed = norm (1), pitch = (float) knobs[2].slider.getValue();
    const float comp  = norm (3),  dist  = norm (4), crush = norm (5), bits = norm (6), rate = norm (7);
    const float bass  = norm (8),  treble = norm (9), rev = norm (10), delay = norm (11);
    const float echo  = norm (12), fb    = norm (13), mix = norm (14), out = norm (15);

    // live output level, with a slow fall so the bars look smooth
    displayLevel = juce::jmax (proc.outLevel.load(), displayLevel * 0.88f);

    // SAMPLE RATE: the picture steps at a lower frame rate
    const float fps = 30.0f - 24.0f * rate;
    const double tAnim = rate > 0.05f ? std::floor (t * fps) / fps : t;

    // squash: compress and crush both flatten Miku, whichever is stronger wins
    const float s = 1.0f - (1.0f - comp) * (1.0f - crush);

    // background
    juce::ColourGradient bg (juce::Colour (0xff3a0f66), (float) stage.getCentreX(), (float) stage.getCentreY(),
                             juce::Colour (0xff030006), 0.0f, 0.0f, true);
    g.setGradientFill (bg);
    g.fillAll();

    // twinkling background stars
    for (int k = 0; k < 60; ++k)
    {
        const float x = hash01 ((juce::uint32) (k * 3 + 1)) * W;
        const float y = hash01 ((juce::uint32) (k * 3 + 2)) * H;
        g.setColour (juce::Colours::white.withAlpha (0.12f + 0.2f * (0.5f + 0.5f * (float) std::sin (t * 2.0 + k))));
        g.fillEllipse (x, y, 2.5f, 2.5f);
    }

    // REVERB: rings spread out behind Miku
    const auto sF = stage.toFloat();
    if (rev > 0.02f)
    {
        for (int k = 0; k < 3; ++k)
        {
            const float phase = (float) std::fmod (t * 0.35 + (double) k / 3.0, 1.0);
            const float radius = 150.0f + phase * (60.0f + 200.0f * rev);
            g.setColour (juce::Colour (kColours[9]).withAlpha ((1.0f - phase) * rev * 0.7f));
            g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 1.6f).withCentre (sF.getCentre()), 3.0f);
        }
    }

    // knob panels
    g.setColour (juce::Colour (0xff0a0212).withAlpha (0.6f));
    g.fillRoundedRectangle (panelL.toFloat(), 14.0f);
    g.fillRoundedRectangle (panelR.toFloat(), 14.0f);
    g.setColour (juce::Colour (0xff3b1566));
    g.drawRoundedRectangle (panelL.toFloat(), 14.0f, 1.5f);
    g.drawRoundedRectangle (panelR.toFloat(), 14.0f, 1.5f);

    // Miku's tails follow the sway with a little lag, like a spring
    const float swayTarget = std::sin ((float) tAnim * (1.5f + 4.0f * speed)) * (0.4f + 0.6f * speed);
    tailLag += 0.12f * (swayTarget - tailLag);

    // pose for this frame
    MikuPose p;
    p.sx = 1.0f + 0.55f * s;
    p.sy = juce::jlimit (0.25f, 1.0f, 1.0f - 0.7f * s) + 0.06f * s * std::sin ((float) tAnim * 14.0f);
    p.scale = juce::jlimit (0.6f, 1.4f, 1.0f - 0.025f * pitch);
    p.bob = -pitch * 2.0f + std::sin ((float) tAnim * (1.2f + 3.0f * speed)) * (3.0f + 6.0f * speed) * (1.0f - s);
    p.sway = swayTarget;
    p.lag = tailLag;
    p.armAng = std::sin ((float) tAnim * (2.0f + 5.0f * speed)) * (0.25f + 0.75f * speed);
    p.mouth = juce::jlimit (0.0f, 1.0f, out * (0.7f + 0.3f * std::sin ((float) tAnim * 10.0f)));
    p.lock = juce::jlimit (0.0f, 1.0f, (tune - 0.3f) / 0.2f);
    p.wander = (1.0f - p.lock) * std::sin ((float) tAnim * 2.3f);
    p.blush = juce::jlimit (0.0f, 1.0f, tune * 0.6f + out * 0.3f);
    p.xEyes = s > 0.65f;
    p.shake = dist > 0.05f ? (hash01 ((juce::uint32) frameCount * 2654435761u) - 0.5f) * dist * 14.0f : 0.0f;

    // draw Miku into her picture
    miku.clear (miku.getBounds(), juce::Colours::transparentBlack);
    {
        juce::Graphics gi (miku);
        renderMiku (gi, tAnim, p);
    }

    const float h = sF.getHeight();
    const auto dest = juce::Rectangle<float> (h * 400.0f / 700.0f, h).withCentre (sF.getCentre());

    // OUTPUT: aura gets brighter with the level
    {
        juce::ColourGradient aura (juce::Colour (0xffb44cff).withAlpha (0.10f + 0.3f * out + 0.4f * displayLevel),
                                   sF.getCentreX(), dest.getCentreY(),
                                   juce::Colours::transparentBlack, sF.getX(), dest.getCentreY(), true);
        g.setGradientFill (aura);
        g.fillRect (sF);
    }

    // OUTPUT: level bars along the bottom of the stage
    {
        const int bars = 24;
        const float bw = (sF.getWidth() - 40.0f) / (float) bars;
        for (int k = 0; k < bars; ++k)
        {
            const float jitter = 0.4f + 0.6f * hash01 ((juce::uint32) (k * 5) + (juce::uint32) (frameCount / 2));
            const float bh = juce::jlimit (2.0f, 70.0f, displayLevel * 90.0f * jitter);
            g.setColour (juce::Colour (kColours[15]).withAlpha (0.75f));
            g.fillRoundedRectangle (sF.getX() + 20.0f + k * bw + 2.0f, sF.getBottom() - 8.0f - bh, bw - 4.0f, bh, 2.0f);
        }
    }

    // SQUASH: dust puffs kick out from her feet while she's flattened
    if (s > 0.3f)
    {
        for (int k = 0; k < 16; ++k)
        {
            const float ph = (float) std::fmod (t * 0.9 + hash01 ((juce::uint32) k), 1.0);
            const float dir = (hash01 ((juce::uint32) (k + 100)) - 0.5f) * 2.0f;
            const float x = sF.getCentreX() + dir * (60.0f + 200.0f * ph);
            const float y = dest.getBottom() - 12.0f - 60.0f * std::sin (ph * 3.14159f) * hash01 ((juce::uint32) (k + 50));
            const float r = 4.0f + 6.0f * hash01 ((juce::uint32) (k + 7));
            g.setColour (juce::Colour (0xffd8c8ff).withAlpha ((1.0f - ph) * s * 0.6f));
            g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
        }
    }

    // DELAY: ghost copies of Miku trail behind her
    const int nGhost = juce::jlimit (0, 4, (int) std::round (delay * 4.0f));
    const float spacing = 20.0f + echo * 50.0f;
    for (int k = nGhost; k >= 1; --k)
    {
        g.setOpacity (delay * std::pow (0.2f + 0.7f * fb, (float) k) * 0.8f);
        g.drawImage (miku, dest.translated (-(float) k * spacing, 0.0f));
    }
    g.setOpacity (1.0f);

    // main Miku, with DISTORT glitch and CRUSH pixels
    const float alphaMain = 0.45f + 0.55f * mix;
    {
        if (dist > 0.03f)
        {
            // slices shift sideways, with a colour bar flashing across
            const int bands = 20;
            const int srcH = 700 / bands;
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
                const float by = dest.getY() + dest.getHeight() * hash01 (seed * 7u);
                g.setColour (juce::Colour (0xffff2bd6).withAlpha (0.35f * dist));
                g.fillRect (dest.getX(), by, dest.getWidth(), 6.0f);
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
            const int n = juce::jlimit (8, 90, (int) std::round (juce::jmap (rate, 90.0f, 10.0f)));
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

    // BASS: shock rings pulse out from her feet
    if (bass > 0.02f)
    {
        for (int k = 0; k < 2; ++k)
        {
            const float ph = (float) std::fmod (t * (0.8 + bass) + k * 0.5, 1.0);
            const float rx = 40.0f + ph * 160.0f * bass;
            g.setColour (juce::Colour (kColours[8]).withAlpha ((1.0f - ph) * bass));
            g.drawEllipse (juce::Rectangle<float> (rx * 2.0f, rx * 0.35f)
                               .withCentre ({ sF.getCentreX(), dest.getBottom() - 10.0f }), 4.0f);
        }
    }

    // TREBLE: sparkles burst outward from her
    const int sparks = (int) std::round (treble * 18.0f);
    for (int k = 0; k < sparks; ++k)
    {
        const float ph = (float) std::fmod (t * 0.8 + hash01 ((juce::uint32) k), 1.0);
        const float ang = hash01 ((juce::uint32) (k + 30)) * juce::MathConstants<float>::twoPi;
        const float r = ph * (140.0f + 60.0f * treble);
        const float x = sF.getCentreX() + std::cos (ang) * r;
        const float y = dest.getCentreY() + std::sin (ang) * r * 0.9f;

        juce::Path star;
        star.addStar ({ x, y }, 4, 1.5f, 5.0f + 4.0f * (1.0f - ph));
        g.setColour (juce::Colour (kColours[5]).withAlpha ((1.0f - ph) * treble));
        g.fillPath (star);
    }

    // TUNE: music notes float up from her head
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

    // live note readout from the pitch detector
    const float heard = proc.detectedMidi.load();
    juce::String noteText = "NOTE  --";
    if (heard >= 0.0f)
    {
        const int m = (int) std::round (heard);
        noteText = "NOTE  " + juce::String (kNoteNames[((m % 12) + 12) % 12]) + juce::String (m / 12 - 1);
    }
    g.setColour (juce::Colour (0xffe0aaff).withAlpha (0.9f));
    g.setFont (juce::FontOptions (18.0f));
    g.drawText (noteText, (int) sF.getX(), (int) sF.getY() + 4, (int) sF.getWidth(), 24, juce::Justification::centred);

    g.setColour (juce::Colour (0xffe0aaff));
    g.setFont (juce::FontOptions (24.0f));
    g.drawText ("VOCAL BUDDY", 0, 10, getWidth(), 30, juce::Justification::centred);
}

// ======================= MIKU =======================

// Draws Miku, full body, in a 400x700 picture. Her local origin is her head centre,
// and her feet are at local y = 400.
void VocalBuddyEditor::renderMiku (juce::Graphics& g, double t, const MikuPose& p)
{
    const float tt = (float) t;

    // squash, size and bounce, anchored at her feet (local y = 400 sits at picture y = 660)
    g.addTransform (juce::AffineTransform::scale (p.sx * p.scale, p.sy * p.scale)
                        .translated (200.0f + p.shake, 660.0f - 400.0f * p.sy * p.scale + p.bob));

    const juce::Colour hair (0xff39c5bb), hairDark (0xff127a74), skin (0xffffe9e0);
    const juce::Colour outline (0xff0a1420), grey (0xff9a9aab), greyDark (0xff4f4f66), black (0xff161624);

    // speed lines
    if (p.sway * p.sway > 0.5f)
    {
        g.setColour (hair.withAlpha (0.35f));
        for (int k = 0; k < 3; ++k)
        {
            const float y = -60.0f + (float) k * 70.0f;
            g.drawLine (-160.0f, y, -130.0f, y, 3.0f);
            g.drawLine (160.0f, y, 130.0f, y, 3.0f);
        }
    }

    // twin tails: tips follow the lagged sway
    for (int side = -1; side <= 1; side += 2)
    {
        const float sd = (float) side;
        const float lag = p.lag * 18.0f;

        juce::Path tail;
        tail.startNewSubPath (sd * 50.0f, -40.0f);
        tail.cubicTo (sd * 130.0f, 0.0f, sd * 120.0f + lag * 0.5f, 150.0f, sd * 100.0f + lag, 262.0f);
        tail.lineTo (sd * 86.0f + lag, 258.0f);
        tail.cubicTo (sd * 104.0f + lag * 0.5f, 150.0f, sd * 78.0f, 40.0f, sd * 30.0f, 0.0f);
        tail.closeSubPath();

        g.setGradientFill (juce::ColourGradient (hair, 0.0f, -40.0f, hairDark, 0.0f, 262.0f, false));
        g.fillPath (tail);
        g.setColour (outline);
        g.strokePath (tail, juce::PathStrokeType (3.0f));

        // hair ties
        g.setColour (black);
        g.fillRoundedRectangle (sd * 60.0f - 9.0f, -26.0f, 18.0f, 12.0f, 4.0f);
    }

    // back hair and the little antenna curl on top
    g.setColour (hair);
    g.fillEllipse (-80.0f, -128.0f, 160.0f, 176.0f);
    g.setColour (outline);
    g.drawEllipse (-80.0f, -128.0f, 160.0f, 176.0f, 3.0f);

    juce::Path antenna;
    antenna.startNewSubPath (0.0f, -124.0f);
    antenna.quadraticTo (22.0f, -162.0f, 6.0f, -172.0f);
    g.setColour (hair);
    g.strokePath (antenna, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // thigh-high stockings with teal trim, and boots
    for (int side = -1; side <= 1; side += 2)
    {
        const float sd = (float) side;
        g.setColour (black);
        g.fillRoundedRectangle (sd * 21.0f - 17.0f, 250.0f, 34.0f, 124.0f, 10.0f);
        g.setColour (hair);
        g.fillRect (sd * 21.0f - 17.0f, 248.0f, 34.0f, 10.0f);
        g.setColour (black);
        g.fillRoundedRectangle (sd * 21.0f - 24.0f, 356.0f, 48.0f, 46.0f, 10.0f);
        g.setColour (hair);
        g.fillRect (sd * 21.0f - 24.0f, 364.0f, 48.0f, 5.0f);
        g.setColour (outline);
        g.drawRoundedRectangle (sd * 21.0f - 24.0f, 356.0f, 48.0f, 46.0f, 10.0f, 2.0f);
    }

    // pleated skirt with black hem and teal stripe
    juce::Path skirt;
    skirt.startNewSubPath (-42.0f, 186.0f);
    skirt.lineTo (42.0f, 186.0f);
    skirt.lineTo (84.0f, 290.0f);
    skirt.lineTo (-84.0f, 290.0f);
    skirt.closeSubPath();
    g.setColour (grey);
    g.fillPath (skirt);
    g.setColour (outline);
    g.strokePath (skirt, juce::PathStrokeType (3.0f));

    g.setColour (greyDark);
    for (int k = -3; k <= 3; ++k)
        g.drawLine ((float) k * 13.0f, 192.0f, (float) k * 24.0f, 286.0f, 1.5f);

    g.setColour (hair);
    g.fillRect (-86.0f, 280.0f, 172.0f, 4.0f);
    g.setColour (black);
    g.fillRoundedRectangle (-86.0f, 284.0f, 172.0f, 12.0f, 5.0f);

    // sleeveless top with a waist band
    juce::Path top;
    top.startNewSubPath (-60.0f, 100.0f);
    top.lineTo (60.0f, 100.0f);
    top.lineTo (44.0f, 192.0f);
    top.lineTo (-44.0f, 192.0f);
    top.closeSubPath();
    g.setColour (grey);
    g.fillPath (top);
    g.setColour (outline);
    g.strokePath (top, juce::PathStrokeType (3.0f));

    g.setColour (hair);
    g.fillRect (-45.0f, 186.0f, 90.0f, 7.0f);

    // teal ruffle along the neckline
    for (int k = 0; k < 8; ++k)
    {
        const float x0 = -58.0f + (float) k * 14.5f;
        juce::Path z;
        z.addTriangle (x0, 100.0f, x0 + 14.5f, 100.0f, x0 + 7.25f, 113.0f);
        g.fillPath (z);
    }

    // tie
    juce::Path tie;
    tie.startNewSubPath (-7.0f, 102.0f);
    tie.lineTo (7.0f, 102.0f);
    tie.lineTo (11.0f, 150.0f);
    tie.lineTo (0.0f, 184.0f);
    tie.lineTo (-11.0f, 150.0f);
    tie.closeSubPath();
    g.setColour (hair);
    g.fillPath (tie);
    g.setColour (outline);
    g.strokePath (tie, juce::PathStrokeType (2.0f));

    // arms: black sleeves, teal cuffs, skin forearms, and arms that wave with Speed
    for (int side = -1; side <= 1; side += 2)
    {
        const float sd = (float) side;
        const float shX = sd * 60.0f, shY = 110.0f;
        const float elX = sd * (90.0f + p.armAng * 6.0f), elY = 180.0f;
        const float haX = sd * (102.0f + p.armAng * 12.0f), haY = 238.0f - std::abs (p.armAng) * 12.0f;

        juce::Path upper;
        upper.startNewSubPath (shX, shY);
        upper.lineTo (elX, elY);
        g.setColour (black);
        g.strokePath (upper, juce::PathStrokeType (34.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (hair);
        g.fillRoundedRectangle (elX - 17.0f, elY - 6.0f, 34.0f, 10.0f, 4.0f);

        juce::Path fore;
        fore.startNewSubPath (elX, elY);
        fore.lineTo (haX, haY);
        g.setColour (skin);
        g.strokePath (fore, juce::PathStrokeType (15.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.fillEllipse (haX - 8.0f, haY - 8.0f, 16.0f, 16.0f);
    }

    // neck
    g.setColour (skin);
    g.fillRect (-13.0f, 68.0f, 26.0f, 44.0f);

    // face
    g.fillEllipse (-50.0f, -36.0f, 100.0f, 112.0f);
    g.setColour (outline);
    g.drawEllipse (-50.0f, -36.0f, 100.0f, 112.0f, 2.0f);

    // bangs and side locks
    g.setColour (hair);
    g.fillEllipse (-64.0f, -98.0f, 128.0f, 110.0f);
    g.setColour (outline);
    g.drawEllipse (-64.0f, -98.0f, 128.0f, 110.0f, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillEllipse (-30.0f, -84.0f, 30.0f, 12.0f);

    g.setColour (hair);
    g.fillRoundedRectangle (-68.0f, -10.0f, 22.0f, 94.0f, 10.0f);
    g.fillRoundedRectangle (46.0f, -10.0f, 22.0f, 94.0f, 10.0f);

    // eyes
    for (int side = -1; side <= 1; side += 2)
    {
        const float sd = (float) side;
        const float ex = sd * 24.0f, ey = 20.0f;

        g.setColour (outline);
        if (p.xEyes)
        {
            g.drawLine (ex - 6.0f, ey - 6.0f, ex + 6.0f, ey + 6.0f, 3.0f);
            g.drawLine (ex - 6.0f, ey + 6.0f, ex + 6.0f, ey - 6.0f, 3.0f);
            continue;
        }

        g.setColour (juce::Colours::white);
        g.fillEllipse (ex - 15.0f, ey - 16.0f, 30.0f, 32.0f);

        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff7ff0ea), ex, ey - 12.0f,
                                                 juce::Colour (0xff0f7a86), ex, ey + 14.0f, false));
        g.fillEllipse (ex - 11.0f, ey - 13.0f, 22.0f, 26.0f);

        // pupil: a wandering dot when Tune is low, a locked square when it's high
        g.setColour (juce::Colour (0xff06202a));
        if (p.lock > 0.5f)
            g.fillRect (ex - 4.0f, ey - 5.0f, 8.0f, 10.0f);
        else
            g.fillEllipse (ex + p.wander * 4.0f - 4.5f, ey - 4.5f, 9.0f, 9.0f);

        g.setColour (juce::Colours::white);
        g.fillEllipse (ex - 7.0f, ey - 9.0f, 6.0f, 6.0f);
        g.fillEllipse (ex + 3.0f, ey + 3.0f, 3.0f, 3.0f);

        // upper lash and flick
        juce::Path lid;
        lid.startNewSubPath (ex - 16.0f, ey - 4.0f);
        lid.quadraticTo (ex, ey - 22.0f, ex + 16.0f, ey - 4.0f);
        g.setColour (outline);
        g.strokePath (lid, juce::PathStrokeType (3.0f));
        g.drawLine (ex + 16.0f * sd, ey - 4.0f, ex + 22.0f * sd, ey - 10.0f, 2.0f);

        // eyebrow
        g.setColour (hairDark);
        g.drawLine (ex - 10.0f, ey - 26.0f, ex + 10.0f, ey - 27.0f, 2.5f);
    }

    // blush
    for (int side = -1; side <= 1; side += 2)
    {
        g.setColour (juce::Colour (0xffff7aa8).withAlpha (0.5f * p.blush));
        g.fillEllipse ((float) side * 38.0f - 11.0f, 40.0f, 22.0f, 10.0f);
    }

    // mouth: a flat line when squashed, otherwise opens with Output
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

    (void) tt;
}
