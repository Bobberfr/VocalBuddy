#include "PluginEditor.h"
#include <cmath>

// Left panel = 0-7, right panel = 8-14
static const char* kIds[15]   = { "tune", "speed", "compress", "distort", "crush", "bits", "rate", "bass",
                                  "treble", "reverb", "delay", "echotime", "feedback", "mix", "output" };
static const char* kNames[15] = { "TUNE", "SPEED", "COMPRESS", "DISTORT", "CRUSH", "BIT DEPTH", "SAMPLE RATE", "BASS",
                                  "TREBLE", "REVERB", "DELAY", "ECHO TIME", "FEEDBACK", "DRY/WET", "OUTPUT" };
static const char* kTips[15] = {
    "AUTOTUNE: snaps your voice onto the notes of the Key/Scale you picked. 0 = off, 50 = fully on pitch, 100 = hard robot snap.",
    "How fast the autotune snaps. Low = smooth. High = instant and robotic. Also speeds up the chains and arms.",
    "Evens out loud and quiet parts. Higher = the hydraulic press slams down. Maxed out, he melts into goo.",
    "Overdrives the sound for grit. His flames flicker harder and his body glitches into slices.",
    "Blends in a pixelated, bitcrushed copy of your voice. He breaks into pixels.",
    "Lower = fewer steps in the sound, more gritty and lo-fi. Fewer colours on him.",
    "Lower = the sound loses high detail. The pixels get chunkier and the picture stutters.",
    "Boosts or cuts the low frequencies (below 150 Hz). The speakers punch and the plate shocks.",
    "Boosts or cuts the high frequencies (above 6 kHz). Embers fly off his flames.",
    "Adds a room or hall echo. Rings spread out from the chamber.",
    "Repeats your voice as echoes. Purple ghost copies of him spread out in every direction.",
    "How far apart the echoes are. With the DAW playing, echoes snap to note lengths.",
    "How many repeats you hear before they fade out.",
    "Blend between your original voice (0) and the effects (100).",
    "Overall volume. Louder output = bigger flames and a wider open jaw."
};
static const juce::uint32 kColours[15] = {
    0xffe040fb, 0xffb388ff, 0xff9c27b0, 0xffd500f9, 0xffaa00ff, 0xff7c4dff, 0xff651fff, 0xff8e24aa,
    0xffce93d8, 0xffb39ddb, 0xffff80ab, 0xffea80fc, 0xffff4081, 0xffea80fc, 0xffe1bee7 };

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

// 1 = Miku-style monster fully visible, 0 = completely gone (melted into goo)
static float monsterFade (float goo)
{
    return juce::jlimit (0.0f, 1.0f, 1.0f - (goo - 0.3f) / 0.5f);
}

VocalBuddyEditor::VocalBuddyEditor (VocalBuddyProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    monsterImg = juce::Image (juce::Image::ARGB, 400, 500, true);

    for (int i = 0; i < kNum; ++i)
    {
        auto& k = knobs[i];

        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f,
                                      juce::MathConstants<float>::pi * 2.8f, true);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 18);
        k.slider.setNumDecimalPlacesToDisplay (0);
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
    return (float) knobs[i].slider.getValue() / 100.0f;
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
        auto cell = juce::Rectangle<int> (panelL.getX() + col * cw, top + row * ch, cw, ch).reduced (4);
        knobs[i].label.setBounds (cell.removeFromTop (20));
        knobs[i].slider.setBounds (cell);
    }

    for (int i = 8; i < kNum; ++i)
    {
        const int j = i - 8, col = j % 2, row = j / 2;
        auto cell = juce::Rectangle<int> (panelR.getX() + col * cw, top + row * ch, cw, ch).reduced (4);
        knobs[i].label.setBounds (cell.removeFromTop (20));
        knobs[i].slider.setBounds (cell);
    }
}

// ======================= PAINT =======================

