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
    "Evens out loud and quiet parts. Higher = the monster gets squashed flat.",
    "Overdrives the sound for grit. The monster glitches into slices.",
    "Blends in a pixelated, bitcrushed copy of your voice. The monster turns to pixels.",
    "Lower = fewer steps in the sound, more gritty and lo-fi. Fewer colours on the monster.",
    "Lower = the sound loses high detail, like an old video game. The pixels get chunkier.",
    "Boosts or cuts the low frequencies (below 150 Hz). The monster's belly grows.",
    "Boosts or cuts the high frequencies (above 6 kHz). More spikes on his head.",
    "Adds a room or hall echo. Rings spread out behind the monster.",
    "Repeats your voice as echoes. Purple ghost copies of the monster trail behind him.",
    "How far apart the echo repeats are.",
    "How many repeats you hear before they fade out.",
    "Blend between your original voice (0) and the effects (100).",
    "Overall volume. A louder output opens his mouth wider."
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
    monsterImg = juce::Image (juce::Image::ARGB, 400, 400, true);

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

    MonsterVals v;
    v.tune   = norm (0);  v.speed = norm (1);  v.pitch = (float) knobs[2].slider.getValue();
    v.comp   = norm (3);  v.dist  = norm (4);  v.crush = norm (5);  v.bits = norm (6);  v.rate = norm (7);
    v.bass   = norm (8);  v.treble = norm (9); v.reverb = norm (10); v.delay = norm (11);
    v.echo   = norm (12); v.fb    = norm (13); v.mix   = norm (14); v.out  = norm (15);

    // SAMPLE RATE: the picture steps at a lower frame rate
    const float fps = 30.0f - 24.0f * v.rate;
    const double tAnim = v.rate > 0.05f ? std::floor (t * fps) / fps : t;

    // COMPRESS and CRUSH both squish him: whichever is higher wins
    const float s = 1.0f - (1.0f - v.comp) * (1.0f - v.crush);
    // at the very top of the squish he bursts into purple goo
    const float goo = juce::jlimit (0.0f, 1.0f, (s - 0.8f) / 0.2f);

    // purple and black background
    juce::ColourGradient bg (juce::Colour (0xff24063f), (float) stage.getCentreX(), (float) stage.getCentreY(),
                             juce::Colour (0xff040006), 0.0f, 0.0f, true);
    g.setGradientFill (bg);
    g.fillAll();

    drawGoo (g, goo);

    // REVERB: rings spreading out from the monster
    if (v.reverb > 0.02f && goo < 0.5f)
    {
        const auto centre = stage.toFloat().getCentre();
        for (int k = 0; k < 3; ++k)
        {
            const float phase = (float) std::fmod (t * 0.35 + (double) k / 3.0, 1.0);
            const float radius = 130.0f + phase * (40.0f + 150.0f * v.reverb);
            g.setColour (juce::Colour (kColours[9]).withAlpha ((1.0f - phase) * v.reverb * 0.7f));
            g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 1.7f).withCentre (centre), 3.0f);
        }
    }

    // dark panels behind the knobs
    g.setColour (juce::Colour (0xff0a0212).withAlpha (0.6f));
    g.fillRoundedRectangle (panelL.toFloat(), 14.0f);
    g.fillRoundedRectangle (panelR.toFloat(), 14.0f);
    g.setColour (juce::Colour (0xff3b1566));
    g.drawRoundedRectangle (panelL.toFloat(), 14.0f, 1.5f);
    g.drawRoundedRectangle (panelR.toFloat(), 14.0f, 1.5f);

    paintMonster (g, tAnim, s, goo, v);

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
    g.drawText (noteText, stage.getX(), stage.getY() + 4, stage.getWidth(), 24, juce::Justification::centred);

    g.setColour (juce::Colour (0xffe0aaff));
    g.setFont (juce::FontOptions (24.0f));
    g.drawText ("VOCAL BUDDY", 0, 10, getWidth(), 30, juce::Justification::centred);
}

// ======================= MONSTER =======================