void VocalBuddyEditor::paint (juce::Graphics& g)
{
    const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;

    MonsterVals v;
    v.tune  = norm (0);  v.speed  = norm (1);
    v.comp  = norm (2);  v.dist   = norm (3);  v.crush = norm (4);  v.bits = norm (5);  v.rate = norm (6);
    v.bass  = norm (7);  v.treble = norm (8);  v.reverb = norm (9); v.delay = norm (10);
    v.echo  = norm (11); v.fb     = norm (12); v.mix   = norm (13); v.out  = norm (14);

    // SAMPLE RATE: the picture steps at a lower frame rate
    const float fps = 30.0f - 24.0f * v.rate;
    const double tAnim = v.rate > 0.05f ? std::floor (t * fps) / fps : t;

    // COMPRESS and CRUSH both squash him: whichever is stronger wins
    const float s = 1.0f - (1.0f - v.comp) * (1.0f - v.crush);
    const float goo = juce::jlimit (0.0f, 1.0f, (s - 0.7f) / 0.2f);
    const float fade = monsterFade (goo);

    // BEAT: follows the DAW's tempo when playing, otherwise a steady 120 BPM
    float beatFrac = proc.beatPos.load();
    if (proc.bpmNow.load() < 20.0f)
        beatFrac = (float) std::fmod (t * 2.0, 1.0);
    const float beat = std::pow (1.0f - beatFrac, 3.0f);

    const auto sF = stage.toFloat();
    const float cx = sF.getCentreX();

    // background: deep purple to black, with a slow drifting glow
    juce::ColourGradient bg (juce::Colour (0xff2c0850), cx + 40.0f * std::sin ((float) t * 0.3f), sF.getCentreY(),
                             juce::Colour (0xff030006), 0.0f, 0.0f, true);
    g.setGradientFill (bg);
    g.fillAll();

    // lab tiles
    g.setColour (juce::Colour (0x12ffffff));
    for (int i = 0; i <= 12; ++i)
    {
        const float x = sF.getX() + sF.getWidth() * (float) i / 12.0f;
        g.drawLine (x, sF.getY(), x, sF.getBottom(), 1.0f);
    }
    for (int i = 0; i <= 10; ++i)
    {
        const float y = sF.getY() + sF.getHeight() * (float) i / 10.0f;
        g.drawLine (sF.getX(), y, sF.getRight(), y, 1.0f);
    }

    drawChamber (g, sF, s, beat, v.bass, v.treble, t);

    // REVERB: rings spread out from the chamber
    if (v.reverb > 0.02f)
    {
        for (int k = 0; k < 4; ++k)
        {
            const float phase = (float) std::fmod (t * 0.35 + (double) k / 4.0, 1.0);
            const float radius = 170.0f + phase * (40.0f + 180.0f * v.reverb);
            g.setColour (juce::Colour (kColours[9]).withAlpha ((1.0f - phase) * v.reverb * 0.55f));
            g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 1.5f).withCentre (sF.getCentre()), 3.0f);
        }
    }

    // the monster's body box, squashed and anchored at his feet
    const float fullH = sF.getHeight() * 0.78f, fullW = fullH * 0.8f;
    const juce::Rectangle<float> full (cx - fullW * 0.5f, sF.getBottom() - 6.0f - fullH, fullW, fullH);
    const float sx = 1.0f + 0.5f * s;
    const float sy = juce::jlimit (0.25f, 1.0f, 1.0f - 0.72f * s);
    const juce::Rectangle<float> dest (full.getCentreX() - full.getWidth() * sx * 0.5f,
                                       full.getBottom() - full.getHeight() * sy - beat * 5.0f,
                                       full.getWidth() * sx, full.getHeight() * sy);

    const float flameTop = dest.getY() + 0.04f * dest.getHeight();

    // the goo comes before him, so it sits behind the remains
    drawGoo (g, goo);

    MonsterPose p;
    p.out = v.out;
    p.dist = v.dist;
    p.tune = v.tune;
    p.speed = v.speed;
    p.bass = v.bass;
    p.treble = v.treble;
    p.beat = beat;
    p.lock = juce::jlimit (0.0f, 1.0f, (v.tune - 0.3f) / 0.2f);
    p.wander = (1.0f - p.lock) * std::sin ((float) tAnim * 2.3f);
    p.xEyes = s > 0.65f;

    if (fade > 0.001f)
        paintMonster (g, dest, tAnim, p, goo, v);

    if (fade > 0.001f)
        drawPress (g, sF, flameTop - 4.0f, s);

    if (fade > 0.001f)
    {
        // TREBLE: embers fly off his flames
        const int embers = (int) std::round (v.treble * 22.0f);
        for (int k = 0; k < embers; ++k)
        {
            const float ph = (float) std::fmod (t * 0.6 + hash01 ((juce::uint32) k), 1.0);
            const float ex = dest.getCentreX() + std::sin (ph * 9.0f + (float) k) * (14.0f + 22.0f * ph);
            const float ey = flameTop - ph * 160.0f;
            const juce::Colour ec = (k % 2 ? juce::Colour (0xffff9a2e) : juce::Colour (0xffc070ff));
            g.setColour (ec.withAlpha ((1.0f - ph) * v.treble * fade));
            g.fillEllipse (ex - 2.5f, ey - 2.5f, 5.0f, 5.0f);
        }

        // TUNE: music notes float up beside his head
        const int notes = (int) std::round (v.tune * 5.0f);
        for (int k = 0; k < notes; ++k)
        {
            const float ph = (float) std::fmod (t * 0.5 + k / (double) juce::jmax (1, notes), 1.0);
            const float nx = dest.getCentreX() + (k % 2 ? -1.0f : 1.0f) * (120.0f + 20.0f * std::sin ((float) t * 3.0f + k));
            const float ny = flameTop + 60.0f - ph * 200.0f;
            g.setColour (juce::Colour (kColours[0]).withAlpha ((1.0f - ph) * v.tune * fade));
            g.fillEllipse (nx - 6.0f, ny - 5.0f, 12.0f, 10.0f);
            g.drawLine (nx + 5.0f, ny, nx + 5.0f, ny - 22.0f, 2.0f);
        }
    }

    // BASS: shock rings pulse out from the plate
    if (v.bass > 0.02f)
    {
        for (int k = 0; k < 2; ++k)
        {
            const float ph = (float) std::fmod (t * (0.8 + v.bass) + k * 0.5, 1.0);
            const float rx = 40.0f + ph * 160.0f * v.bass;
            g.setColour (juce::Colour (kColours[8]).withAlpha ((1.0f - ph) * v.bass));
            g.drawEllipse (juce::Rectangle<float> (rx * 2.0f, rx * 0.35f).withCentre ({ cx, sF.getBottom() - 24.0f }), 4.0f);
        }
    }

    // scanlines and a vignette over the whole stage
    g.setColour (juce::Colour (0x0a000000));
    for (float y = sF.getY(); y < sF.getBottom(); y += 4.0f)
        g.fillRect (sF.getX(), y, sF.getWidth(), 2.0f);

    {
        juce::ColourGradient vig (juce::Colours::transparentBlack, cx, sF.getCentreY(),
                                  juce::Colour (0xaa000000), sF.getX(), sF.getY(), true);
        g.setGradientFill (vig);
        g.fillRect (sF);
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
    g.drawText (noteText, (int) sF.getX(), (int) sF.getY() + 2, (int) sF.getWidth(), 24, juce::Justification::centred);

    g.setColour (juce::Colour (0xffe0aaff));
    g.setFont (juce::FontOptions (24.0f));
    g.drawText ("VOCAL BUDDY", 0, 10, getWidth(), 30, juce::Justification::centred);
}