// Draws the monster into a 400x400 picture. Every knob changes how he looks.
void VocalBuddyEditor::renderMonster (juce::Graphics& g, double t, float s, const MonsterVals& v)
{
    const float tune = v.tune, speed = v.speed, bass = v.bass, treble = v.treble, outv = v.out;
    const float tt = (float) t;

    const float sizeK = juce::jlimit (0.6f, 1.4f, 1.0f - 0.025f * v.pitch);   // high pitch = small, deep = big

    const float cx = 200.0f, bottom = 372.0f;
    const float hs = 1.0f - 0.85f * s;     // how tall he is (squish makes him flat)
    const float ws = 1.0f + 0.7f * s;      // and how wide
    const float bob = std::sin (tt * (2.0f + 4.0f * speed)) * 4.0f * (1.0f - s) - v.pitch * 2.0f;

    const float bodyW = juce::jmin (370.0f, 165.0f * (1.0f + 0.35f * bass) * ws * (0.9f + 0.2f * outv) * sizeK);
    const float bodyH = 235.0f * hs * (0.9f + 0.2f * outv) * sizeK;
    const float top = bottom - bodyH - bob;
    const juce::Rectangle<float> body (cx - bodyW / 2.0f, top, bodyW, bottom - top);
    const juce::Colour outline (0xff0d0018);

    // OUTPUT: glowing aura gets brighter
    {
        juce::ColourGradient aura (juce::Colour (0xffb44cff).withAlpha (0.08f + 0.30f * outv),
                                   cx, bottom - bodyH * 0.5f,
                                   juce::Colours::transparentBlack,
                                   cx + 210.0f, bottom - bodyH * 0.5f, true);
        g.setGradientFill (aura);
        g.fillRect (0.0f, 0.0f, 400.0f, 400.0f);
    }

    // TREBLE: spikes on his head get longer and more numerous
    const int spikes = 3 + (int) std::round (treble * 4.0f);
    const float spikeLen = (6.0f + 50.0f * treble) * hs;
    for (int k = 0; k < spikes; ++k)
    {
        const float x = body.getX() + body.getWidth() * (0.2f + 0.6f * (float) k / (float) (spikes - 1));
        const float sway = std::sin (tt * 3.0f + (float) k) * 3.0f * treble;

        juce::Path sp;
        sp.addTriangle (x - 11.0f, top + 14.0f, x + 11.0f, top + 14.0f, x + sway, top - spikeLen);
        g.setColour (juce::Colour (0xffe6b3ff));
        g.fillPath (sp);
        g.setColour (outline);
        g.strokePath (sp, juce::PathStrokeType (3.0f));
    }

    // arms (they wave faster with SPEED)
    for (int side = -1; side <= 1; side += 2)
    {
        const float sx = cx + (float) side * (bodyW / 2.0f - 4.0f);
        const float sy = top + body.getHeight() * 0.5f;
        const float wave = std::sin (tt * (1.5f + 3.0f * speed) + (side > 0 ? 1.7f : 0.0f)) * 0.35f;
        const float ang = -(float) side * (0.5f + wave);

        juce::Path arm;
        arm.addEllipse (-13.0f, 0.0f, 26.0f, 28.0f + 70.0f * hs);
        arm.applyTransform (juce::AffineTransform::rotation (ang).translated (sx, sy));
        g.setColour (juce::Colour (0xff8a2be2));
        g.fillPath (arm);
        g.setColour (outline);
        g.strokePath (arm, juce::PathStrokeType (3.5f));
    }

    // feet
    for (int side = -1; side <= 1; side += 2)
    {
        const float fx = cx + (float) side * bodyW * 0.24f;
        g.setColour (juce::Colour (0xff5a1a9a));
        g.fillEllipse (fx - 28.0f, bottom - 16.0f, 56.0f, 24.0f);
        g.setColour (outline);
        g.drawEllipse (fx - 28.0f, bottom - 16.0f, 56.0f, 24.0f, 3.0f);
    }

    // body
    juce::Path bp;
    bp.addRoundedRectangle (body.getX(), body.getY(), body.getWidth(), body.getHeight(),
                            juce::jmin (body.getWidth(), body.getHeight()) * 0.42f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffa63df5), cx, top,
                                             juce::Colour (0xff3b0a70), cx, bottom, false));
    g.fillPath (bp);
    g.setColour (outline);
    g.strokePath (bp, juce::PathStrokeType (5.0f));

    // BASS: his belly gets bigger
    {
        const float bw = bodyW * (0.32f + 0.30f * bass);
        const float bh = body.getHeight() * (0.34f + 0.16f * bass);
        g.setColour (juce::Colour (0xffd9a6ff).withAlpha (0.30f));
        g.fillEllipse (cx - bw / 2.0f, bottom - body.getHeight() * 0.1f - bh, bw, bh);
    }

    // TUNE: his eyes wander when tune is low, and lock into robot squares when it is high
    const float eyeY = top + body.getHeight() * 0.30f;
    const float eyeDx = bodyW * 0.2f;
    const float er = juce::jlimit (9.0f, 28.0f, 28.0f * (0.45f + 0.55f * hs));
    const float eh = er * juce::jmax (0.4f, hs);
    const float amt = juce::jmin (1.0f, tune / 0.5f);
    const float wander = er * 0.4f * (1.0f - amt);

    for (int k = 0; k < 2; ++k)
    {
        const float ex = cx + (k == 0 ? -eyeDx : eyeDx);

        g.setColour (juce::Colours::white);
        g.fillEllipse (ex - er, eyeY - eh, er * 2.0f, eh * 2.0f);
        g.setColour (outline);
        g.drawEllipse (ex - er, eyeY - eh, er * 2.0f, eh * 2.0f, 3.0f);

        if (s > 0.65f)
        {
            // squished too hard: X eyes
            const float xs = juce::jmin (8.0f, eh);
            g.drawLine (ex - xs, eyeY - xs, ex + xs, eyeY + xs, 3.0f);
            g.drawLine (ex - xs, eyeY + xs, ex + xs, eyeY - xs, 3.0f);
        }
        else
        {
            const float px = ex + std::sin (tt * (1.5f + 5.0f * speed) + (float) k * 2.1f) * wander;
            const float py = eyeY + std::cos (tt * (1.1f + 4.0f * speed) + (float) k) * wander * 0.6f;
            g.setColour (juce::Colour (0xff1b0033));

            if (tune > 0.5f)
                g.fillRect (px - 7.0f, py - 7.0f * juce::jmax (0.4f, hs), 14.0f, 14.0f * juce::jmax (0.4f, hs));
            else
                g.fillEllipse (px - er * 0.42f, py - er * 0.42f * juce::jmax (0.4f, hs),
                               er * 0.84f, er * 0.84f * juce::jmax (0.4f, hs));
        }

        if (amt > 0.9f)
        {
            g.setColour (juce::Colour (0xffe040fb).withAlpha (0.8f));
            g.drawEllipse (ex - er - 4.0f, eyeY - eh - 4.0f, er * 2.0f + 8.0f, eh * 2.0f + 8.0f, 2.0f);
        }
    }

    // mouth: opens wider the louder OUTPUT is, flat line when he's squished
    const float mouthY = top + body.getHeight() * 0.64f;
    const float mouthW = bodyW * 0.48f;

    if (s > 0.65f)
    {
        g.setColour (outline);
        g.drawLine (cx - mouthW / 2.0f, mouthY, cx + mouthW / 2.0f, mouthY, 4.0f);
    }
    else
    {
        const float open = (6.0f + 40.0f * outv) * juce::jmax (0.3f, hs);
        const juce::Rectangle<float> mr (cx - mouthW / 2.0f, mouthY - open / 2.0f, mouthW, open);

        g.setColour (juce::Colour (0xff12001f));
        g.fillEllipse (mr);

        if (open > 14.0f)
        {
            g.setColour (juce::Colour (0xffd45bd0));
            g.fillEllipse (mr.getCentreX() - mouthW * 0.18f, mr.getBottom() - open * 0.4f,
                           mouthW * 0.36f, open * 0.4f);
        }

        g.setColour (juce::Colours::white);
        for (int k = 0; k < 5; ++k)
        {
            const float tx = mr.getX() + mouthW * (0.28f + 0.44f * (float) k / 4.0f);
            const float ty = mr.getY() + open * 0.12f;
            juce::Path tp;
            tp.addTriangle (tx - 5.0f, ty, tx + 5.0f, ty, tx, ty + juce::jmin (12.0f, open * 0.4f));
            g.fillPath (tp);
        }

        g.setColour (outline);
        g.drawEllipse (mr, 3.0f);
    }

    // COMPRESS / CRUSH: a heavy slab comes down and presses him flat
    if (s > 0.02f)
    {
        const float slabBottom = top - spikeLen - 6.0f - (1.0f - s) * 70.0f;

        g.setColour (juce::Colour (0xff3a2a50));
        g.fillRect (cx - 14.0f, 0.0f, 28.0f, juce::jmax (0.0f, slabBottom - 28.0f));

        const juce::Rectangle<float> slab (cx - 150.0f, slabBottom - 28.0f, 300.0f, 28.0f);
        g.setColour (juce::Colour (0xff1c1230));
        g.fillRoundedRectangle (slab, 5.0f);
        g.setColour (juce::Colour (0xff6a4a9a));
        g.drawRoundedRectangle (slab, 5.0f, 2.0f);

        for (int k = 0; k < 4; ++k)
            g.fillEllipse (slab.getX() + 22.0f + (float) k * 86.0f, slab.getCentreY() - 4.0f, 8.0f, 8.0f);
    }
}