// ======================= LAB CHAMBER =======================

void VocalBuddyEditor::drawChamber (juce::Graphics& g, juce::Rectangle<float> area, float s, float beat,
                                    float bass, float treble, double t)
{
    const float cx = area.getCentreX();
    const juce::Rectangle<float> chamber (cx - 170.0f, area.getY() + 26.0f, 340.0f, area.getHeight() - 30.0f);

    // glass tube: dark inside, flashing purple on each beat
    g.setColour (juce::Colour (0xff0c0a16).withAlpha (0.85f));
    g.fillRoundedRectangle (chamber, 12.0f);
    g.setColour (juce::Colour (0xff7a2cc0).withAlpha (0.08f + 0.30f * beat));
    g.fillRoundedRectangle (chamber, 12.0f);

    // glass reflections
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    for (int k = 0; k < 3; ++k)
    {
        const float x = chamber.getX() + 30.0f + (float) k * 22.0f;
        juce::Path streak;
        streak.startNewSubPath (x, chamber.getY() + 20.0f);
        streak.lineTo (x + 60.0f, chamber.getY() + 20.0f);
        streak.lineTo (x + 20.0f, chamber.getBottom() - 40.0f);
        streak.lineTo (x - 20.0f, chamber.getBottom() - 40.0f);
        streak.closeSubPath();
        g.fillPath (streak);
    }

    g.setColour (juce::Colour (0xffa8c8ff).withAlpha (0.45f));
    g.drawRoundedRectangle (chamber, 12.0f, 2.0f);

    // the plate with its sawtooth teeth, glowing with each shock
    const juce::Rectangle<float> plate (chamber.getX() + 20.0f, chamber.getBottom() - 22.0f, chamber.getWidth() - 40.0f, 12.0f);
    g.setColour (juce::Colour (0xff6d7184));
    g.fillRoundedRectangle (plate, 3.0f);
    g.setColour (juce::Colour (0xffa64dff).withAlpha (0.25f * bass * beat));
    g.fillRoundedRectangle (plate.expanded (6.0f, 4.0f), 6.0f);
    g.setColour (juce::Colour (0xff2a2a38));
    for (int k = 0; k < 22; ++k)
    {
        const float x0 = plate.getX() + (float) k * plate.getWidth() / 22.0f;
        juce::Path tooth;
        tooth.addTriangle (x0, plate.getBottom(), x0 + plate.getWidth() / 22.0f, plate.getBottom(),
                           x0 + plate.getWidth() / 44.0f, plate.getBottom() + 8.0f);
        g.fillPath (tooth);
    }

    // speakers: cones punch on the bass and the beat
    for (int side = -1; side <= 1; side += 2)
    {
        const float sx = cx + (float) side * 232.0f;
        const juce::Rectangle<float> box (sx - 42.0f, area.getCentreY() - 60.0f, 84.0f, 120.0f);
        g.setColour (juce::Colour (0xff0d0d16));
        g.fillRoundedRectangle (box, 10.0f);
        g.setColour (juce::Colour (0xff2c2c3e));
        g.drawRoundedRectangle (box, 10.0f, 2.0f);

        const float cone = 24.0f + bass * beat * 12.0f;
        g.setColour (juce::Colour (0xff1c1c2a));
        g.fillEllipse (sx - cone, box.getCentreY() - cone, cone * 2.0f, cone * 2.0f);
        g.setColour (juce::Colour (0xffa64dff).withAlpha (0.4f + 0.6f * bass));
        g.drawEllipse (sx - cone, box.getCentreY() - cone, cone * 2.0f, cone * 2.0f, 2.5f);
        g.fillEllipse (sx - 6.0f, box.getCentreY() - 6.0f, 12.0f, 12.0f);
    }

    // vents: glow with the treble
    for (int side = -1; side <= 1; side += 2)
    {
        const float vx = side < 0 ? area.getX() + 14.0f : area.getRight() - 90.0f;
        const juce::Rectangle<float> vent (vx, area.getY() + 26.0f, 76.0f, 36.0f);
        g.setColour (juce::Colour (0xff0d0d16));
        g.fillRoundedRectangle (vent, 6.0f);
        for (int k = 0; k < 6; ++k)
        {
            const float lit = 0.15f + 0.8f * treble * (0.5f + 0.5f * (float) std::sin (t * 6.0 + k));
            g.setColour (juce::Colour (0xffff4081).withAlpha (lit));
            g.fillRect (vent.getX() + 8.0f + (float) k * 11.0f, vent.getY() + 6.0f, 5.0f, vent.getHeight() - 12.0f);
        }
    }

    // CRUSH readout, lab-screen style
    const juce::Rectangle<float> readout (area.getX() + 14.0f, area.getBottom() - 70.0f, 128.0f, 54.0f);
    g.setColour (juce::Colour (0xff0a0a12));
    g.fillRoundedRectangle (readout, 6.0f);
    g.setColour (juce::Colour (0xff7a2cc0));
    g.drawRoundedRectangle (readout, 6.0f, 1.5f);
    g.setColour (juce::Colour (0xffcfa8ff));
    g.setFont (juce::FontOptions (10.0f));
    g.drawText ("LAB UNIT 09  CRUSH", readout.toNearestInt().reduced (6, 4).removeFromTop (14), juce::Justification::left);
    g.setFont (juce::FontOptions (22.0f));
    g.drawText (juce::String (s * 100.0f, 1) + "%", readout.toNearestInt().reduced (6, 4).withTrimmedTop (14),
                juce::Justification::centredLeft);
}

// The hydraulic press: shaft down from the top, hazard-striped bar that lands on his head
void VocalBuddyEditor::drawPress (juce::Graphics& g, juce::Rectangle<float> area, float bottomY, float s)
{
    const float cx = area.getCentreX();
    const float shaftTop = area.getY() + 26.0f;
    const juce::Rectangle<float> bar (cx - 130.0f, bottomY - 26.0f, 260.0f, 26.0f);

    if (bar.getY() > shaftTop)
    {
        g.setColour (juce::Colour (0xff3a3a4e));
        g.fillRect (cx - 10.0f, shaftTop, 20.0f, bar.getY() - shaftTop);
        g.setColour (juce::Colour (0xff5a5a72));
        g.fillRect (cx - 3.0f, shaftTop, 3.0f, bar.getY() - shaftTop);
    }

    g.setColour (juce::Colour (0xffffd23f));
    g.fillRect (bar);
    g.saveState();
    g.reduceClipRegion (bar.toNearestInt());
    g.setColour (juce::Colour (0xff141414));
    for (int k = 0; k < 22; ++k)
    {
        const float x0 = bar.getX() - 30.0f + (float) k * 18.0f;
        g.drawLine (x0, bar.getBottom(), x0 + 14.0f, bar.getY(), 7.0f);
    }
    g.restoreState();
    g.setColour (juce::Colour (0xff1a1a24));
    g.drawRect (bar, 2.0f);

    if (s > 0.4f)
    {
        g.setColour (juce::Colour (0xff000000).withAlpha (0.35f * s));
        g.fillEllipse (cx - 120.0f, bar.getBottom() + 2.0f, 240.0f, 8.0f);
    }
}