// Draws the monster picture to the screen and applies the effect looks:
//  DELAY = purple ghost copies trailing behind him
//  DISTORT = glitchy slices and a flash bar, CRUSH/BITS/RATE = chunky pixels
//  DRY/WET = how solid he is
void VocalBuddyEditor::paintMonster (juce::Graphics& g, double t, float s, float goo, const MonsterVals& v)
{
    monsterImg.clear (monsterImg.getBounds());
    {
        juce::Graphics gi (monsterImg);
        renderMonster (gi, t, s, v);
    }

    const float alpha = (0.35f + 0.65f * v.mix) * (1.0f - 0.92f * goo);
    if (alpha < 0.01f)
        return;

    const auto stageF = stage.toFloat();
    const float side = juce::jmin (stageF.getWidth(), stageF.getHeight());
    const auto dest = juce::Rectangle<float> (side, side).withCentre (stageF.getCentre());

    // DELAY: ghost copies of him trail behind, spaced by Echo Time and fading with Feedback
    const int nGhost = juce::jlimit (0, 4, (int) std::round (v.delay * 4.0f));
    const float spacing = 20.0f + v.echo * 50.0f;
    for (int k = nGhost; k >= 1; --k)
    {
        g.setOpacity (v.delay * std::pow (0.2f + 0.7f * v.fb, (float) k) * 0.8f * (1.0f - goo));
        g.drawImage (monsterImg, dest.translated (-(float) k * spacing, 0.0f));
    }
    g.setOpacity (1.0f);

    // DISTORT: slices shift sideways, and a colour bar flashes
    if (v.dist > 0.03f)
    {
        const float off = 0.0f;
        (void) off;
        const int bands = 20;
        const int srcH = 400 / bands;
        const int dstH = (int) std::ceil (dest.getHeight() / (float) bands);
        const juce::uint32 seed = (juce::uint32) (frameCount / 3);

        g.setOpacity (alpha * (1.0f - v.crush));
        for (int b = 0; b < bands; ++b)
        {
            float shift = 0.0f;
            if (hash01 (seed * 131u + (juce::uint32) b * 7919u) < v.dist * 0.5f)
                shift = (hash01 (seed * 977u + (juce::uint32) b * 104729u) - 0.5f) * v.dist * 70.0f;

            g.drawImage (monsterImg, (int) (dest.getX() + shift), (int) dest.getY() + b * dstH,
                         (int) dest.getWidth(), dstH, 0, b * srcH, 400, srcH);
        }

        if (hash01 (seed * 3u) < v.dist)
        {
            const float by = dest.getY() + dest.getHeight() * hash01 (seed * 7u);
            g.setColour (juce::Colour (0xffff2bd6).withAlpha (0.35f * v.dist));
            g.fillRect (dest.getX(), by, dest.getWidth(), 6.0f);
        }
    }
    else
    {
        g.setOpacity (alpha * (1.0f - v.crush));
        g.drawImage (monsterImg, dest);
    }
    g.setOpacity (1.0f);

    // CRUSH / BIT DEPTH / SAMPLE RATE: chunky pixels with fewer colours
    if (v.crush > 0.02f)
    {
        const int n = juce::jlimit (8, 80, (int) std::round (juce::jmap (v.rate, 80.0f, 8.0f)));
        const int levels = juce::jlimit (2, 32, (int) std::round (juce::jmap (v.bits, 32.0f, 2.0f)));
        const float lv = (float) (levels - 1);
        const float cell = dest.getWidth() / (float) n;
        auto small = monsterImg.rescaled (n, n, juce::Graphics::mediumResamplingQuality);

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
                g.setColour (q.withMultipliedAlpha (alpha * v.crush));
                g.fillRect (dest.getX() + (float) x * cell, dest.getY() + (float) y * cell,
                            cell + 0.6f, cell + 0.6f);
            }
        }
    }
}

// At the very top of the squish he bursts into purple goo that splatters over everything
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