// ======================= GOO =======================

// Purple goo: a puddle that spreads and wobbles, globules that fling out and fall,
// and stains that run down the glass. Fades in with the squash.
void VocalBuddyEditor::drawGoo (juce::Graphics& g, float goo)
{
    if (goo <= 0.001f)
        return;

    const auto sF = stage.toFloat();
    const float t = (float) (juce::Time::getMillisecondCounterHiRes() * 0.001);
    const float e = 1.0f - std::pow (1.0f - goo, 3.0f);       // eased spread
    const float ox = sF.getCentreX();
    const float oy = sF.getBottom() - 30.0f;

    // glowing haze over the chamber
    {
        juce::ColourGradient haze (juce::Colour (0xff9b3df5).withAlpha (0.35f * e), ox, oy,
                                   juce::Colours::transparentBlack, ox, oy - 260.0f, true);
        g.setGradientFill (haze);
        g.fillRect (sF);
    }

    // stains running down the glass
    for (int k = 0; k < 14; ++k)
    {
        const float x = sF.getX() + 60.0f + hash01 ((juce::uint32) (k * 5 + 11)) * (sF.getWidth() - 120.0f);
        const float len = e * (80.0f + 260.0f * hash01 ((juce::uint32) (k * 5 + 12)));
        g.setColour (juce::Colour (0xff8a2be2).withAlpha (0.55f * e));
        g.drawLine (x, sF.getY() + 60.0f, x, sF.getY() + 60.0f + len, 3.0f + 2.0f * hash01 ((juce::uint32) (k + 9)));
        g.setColour (juce::Colour (0xff9b3df5).withAlpha (0.8f * e));
        g.fillEllipse (x - 6.0f, sF.getY() + 60.0f + len - 6.0f, 12.0f, 12.0f);
    }

    // the puddle: a wobbling outline, dark rim, bright body and wet highlight
    juce::Path puddle;
    const float R = 190.0f * e;
    for (int i = 0; i <= 64; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 64.0f;
        const float wob = 1.0f + 0.07f * std::sin (a * 5.0f + t * 3.0f) + 0.04f * std::sin (a * 9.0f - t * 2.0f);
        const float x = ox + std::cos (a) * R * wob;
        const float y = oy + std::sin (a) * R * 0.22f * wob;
        if (i == 0) puddle.startNewSubPath (x, y);
        else        puddle.lineTo (x, y);
    }
    puddle.closeSubPath();

    g.setColour (juce::Colour (0xff1a0530));
    g.fillPath (puddle);

    juce::ColourGradient body (juce::Colour (0xffb060ff), ox, oy - 10.0f * e,
                               juce::Colour (0xff3a0a66), ox, oy + 30.0f * e, true);
    g.setGradientFill (body);
    g.fillPath (puddle);

    g.setColour (juce::Colours::white.withAlpha (0.35f * e));
    g.fillEllipse (ox - R * 0.45f, oy - 6.0f * e, R * 0.5f, R * 0.12f);

    // globules: fling outward, arc, and fall with gravity
    for (int i = 0; i < 46; ++i)
    {
        const juce::uint32 seed = (juce::uint32) (i * 13 + 5);
        const float ang = -juce::MathConstants<float>::pi * (0.05f + 0.9f * hash01 (seed)); // mostly upward
        const float dist = 120.0f + 280.0f * hash01 (seed + 1u);
        const float size = 5.0f + 22.0f * hash01 (seed + 2u) * hash01 (seed + 2u);

        const float u = e;
        const float gravity = 260.0f * u * u * hash01 (seed + 3u);
        const float x = ox + std::cos (ang) * dist * u;
        const float y = oy + std::sin (ang) * dist * u * (0.6f + 0.4f * hash01 (seed + 4u)) + gravity;
        const float r = size * (0.4f + 0.6f * e);

        // a faint trail back toward the puddle
        g.setColour (juce::Colour (0xff8a2be2).withAlpha (0.35f * e));
        g.drawLine (ox + (x - ox) * 0.75f, oy + (y - oy) * 0.75f, x, y, r * 0.5f);

        g.setColour (juce::Colour (0xff2d0a4e));
        g.fillEllipse (x - r - 2.0f, y - r - 2.0f, 2.0f * r + 4.0f, 2.0f * r + 4.0f);
        g.setColour (juce::Colour (0xff9b3df5));
        g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.fillEllipse (x - r * 0.5f, y - r * 0.6f, r * 0.45f, r * 0.35f);
    }

    // a bright flash at the moment of impact
    if (e < 0.5f)
    {
        g.setColour (juce::Colour (0xffe0aaff).withAlpha (0.4f * (0.5f - e) * 2.0f));
        g.fillEllipse (ox - 140.0f * e, oy - 30.0f * e, 280.0f * e, 60.0f * e);
    }
}

// ======================= MONSTER =======================

// Draws the humanoid monster into a 400x500 picture. Feet sit at y = 464.
void VocalBuddyEditor::renderMonster (juce::Graphics& g, double t, const MonsterPose& p)
{
    const float tt = (float) t;

    const juce::Colour leather (0xff17111f), leatherHi (0xff2b2038), purple (0xffa64dff), purpleDeep (0xff3a0a66);
    const juce::Colour bone (0xffd9d2e2), boneDark (0xff8f879c), steel (0xff9aa0b4), outline (0xff07030c);
    const juce::Colour fireHot (0xffff9a2e), fireCore (0xfffff0a0);

    // head glow on each beat
    g.setColour (purple.withAlpha (0.08f + 0.25f * p.beat));
    g.fillEllipse (120.0f, 30.0f, 160.0f, 170.0f);

    // FLAMES: two layers, a purple-to-orange outer fire and a bright inner core.
    // OUTPUT makes them taller, DISTORT makes them flicker harder.
    const float fh = 30.0f + 50.0f * p.out + 25.0f * p.dist;
    for (int layer = 0; layer < 2; ++layer)
    {
        const float wide = layer == 0 ? 1.0f : 0.55f;
        for (int k = 0; k < 11; ++k)
        {
            const float bx = 200.0f + (float) (k - 5) * 8.0f * wide;
            const float wob = std::sin (tt * (7.0f + (float) k) + (float) k * 1.3f + (float) layer) * (5.0f + 10.0f * p.dist);
            const float h = fh * wide * (0.55f + 0.45f * (0.5f + 0.5f * std::sin (tt * (4.0f + 1.3f * (float) k) + (float) k)));

            juce::Path f;
            f.startNewSubPath (bx - 11.0f * wide, 98.0f);
            f.quadraticTo (bx - 16.0f * wide, 98.0f - h * 0.5f, bx + wob * wide, 98.0f - h);
            f.quadraticTo (bx + 16.0f * wide, 98.0f - h * 0.5f, bx + 11.0f * wide, 98.0f);
            f.closeSubPath();

            if (layer == 0)
                g.setGradientFill (juce::ColourGradient (purple, bx, 98.0f - h, fireHot, bx, 98.0f, false));
            else
                g.setGradientFill (juce::ColourGradient (fireCore.withAlpha (0.9f), bx, 98.0f - h, fireHot, bx, 98.0f, false));
            g.fillPath (f);
        }
    }

    // neck
    g.setColour (boneDark);
    g.fillRect (186.0f, 170.0f, 28.0f, 30.0f);

    // SKULL HEAD: shaded bone
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.6f), 180.0f, 80.0f,
                                             boneDark, 220.0f, 175.0f, false));
    g.fillEllipse (156.0f, 76.0f, 88.0f, 96.0f);
    g.setColour (bone.withAlpha (0.25f));
    g.fillEllipse (162.0f, 80.0f, 60.0f, 50.0f);

    // jaw drops with OUTPUT
    const float jaw = 8.0f * p.out;
    const juce::Rectangle<float> jawR (170.0f, 150.0f, 60.0f, 34.0f + jaw);
    g.setColour (bone);
    g.fillRoundedRectangle (jawR, 14.0f);
    g.setColour (outline);
    g.drawRoundedRectangle (jawR, 14.0f, 3.0f);
    g.drawEllipse (156.0f, 76.0f, 88.0f, 96.0f, 3.0f);

    for (int k = 0; k < 5; ++k)
    {
        g.setColour (boneDark);
        g.fillRect (176.0f + (float) k * 10.0f, 152.0f, 7.0f, 9.0f + jaw * 0.5f);
    }

    // EYE SOCKETS with purple glow. TUNE locks the pupils into squares.
    for (int side = -1; side <= 1; side += 2)
    {
        const float ex = 200.0f + (float) side * 22.0f, ey = 122.0f;
        g.setColour (outline);
        g.fillEllipse (ex - 17.0f, ey - 15.0f, 34.0f, 30.0f);

        if (p.xEyes)
        {
            g.setColour (purple);
            g.drawLine (ex - 7.0f, ey - 7.0f, ex + 7.0f, ey + 7.0f, 3.0f);
            g.drawLine (ex - 7.0f, ey + 7.0f, ex + 7.0f, ey - 7.0f, 3.0f);
            continue;
        }

        const float wx = p.wander * 4.0f;
        g.setGradientFill (juce::ColourGradient (purple.withAlpha (0.95f), ex + wx, ey,
                                                 purpleDeep.withAlpha (0.0f), ex + wx + 18.0f, ey, true));
        g.fillEllipse (ex - 15.0f, ey - 13.0f, 30.0f, 26.0f);

        g.setColour (juce::Colours::white);
        if (p.lock > 0.5f)
            g.fillRect (ex + wx - 3.0f, ey - 4.0f, 6.0f, 8.0f);
        else
            g.fillEllipse (ex + wx - 3.0f, ey - 3.0f, 6.0f, 6.0f);
    }

    juce::Path nose;
    nose.addTriangle (200.0f, 146.0f, 193.0f, 160.0f, 207.0f, 160.0f);
    g.setColour (outline);
    g.fillPath (nose);

    // TORSO: leather jacket, shaded top to bottom
    juce::Path torso;
    torso.startNewSubPath (128.0f, 200.0f);
    torso.lineTo (272.0f, 200.0f);
    torso.lineTo (262.0f, 330.0f);
    torso.lineTo (138.0f, 330.0f);
    torso.closeSubPath();
    g.setGradientFill (juce::ColourGradient (leatherHi, 200.0f, 200.0f, leather, 200.0f, 330.0f, false));
    g.fillPath (torso);
    g.setColour (outline);
    g.strokePath (torso, juce::PathStrokeType (4.0f));

    // chest glow pulses with BASS and the beat
    g.setColour (purple.withAlpha (0.12f + 0.45f * p.bass * (0.5f + 0.5f * p.beat)));
    g.fillEllipse (164.0f, 226.0f, 72.0f, 58.0f);

    // shoulder pads
    g.setColour (leatherHi);
    g.fillEllipse (110.0f, 190.0f, 40.0f, 28.0f);
    g.fillEllipse (250.0f, 190.0f, 40.0f, 28.0f);
    g.setColour (outline);
    g.drawEllipse (110.0f, 190.0f, 40.0f, 28.0f, 2.0f);
    g.drawEllipse (250.0f, 190.0f, 40.0f, 28.0f, 2.0f);

    // purple zipper with a glint
    g.setColour (purple);
    g.drawLine (200.0f, 206.0f, 200.0f, 326.0f, 2.5f);
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.fillRect (199.0f, 210.0f + std::fmod (tt * 40.0f, 110.0f), 2.0f, 6.0f);

    // belt with a steel buckle
    g.setColour (outline);
    g.fillRect (136.0f, 318.0f, 128.0f, 12.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, 190.0f, 316.0f, steel, 212.0f, 332.0f, false));
    g.fillRoundedRectangle (188.0f, 316.0f, 24.0f, 16.0f, 3.0f);

    // LEGS: black jeans and boots with purple soles
    for (int side = -1; side <= 1; side += 2)
    {
        const float lx = side < 0 ? 150.0f : 202.0f;
        g.setColour (leather);
        g.fillRoundedRectangle (lx, 326.0f, 48.0f, 112.0f, 10.0f);
        g.setColour (outline);
        g.drawRoundedRectangle (lx, 326.0f, 48.0f, 112.0f, 10.0f, 2.0f);

        g.setColour (leatherHi);
        g.fillRoundedRectangle (lx - 6.0f, 420.0f, 60.0f, 40.0f, 10.0f);
        g.setColour (purple);
        g.fillRect (lx - 6.0f, 452.0f, 60.0f, 6.0f);
        g.setColour (outline);
        g.drawRoundedRectangle (lx - 6.0f, 420.0f, 60.0f, 40.0f, 10.0f, 2.0f);
    }

    // ARMS with CHAINS. SPEED makes the arms wave and the chains swing faster.
    for (int side = -1; side <= 1; side += 2)
    {
        const float sd = (float) side;
        const float wave = std::sin (tt * (1.5f + 3.0f * p.speed) + (side > 0 ? 1.7f : 0.0f));
        const float amp = 0.12f + 0.5f * p.speed;

        const float shX = 200.0f + sd * 70.0f, shY = 214.0f;
        const float elX = 200.0f + sd * (100.0f + 10.0f * wave * amp), elY = 288.0f + 6.0f * wave * amp;
        const float haX = 200.0f + sd * (112.0f + 30.0f * wave * amp), haY = 358.0f - 10.0f * std::abs (wave) * amp;

        juce::Path up;
        up.startNewSubPath (shX, shY);
        up.lineTo (elX, elY);
        g.setColour (outline);
        g.strokePath (up, juce::PathStrokeType (40.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (leather);
        g.strokePath (up, juce::PathStrokeType (36.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path fore;
        fore.startNewSubPath (elX, elY);
        fore.lineTo (haX, haY);
        g.setColour (outline);
        g.strokePath (fore, juce::PathStrokeType (30.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (boneDark);
        g.strokePath (fore, juce::PathStrokeType (26.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // bony fist
        g.setColour (bone);
        g.fillEllipse (haX - 13.0f, haY - 13.0f, 26.0f, 26.0f);
        g.setColour (outline);
        g.drawEllipse (haX - 13.0f, haY - 13.0f, 26.0f, 26.0f, 2.0f);

        // chain: a bezier curve from the fist, links along it
        const float endX = 200.0f - sd * 78.0f + wave * 40.0f * amp;
        const float endY = 446.0f + std::sin (tt * 2.0f + sd) * 6.0f;
        const float c1x = haX + sd * 40.0f, c1y = haY + 70.0f;
        const float c2x = endX - sd * 24.0f, c2y = endY - 70.0f;

        auto bez = [=] (float s) -> juce::Point<float>
        {
            const float a = 1.0f - s;
            return { a * a * a * haX + 3.0f * a * a * s * c1x + 3.0f * a * s * s * c2x + s * s * s * endX,
                     a * a * a * haY + 3.0f * a * a * s * c1y + 3.0f * a * s * s * c2y + s * s * s * endY };
        };

        const juce::Colour linkCol = steel.interpolatedWith (purple, 0.25f + 0.6f * p.lock);
        for (int k = 0; k < 14; ++k)
        {
            const float s0 = ((float) k + 0.5f) / 14.0f;
            const auto pt = bez (s0);
            const auto pt2 = bez (s0 + 0.02f);
            const float ang = std::atan2 (pt2.y - pt.y, pt2.x - pt.x);

            juce::Path link;
            link.addEllipse (-7.0f, -4.5f, 14.0f, 9.0f);
            link.applyTransform (juce::AffineTransform::rotation (ang).translated (pt.x, pt.y));
            g.setColour (linkCol);
            g.fillPath (link);
            g.setColour (outline);
            g.strokePath (link, juce::PathStrokeType (1.5f));
        }
    }
}

// The monster picture with the effect looks:
//  DELAY = purple ghost copies spread out in every direction around him
//  DISTORT = slices and a flash bar, CRUSH/BITS/RATE = chunky pixels
//  DRY/WET = how solid he is
// Everything here fades to nothing as he melts into goo.
void VocalBuddyEditor::paintMonster (juce::Graphics& g, juce::Rectangle<float> dest, double t,
                                     const MonsterPose& p, float goo, const MonsterVals& v)
{
    const float fade = monsterFade (goo);

    monsterImg.clear (monsterImg.getBounds());
    {
        juce::Graphics gi (monsterImg);
        renderMonster (gi, t, p);
    }

    const float alpha = (0.35f + 0.65f * v.mix) * fade;
    if (alpha < 0.005f)
        return;

    // DELAY: ghost copies spread in every direction (golden-angle spiral), fading with Feedback
    const int nGhost = juce::jlimit (0, 8, (int) std::round (v.delay * 8.0f));
    const float spacing = 10.0f + v.echo * 34.0f;
    for (int k = nGhost; k >= 1; --k)
    {
        const float ang = (float) k * 2.39996f;
        const float dist = spacing * (float) k;
        const float dx = std::cos (ang) * dist;
        const float dy = std::sin (ang) * dist * 0.6f;
        g.setOpacity (v.delay * std::pow (0.15f + 0.75f * v.fb, (float) k) * 0.7f * fade);
        g.drawImage (monsterImg, dest.translated (dx, dy));
    }
    g.setOpacity (1.0f);

    // DISTORT: horizontal slices shift, and a magenta bar flashes across
    if (v.dist > 0.03f)
    {
        const int bands = 25;
        const int srcH = 500 / bands;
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
            g.setColour (juce::Colour (0xffff2bd6).withAlpha (0.35f * v.dist * fade));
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
        const int n = juce::jlimit (8, 90, (int) std::round (juce::jmap (v.rate, 90.0f, 10.0f)));
        const int rows = juce::roundToInt (n * 1.25f);
        const int levels = juce::jlimit (2, 32, (int) std::round (juce::jmap (v.bits, 32.0f, 2.0f)));
        const float lv = (float) (levels - 1);
        const float cw = dest.getWidth() / (float) n;
        const float chh = dest.getHeight() / (float) rows;
        auto small = monsterImg.rescaled (n, rows, juce::Graphics::mediumResamplingQuality);

        for (int y = 0; y < rows; ++y)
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
                g.fillRect (dest.getX() + (float) x * cw, dest.getY() + (float) y * chh, cw + 0.6f, chh + 0.6f);
            }
        }
    }
}
