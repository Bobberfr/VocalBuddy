#include "PluginEditor.h"
#include <cmath>

// Left panel = 0-7, right panel = 8-15
static const char* kIds[16]   = { "tune", "speed", "compress", "distort", "crush", "bits", "rate", "bass",
                                  "treble", "reverb", "delay", "echotime", "feedback", "mix", "output", "groove" };
static const char* kNames[16] = { "TUNE", "SPEED", "COMPRESS", "DISTORT", "CRUSH", "BIT DEPTH", "SAMPLE RATE", "BASS",
                                  "TREBLE", "REVERB", "DELAY", "ECHO TIME", "FEEDBACK", "DRY/WET", "OUTPUT", "BEAT GATE" };
static const char* kTips[16] = {
    "AUTOTUNE: snaps your voice onto the notes of the Key/Scale you picked. 0 = off, 50 = fully on pitch, 100 = hard robot snap.",
    "How fast the autotune snaps. Low = smooth. High = instant and robotic. Also speeds up the chains and arms.",
    "Evens out loud and quiet parts. Higher = the hydraulic press comes down. At 100 it crushes him into purple goo.",
    "Overdrives the sound for grit. His flames flicker harder and his body glitches into slices.",
    "Blends in a pixelated, bitcrushed copy of your voice. He breaks into pixels.",
    "Lower = fewer steps in the sound, more gritty and lo-fi. Fewer colours on him.",
    "Lower = the sound loses high detail. The pixels get chunkier and the picture stutters.",
    "Boosts or cuts the low frequencies (below 150 Hz). Purple sound waves pulse out of the speakers and he crouches on hits.",
    "Boosts or cuts the high frequencies (above 6 kHz). Embers fly off his flames.",
    "Adds a room or hall echo. Rings spread out from the chamber.",
    "Repeats your voice as echoes. Purple ghost copies of him spread out in every direction.",
    "How far apart the echoes are. With the DAW playing, echoes snap to note lengths.",
    "How many repeats you hear before they fade out.",
    "Blend between your original voice (0) and the effects (100).",
    "Overall volume. Louder output = bigger flames and a wider open jaw.",
    "Chops your vocal on the 1/16 beat grid, locked to the DAW tempo, so every chop lands on the beat. Changes the volume only, never the pitch."
};
static const juce::uint32 kColours[16] = {
    0xffe040fb, 0xffb388ff, 0xff9c27b0, 0xffd500f9, 0xffaa00ff, 0xff7c4dff, 0xff651fff, 0xff8e24aa,
    0xffce93d8, 0xffb39ddb, 0xffff80ab, 0xffea80fc, 0xffff4081, 0xffea80fc, 0xffe1bee7, 0xff69f0ae };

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

static float smooth01 (float x)
{
    x = juce::jlimit (0.0f, 1.0f, x);
    return x * x * (3.0f - 2.0f * x);
}

// Shared layout: the plate the monster stands on, the floor, and the plate's width
struct Layout
{
    float plateTop, floorY, plateX0, plateX1;
};

static Layout makeLayout (juce::Rectangle<float> area)
{
    Layout L;
    L.floorY = area.getBottom() - 40.0f;
    L.plateTop = area.getBottom() - 110.0f;
    L.plateX0 = area.getCentreX() - 150.0f;
    L.plateX1 = area.getCentreX() + 150.0f;
    return L;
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

    // the static backdrop depends on the size, so rebuild it next paint
    backdrop = juce::Image();
}

// Draws everything that never moves once, so paint() doesn't redraw it every frame
void VocalBuddyEditor::buildBackdrop()
{
    const int w = getWidth(), h = getHeight();
    backdrop = juce::Image (juce::Image::ARGB, w, h, true);
    juce::Graphics g (backdrop);
    const auto sF = stage.toFloat();

    juce::ColourGradient bg (juce::Colour (0xff2c0850), sF.getCentreX(), sF.getCentreY(),
                             juce::Colour (0xff030006), 0.0f, 0.0f, true);
    g.setGradientFill (bg);
    g.fillAll();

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

    g.setColour (juce::Colour (0x0a000000));
    for (float y = sF.getY(); y < sF.getBottom(); y += 4.0f)
        g.fillRect (sF.getX(), y, sF.getWidth(), 2.0f);

    juce::ColourGradient vig (juce::Colours::transparentBlack, sF.getCentreX(), sF.getCentreY(),
                              juce::Colour (0xaa000000), sF.getX(), sF.getY(), true);
    g.setGradientFill (vig);
    g.fillRect (sF);
}

// ======================= PAINT =======================

void VocalBuddyEditor::paint (juce::Graphics& g)
{
    const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;

    MonsterVals v;
    v.tune  = norm (0);  v.speed  = norm (1);
    v.comp  = norm (2);  v.dist   = norm (3);  v.crush = norm (4);  v.bits = norm (5);  v.rate = norm (6);
    v.bass  = norm (7);  v.treble = norm (8);  v.reverb = norm (9); v.delay = norm (10);
    v.echo  = norm (11); v.fb     = norm (12); v.mix   = norm (13); v.out  = norm (14); v.gate = norm (15);

    // SAMPLE RATE: the picture steps at a lower frame rate
    const float fps = 30.0f - 24.0f * v.rate;
    const double tAnim = v.rate > 0.05f ? std::floor (t * fps) / fps : t;

    // COMPRESS and CRUSH both press him. Goo grows from 0.7 and he is gone by 0.8.
    const float s = 1.0f - (1.0f - v.comp) * (1.0f - v.crush);
    const float goo = juce::jlimit (0.0f, 1.0f, (s - 0.7f) / 0.25f);
    const float fade = 1.0f - juce::jlimit (0.0f, 1.0f, goo / 0.4f);

    // BEAT: the DAW's tempo when playing, otherwise a steady 120 BPM
    const bool hasTempo = proc.bpmNow.load() > 20.0f;
    float beatFrac = hasTempo ? proc.beatPos.load() : (float) std::fmod (t * 2.0, 1.0);
    const float beat = std::pow (1.0f - beatFrac, 3.0f);
    const float sixteenth = hasTempo ? (float) std::fmod ((double) beatFrac * 4.0, 1.0)
                                     : (float) std::fmod (t * 8.0, 1.0);

    // frequency content of the output, smoothed so the waves don't flicker
    smoothLow   += 0.2f * (proc.bandLow.load()  - smoothLow);
    smoothHigh  += 0.2f * (proc.bandHigh.load() - smoothHigh);
    smoothLevel += 0.2f * (proc.outLevel.load() - smoothLevel);
    const float highRatio = smoothHigh / (smoothLow + smoothHigh + 1.0e-5f);

    if (backdrop.isNull())
        buildBackdrop();
    g.drawImageAt (backdrop, 0, 0);

    const auto sF = stage.toFloat();
    const float cx = sF.getCentreX();
    const Layout L = makeLayout (sF);

    drawChamber (g, sF, s, beat, v.bass, v.treble, t, highRatio, smoothLevel);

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

    // the monster stands on the plate. Bass hits make him crouch; the beat bounces him.
    const float crouch = v.bass * beat * 0.07f;
    const float fullH = sF.getHeight() * 0.68f, fullW = fullH * 0.8f;
    const juce::Rectangle<float> full (cx - fullW * 0.5f, L.plateTop + 0.072f * fullH - fullH, fullW, fullH);
    const float sx = 1.0f + 0.5f * s + crouch * 0.6f;
    const float sy = juce::jlimit (0.2f, 1.0f, (1.0f - 0.8f * s) * (1.0f - crouch));
    const juce::Rectangle<float> dest (full.getCentreX() - full.getWidth() * sx * 0.5f,
                                       full.getBottom() - full.getHeight() * sy - beat * 4.0f,
                                       full.getWidth() * sx, full.getHeight() * sy);

    drawGoo (g, goo);

    // head tilts with the note he hears (Tune) and nods on each beat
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
    p.tilt = v.tune * std::sin ((float) tAnim * 5.0f) * 0.06f + beat * 0.04f;

    const float flameTop = dest.getY() + 0.04f * dest.getHeight();

    if (fade > 0.001f)
        paintMonster (g, dest, tAnim, p, goo, v);

    // THE PRESS: starts at the top when Compress rises and travels all the way down to the plate
    const float restBottom = full.getY() + 0.04f * full.getHeight() - 4.0f;
    const float pressBottom = restBottom + (L.plateTop - restBottom) * smooth01 ((s - 0.05f) / 0.95f);
    drawPress (g, sF, pressBottom, s);

    // BEAT GATE: the chamber strobes dark on the off-part of each 1/16 when the gate is on
    if (v.gate > 0.01f)
    {
        const bool closed = sixteenth >= 0.6f;
        const juce::Rectangle<float> chamber (cx - 170.0f, sF.getY() + 26.0f, 340.0f, L.floorY - sF.getY() - 26.0f);
        g.setColour (juce::Colour (0xff000000).withAlpha (closed ? 0.55f * v.gate : 0.0f));
        g.fillRoundedRectangle (chamber, 12.0f);

        // a little 1/16 marker bar along the bottom of the stage
        const float px = sF.getX() + 20.0f + sixteenth * (sF.getWidth() - 40.0f);
        g.setColour (juce::Colour (kColours[15]).withAlpha (0.8f * v.gate));
        g.fillRect (px - 2.0f, sF.getBottom() - 6.0f, 4.0f, 6.0f);
    }

    if (fade > 0.001f)
    {
        // TREBLE: embers fly off his flames
        const int embers = (int) std::round (v.treble * 20.0f);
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
                                    float bass, float treble, double t, float highRatio, float bandLevel)
{
    const float cx = area.getCentreX();
    const Layout L = makeLayout (area);
    const juce::Rectangle<float> chamber (cx - 170.0f, area.getY() + 26.0f, 340.0f, L.floorY - area.getY() - 26.0f);

    // glass tube, flashing purple on each beat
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
        streak.lineTo (x + 20.0f, chamber.getBottom() - 90.0f);
        streak.lineTo (x - 20.0f, chamber.getBottom() - 90.0f);
        streak.closeSubPath();
        g.fillPath (streak);
    }
    g.setColour (juce::Colour (0xffa8c8ff).withAlpha (0.45f));
    g.drawRoundedRectangle (chamber, 12.0f, 2.0f);

    // floor grate
    g.setColour (juce::Colour (0xff2a2a3a));
    g.fillRect (chamber.getX(), L.floorY - 8.0f, chamber.getWidth(), 8.0f);
    g.setColour (juce::Colour (0xff15151f));
    for (int k = 0; k < 20; ++k)
        g.fillRect (chamber.getX() + 6.0f + (float) k * 16.0f, L.floorY - 6.0f, 8.0f, 4.0f);

    // the plate, with sawtooth teeth on its top
    const juce::Rectangle<float> plate (L.plateX0, L.plateTop, L.plateX1 - L.plateX0, 12.0f);
    g.setColour (juce::Colour (0xff6d7184));
    g.fillRoundedRectangle (plate, 3.0f);
    g.setColour (juce::Colour (0xffa64dff).withAlpha (0.25f * bass * beat));
    g.fillRoundedRectangle (plate.expanded (6.0f, 4.0f), 6.0f);
    g.setColour (juce::Colour (0xff2a2a38));
    for (int k = 0; k < 22; ++k)
    {
        const float x0 = plate.getX() + (float) k * plate.getWidth() / 22.0f;
        juce::Path tooth;
        tooth.addTriangle (x0, plate.getY(), x0 + plate.getWidth() / 22.0f, plate.getY(),
                           x0 + plate.getWidth() / 44.0f, plate.getY() - 6.0f);
        g.fillPath (tooth);
    }

    // speakers. Sound waves leave each cone, coloured by frequency:
    // purple = more bass, hot pink = more treble. Thicker = louder.
    const juce::Colour bassCol (0xffa64dff), trebCol (0xffff4fa0);
    const juce::Colour waveCol = bassCol.interpolatedWith (trebCol, juce::jlimit (0.0f, 1.0f, highRatio * 1.5f));
    const float thick = 2.0f + 3.0f * juce::jlimit (0.0f, 1.0f, bandLevel * 4.0f);

    for (int side = -1; side <= 1; side += 2)
    {
        const float sx = cx + (float) side * 232.0f;
        const float sy = area.getCentreY() - 60.0f;
        const juce::Rectangle<float> box (sx - 42.0f, sy, 84.0f, 120.0f);
        g.setColour (juce::Colour (0xff0d0d16));
        g.fillRoundedRectangle (box, 10.0f);
        g.setColour (juce::Colour (0xff2c2c3e));
        g.drawRoundedRectangle (box, 10.0f, 2.0f);

        const float cone = 24.0f + bass * beat * 12.0f;
        g.setColour (juce::Colour (0xff1c1c2a));
        g.fillEllipse (sx - cone, box.getCentreY() - cone, cone * 2.0f, cone * 2.0f);
        g.setColour (waveCol.withAlpha (0.4f + 0.6f * bass));
        g.drawEllipse (sx - cone, box.getCentreY() - cone, cone * 2.0f, cone * 2.0f, 2.5f);
        g.fillEllipse (sx - 6.0f, box.getCentreY() - 6.0f, 12.0f, 12.0f);

        // waves travel out from the cone toward the chamber
        const float facing = side < 0 ? 0.0f : juce::MathConstants<float>::pi;
        const float spread = 0.55f + 0.5f * (1.0f - highRatio);
        for (int k = 0; k < 5; ++k)
        {
            const float ph = (float) std::fmod (t * (0.8 + 1.2f * bass) + (double) k * 0.2, 1.0);
            const float r = cone + 8.0f + ph * (90.0f + 140.0f * bandLevel);
            const float alpha = (1.0f - ph) * (0.3f + 0.7f * bass);
            if (alpha < 0.01f)
                continue;

            juce::Path wave;
            wave.addCentredArc (sx, box.getCentreY(), r, r, 0.0f, facing - spread, facing + spread, true);
            g.setColour (waveCol.withAlpha (alpha));
            g.strokePath (wave, juce::PathStrokeType (thick * (1.0f - 0.5f * ph), juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }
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
    const juce::Rectangle<float> readout (area.getX() + 14.0f, area.getY() + 70.0f, 128.0f, 54.0f);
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

// The hydraulic press: a shaft and a hazard-striped bar. bottomY is the bar's bottom edge.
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

// Liquid goo. Each stream oozes off the plate at its own speed, stretches, necks thin,
// and snaps off as a falling blob that splashes on the floor. Pools on the floor.
void VocalBuddyEditor::drawGoo (juce::Graphics& g, float goo)
{
    if (goo <= 0.001f)
        return;

    const auto sF = stage.toFloat();
    const Layout L = makeLayout (sF);
    const float t = (float) (juce::Time::getMillisecondCounterHiRes() * 0.001);
    const float e = 1.0f - std::pow (1.0f - goo, 3.0f);
    const float cx = sF.getCentreX();
    const float plateBot = L.plateTop + 12.0f;
    const float dropSpan = L.floorY - plateBot;
    const float plateW = L.plateX1 - L.plateX0;

    // haze
    {
        juce::ColourGradient haze (juce::Colour (0xff9b3df5).withAlpha (0.22f * e), cx, L.floorY,
                                   juce::Colours::transparentBlack, cx, L.floorY - 260.0f, true);
        g.setGradientFill (haze);
        g.fillRect (sF);
    }

    // the coat of goo on the plate
    g.setColour (juce::Colour (0xff7a2cc0).withAlpha (0.9f * e));
    g.fillRoundedRectangle (L.plateX0, L.plateTop - 2.0f, plateW * e, 16.0f, 6.0f);

    // streams: each one has its own speed, length and gravity
    for (int i = 0; i < 18; ++i)
    {
        const juce::uint32 seed = (juce::uint32) (i * 17 + 3);
        const float h1 = hash01 (seed), h2 = hash01 (seed + 1u), h3 = hash01 (seed + 2u);
        const float x = L.plateX0 + 8.0f + (float) i * (plateW - 16.0f) / 17.0f;

        const float speed = 0.45f + 0.9f * h1;                       // cycles per second
        const float phase = (float) std::fmod (t * speed + h2 * 7.0f, 1.0);
        const float maxLen = e * dropSpan * (0.2f + 0.5f * h3);

        // oozing: the stream grows, then its neck thins before it breaks
        const float grow = smooth01 (phase / 0.6f);
        const float len = maxLen * grow;
        const float neck = 1.0f - 0.6f * juce::jlimit (0.0f, 1.0f, (phase - 0.6f) / 0.4f);
        const float w = (3.0f + 4.0f * h2) * neck;

        if (len > 0.5f && w > 0.4f)
        {
            juce::Path stream;
            stream.startNewSubPath (x - w * 0.5f, plateBot);
            stream.lineTo (x + w * 0.5f, plateBot);
            stream.lineTo (x + w * 0.5f * 0.5f, plateBot + len);
            stream.lineTo (x - w * 0.5f * 0.5f, plateBot + len);
            stream.closeSubPath();
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc070ff), x, plateBot,
                                                     juce::Colour (0xff4a0f80), x, plateBot + len, false));
            g.fillPath (stream);

            // the bead at the tip, growing as the stream fills
            const float br = 2.5f + 3.0f * h1 * grow;
            g.setColour (juce::Colour (0xff9b3df5));
            g.fillEllipse (x - br, plateBot + len - br, br * 2.0f, br * 2.0f);
        }

        // the blob breaks off and falls with gravity, then splashes on the floor
        if (phase > 0.6f)
        {
            const float f = (phase - 0.6f) / 0.4f;
            const float gravity = 0.8f + 1.2f * h3;
            const float y0 = plateBot + maxLen;
            const float fallY = y0 + (L.floorY - y0) * gravity * f * f;
            const float br = 3.0f + 4.0f * h1;

            // stretched drop shape as it accelerates
            const float stretch = 1.0f + 1.2f * f;
            g.setColour (juce::Colour (0xff9b3df5));
            g.fillEllipse (x - br, fallY - br * stretch, br * 2.0f, br * 2.0f * stretch);
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.fillEllipse (x - br * 0.5f, fallY - br * stretch * 0.7f, br * 0.6f, br * 0.5f);

            // the splash when it lands: little droplets arc out and fall back
            if (f > 0.95f)
            {
                const float k = (f - 0.95f) / 0.05f;
                for (int d = 0; d < 4; ++d)
                {
                    const float dx = ((float) d - 1.5f) * 12.0f * k;
                    const float dy = -26.0f * k * (1.0f - k) * 4.0f + 2.0f;
                    g.setColour (juce::Colour (0xffa64dff).withAlpha (0.9f * (1.0f - k)));
                    g.fillEllipse (x + dx - 2.5f, L.floorY - 6.0f + dy - 2.5f, 5.0f, 5.0f);
                }
            }
        }
    }

    // falling droplets while the goo is on the plate
    for (int j = 0; j < 16; ++j)
    {
        const juce::uint32 seed = (juce::uint32) (j * 31 + 7);
        const float h = hash01 (seed);
        const float phase = (float) std::fmod (t * (0.6f + 0.5f * h) + h, 1.0);
        const float x = L.plateX0 + hash01 (seed + 2u) * plateW * e;
        const float y = plateBot + phase * phase * dropSpan;
        const float r = 2.5f + 2.5f * h;

        g.setColour (juce::Colour (0xffa64dff).withAlpha (e * (1.0f - 0.3f * phase)));
        g.fillEllipse (x - r * 0.8f, y - r * 1.4f, r * 1.6f, r * 2.8f);
    }

    // the pool on the floor: a wobbling edge that spreads out and ripples
    const float poolW = 170.0f * e;
    juce::Path pool;
    for (int i = 0; i <= 64; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 64.0f;
        const float wob = 1.0f + 0.06f * std::sin (a * 5.0f + t * 3.0f) + 0.03f * std::sin (a * 9.0f - t * 2.0f);
        const float x = cx + std::cos (a) * poolW * wob;
        const float y = L.floorY - 6.0f + std::sin (a) * 14.0f * e * wob;
        if (i == 0) pool.startNewSubPath (x, y);
        else        pool.lineTo (x, y);
    }
    pool.closeSubPath();

    g.setColour (juce::Colour (0xff1a0530));
    g.fillPath (pool);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb060ff), cx, L.floorY - 6.0f,
                                             juce::Colour (0xff3a0a66), cx, L.floorY + 12.0f, true));
    g.fillPath (pool);
    g.setColour (juce::Colours::white.withAlpha (0.35f * e));
    g.fillEllipse (cx - poolW * 0.45f, L.floorY - 12.0f, poolW * 0.5f, 4.0f + 2.0f * e);

    // stains that run down the glass from the top of the chamber
    for (int k = 0; k < 10; ++k)
    {
        const float x = cx - 150.0f + hash01 ((juce::uint32) (k * 5 + 11)) * 300.0f;
        const float len = e * (60.0f + 220.0f * hash01 ((juce::uint32) (k * 5 + 12)));
        const float top = sF.getY() + 40.0f;
        g.setColour (juce::Colour (0xff8a2be2).withAlpha (0.45f * e));
        g.drawLine (x, top, x, top + len, 3.0f + 2.0f * hash01 ((juce::uint32) (k + 9)));
        g.setColour (juce::Colour (0xff9b3df5).withAlpha (0.7f * e));
        g.fillEllipse (x - 5.0f, top + len - 5.0f, 10.0f, 10.0f);
    }
}

// ======================= MONSTER =======================

// The monster in a 400x500 picture. The feet stand at about y = 466.
void VocalBuddyEditor::renderMonster (juce::Graphics& g, double t, const MonsterPose& p)
{
    const float tt = (float) t;

    const juce::Colour leather (0xff15101d), leatherHi (0xff2a2038), leatherLo (0xff0b0812);
    const juce::Colour purple (0xffa64dff), purpleDeep (0xff2a0850);
    const juce::Colour bone (0xffe2dbeb), boneDark (0xff9a92a8), boneShade (0xff5d5670);
    const juce::Colour steel (0xffa9afc2), outline (0xff06020a);
    const juce::Colour fireHot (0xffff9a2e), fireCore (0xfffff3b0);

    // aura on each beat
    g.setColour (purple.withAlpha (0.06f + 0.2f * p.beat));
    g.fillEllipse (110.0f, 50.0f, 180.0f, 380.0f);

    // ---- LEGS (behind the torso) ----
    for (int side = -1; side <= 1; side += 2)
    {
        const float sd = (float) side;
        const juce::Point<float> hip (200.0f + sd * 28.0f, 336.0f);
        const juce::Point<float> knee (200.0f + sd * 36.0f, 402.0f);
        const juce::Point<float> ankle (200.0f + sd * 38.0f, 446.0f);

        juce::Path thigh, shin;
        thigh.startNewSubPath (hip);
        thigh.lineTo (knee);
        shin.startNewSubPath (knee);
        shin.lineTo (ankle);

        g.setColour (outline);
        g.strokePath (thigh, juce::PathStrokeType (54.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath (shin,  juce::PathStrokeType (44.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (leather);
        g.strokePath (thigh, juce::PathStrokeType (50.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath (shin,  juce::PathStrokeType (40.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (leatherHi.withAlpha (0.6f));
        g.drawLine (hip.x - sd * 8.0f, hip.y + 10.0f, knee.x - sd * 8.0f, knee.y - 10.0f, 2.0f);
        g.drawLine (knee.x - sd * 8.0f, knee.y + 8.0f, ankle.x - sd * 8.0f, ankle.y - 10.0f, 2.0f);

        // boot with a purple sole
        g.setColour (outline);
        g.fillRoundedRectangle (ankle.x - 27.0f, 436.0f, 56.0f, 34.0f, 9.0f);
        g.setColour (leatherLo);
        g.fillRoundedRectangle (ankle.x - 25.0f, 438.0f, 52.0f, 30.0f, 8.0f);
        g.setColour (purple);
        g.fillRoundedRectangle (ankle.x - 27.0f, 462.0f, 56.0f, 8.0f, 3.0f);
    }

    // ---- TORSO: leather jacket with lapels, zipper and pecs ----
    juce::Path torso;
    torso.startNewSubPath (168.0f, 176.0f);
    torso.lineTo (232.0f, 176.0f);
    torso.lineTo (282.0f, 198.0f);
    torso.lineTo (272.0f, 262.0f);
    torso.lineTo (258.0f, 336.0f);
    torso.lineTo (142.0f, 336.0f);
    torso.lineTo (128.0f, 262.0f);
    torso.lineTo (118.0f, 198.0f);
    torso.closeSubPath();

    g.setGradientFill (juce::ColourGradient (leatherHi, 200.0f, 180.0f, leatherLo, 200.0f, 336.0f, false));
    g.fillPath (torso);
    g.setColour (outline);
    g.strokePath (torso, juce::PathStrokeType (4.0f));

    g.setColour (leatherHi.brighter (0.25f));
    for (int side = -1; side <= 1; side += 2)
    {
        juce::Path pec;
        pec.startNewSubPath (200.0f + (float) side * 6.0f, 220.0f);
        pec.quadraticTo (200.0f + (float) side * 46.0f, 206.0f, 200.0f + (float) side * 58.0f, 236.0f);
        g.strokePath (pec, juce::PathStrokeType (2.5f));
    }

    for (int side = -1; side <= 1; side += 2)
    {
        juce::Path lapel;
        const float sd = (float) side;
        lapel.startNewSubPath (200.0f + sd * 4.0f, 180.0f);
        lapel.lineTo (200.0f + sd * 34.0f, 186.0f);
        lapel.lineTo (200.0f + sd * 20.0f, 272.0f);
        lapel.closeSubPath();
        g.setColour (leatherLo);
        g.fillPath (lapel);
        g.setColour (outline);
        g.strokePath (lapel, juce::PathStrokeType (2.0f));
    }

    g.setColour (purple);
    g.drawLine (200.0f, 186.0f, 200.0f, 332.0f, 2.5f);
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.fillRect (199.0f, 190.0f + std::fmod (tt * 40.0f, 130.0f), 2.0f, 6.0f);

    // chest glow pulses with BASS and the beat
    g.setColour (purple.withAlpha (0.10f + 0.40f * p.bass * (0.5f + 0.5f * p.beat)));
    g.fillEllipse (160.0f, 226.0f, 80.0f, 62.0f);

    // shoulder pads
    for (int side = -1; side <= 1; side += 2)
    {
        const float x = side < 0 ? 104.0f : 264.0f;
        g.setColour (outline);
        g.fillEllipse (x - 1.0f, 186.0f, 46.0f, 36.0f);
        g.setColour (leatherHi);
        g.fillEllipse (x + 1.0f, 188.0f, 42.0f, 32.0f);
        g.setColour (purple.withAlpha (0.5f));
        g.drawEllipse (x + 1.0f, 188.0f, 42.0f, 32.0f, 1.5f);
    }

    // belt with a steel buckle
    g.setColour (outline);
    g.fillRect (142.0f, 320.0f, 116.0f, 14.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, 188.0f, 316.0f, steel, 214.0f, 336.0f, false));
    g.fillRoundedRectangle (186.0f, 316.0f, 28.0f, 22.0f, 3.0f);
    g.setColour (purple);
    g.fillRoundedRectangle (193.0f, 322.0f, 14.0f, 10.0f, 2.0f);

    // ---- ARMS: tapered upper arms, forearms, bony hands and chains. SPEED makes them wave faster. ----
    for (int side = -1; side <= 1; side += 2)
    {
        const float sd = (float) side;
        const float wave = std::sin (tt * (1.5f + 3.0f * p.speed) + (side > 0 ? 1.7f : 0.0f));
        const float amp = 0.12f + 0.5f * p.speed;

        const juce::Point<float> sh (200.0f + sd * 76.0f, 206.0f);
        const juce::Point<float> el (200.0f + sd * (116.0f + 6.0f * wave * amp), 292.0f + 4.0f * wave * amp);
        const juce::Point<float> wr (200.0f + sd * (126.0f + 18.0f * wave * amp), 362.0f - 8.0f * std::abs (wave) * amp);

        juce::Path up, fore;
        up.startNewSubPath (sh);
        up.lineTo (el);
        fore.startNewSubPath (el);
        fore.lineTo (wr);

        g.setColour (outline);
        g.strokePath (up,   juce::PathStrokeType (42.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath (fore, juce::PathStrokeType (34.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (leather);
        g.strokePath (up,   juce::PathStrokeType (38.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath (fore, juce::PathStrokeType (30.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (leatherHi);
        g.fillEllipse (el.x - 16.0f, el.y - 16.0f, 32.0f, 32.0f);
        g.setColour (purple.withAlpha (0.7f));
        g.fillRect (wr.x - 16.0f, wr.y - 26.0f, 32.0f, 4.0f);

        // bony hand: a palm and four splayed fingers along the forearm
        const float handAng = std::atan2 (wr.y - el.y, wr.x - el.x);
        juce::Path palm;
        palm.addEllipse (wr.x - 12.0f, wr.y - 11.0f, 24.0f, 22.0f);
        g.setColour (outline);
        g.strokePath (palm, juce::PathStrokeType (3.0f));
        g.setColour (bone);
        g.fillPath (palm);

        for (int f = 0; f < 4; ++f)
        {
            const float fa = handAng + (-0.42f + 0.28f * (float) f);
            const float fl = 16.0f - 2.0f * std::abs (1.5f - (float) f);
            const float bx = wr.x + std::cos (fa) * 8.0f, by = wr.y + std::sin (fa) * 8.0f;
            const float ex = wr.x + std::cos (fa) * (8.0f + fl), ey = wr.y + std::sin (fa) * (8.0f + fl);
            g.setColour (outline);
            g.drawLine (bx, by, ex, ey, 6.0f);
            g.setColour (bone);
            g.drawLine (bx, by, ex, ey, 4.0f);
        }

        // chain: a bezier curve from the wrist, with metal links
        const float endX = 200.0f - sd * 70.0f + wave * 36.0f * amp;
        const float endY = 440.0f + std::sin (tt * 2.0f + sd) * 6.0f;
        const float c1x = wr.x + sd * 36.0f, c1y = wr.y + 80.0f;
        const float c2x = endX - sd * 26.0f, c2y = endY - 70.0f;

        auto bez = [=] (float s) -> juce::Point<float>
        {
            const float a = 1.0f - s;
            return { a * a * a * wr.x + 3.0f * a * a * s * c1x + 3.0f * a * s * s * c2x + s * s * s * endX,
                     a * a * a * wr.y + 3.0f * a * a * s * c1y + 3.0f * a * s * s * c2y + s * s * s * endY };
        };

        const juce::Colour linkCol = steel.interpolatedWith (purple, 0.25f + 0.6f * p.lock);
        for (int k = 0; k < 16; ++k)
        {
            const float s0 = ((float) k + 0.5f) / 16.0f;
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

    // ---- NECK ----
    juce::Path neck;
    neck.startNewSubPath (184.0f, 160.0f);
    neck.lineTo (216.0f, 160.0f);
    neck.lineTo (222.0f, 198.0f);
    neck.lineTo (178.0f, 198.0f);
    neck.closeSubPath();
    g.setGradientFill (juce::ColourGradient (boneDark, 200.0f, 160.0f, boneShade, 200.0f, 198.0f, false));
    g.fillPath (neck);
    g.setColour (outline);
    g.strokePath (neck, juce::PathStrokeType (2.5f));

    // ---- HEAD: flames, skull, face. The whole head tilts with the note and nods on the beat. ----
    g.saveState();
    g.addTransform (juce::AffineTransform::rotation (p.tilt, 200.0f, 130.0f));

    // flames: two layers, purple to orange with a bright core. OUTPUT = taller, DISTORT = flicker.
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
            f.startNewSubPath (bx - 11.0f * wide, 84.0f);
            f.quadraticTo (bx - 16.0f * wide, 84.0f - h * 0.5f, bx + wob * wide, 84.0f - h);
            f.quadraticTo (bx + 16.0f * wide, 84.0f - h * 0.5f, bx + 11.0f * wide, 84.0f);
            f.closeSubPath();

            if (layer == 0)
                g.setGradientFill (juce::ColourGradient (purple, bx, 84.0f - h, fireHot, bx, 84.0f, false));
            else
                g.setGradientFill (juce::ColourGradient (fireCore.withAlpha (0.9f), bx, 84.0f - h, fireHot, bx, 84.0f, false));
            g.fillPath (f);
        }
    }

    // skull
    g.setGradientFill (juce::ColourGradient (bone.brighter (0.2f), 170.0f, 70.0f, boneShade, 226.0f, 178.0f, false));
    g.fillEllipse (152.0f, 70.0f, 96.0f, 104.0f);

    g.setColour (boneShade.withAlpha (0.45f));
    g.fillEllipse (160.0f, 128.0f, 34.0f, 24.0f);
    g.fillEllipse (206.0f, 128.0f, 34.0f, 24.0f);
    g.fillEllipse (152.0f, 98.0f, 16.0f, 36.0f);
    g.fillEllipse (232.0f, 98.0f, 16.0f, 36.0f);

    // the dark gap under the skull, and the jaw (drops with OUTPUT)
    const float jaw = 8.0f * p.out;
    g.setColour (outline);
    g.fillRoundedRectangle (176.0f, 150.0f, 48.0f, 10.0f + jaw * 1.5f, 4.0f);

    const juce::Rectangle<float> jawR (168.0f, 152.0f + jaw * 0.6f, 64.0f, 32.0f);
    g.setColour (bone);
    g.fillRoundedRectangle (jawR, 14.0f);
    g.setColour (outline);
    g.drawRoundedRectangle (jawR, 14.0f, 3.0f);

    for (int k = 0; k < 6; ++k)
    {
        g.setColour (boneDark);
        g.fillRoundedRectangle (174.0f + (float) k * 9.0f, jawR.getY() + 2.0f, 6.0f, 9.0f, 1.5f);
    }

    juce::Path brow;
    brow.startNewSubPath (166.0f, 112.0f);
    brow.quadraticTo (200.0f, 102.0f, 234.0f, 112.0f);
    g.setColour (outline);
    g.strokePath (brow, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // eye sockets with purple glow. TUNE locks the pupils into squares.
    for (int side = -1; side <= 1; side += 2)
    {
        const float ex = 200.0f + (float) side * 22.0f, ey = 124.0f;
        g.setColour (outline);
        g.fillEllipse (ex - 18.0f, ey - 15.0f, 36.0f, 30.0f);

        if (p.xEyes)
        {
            g.setColour (purple);
            g.drawLine (ex - 7.0f, ey - 7.0f, ex + 7.0f, ey + 7.0f, 3.0f);
            g.drawLine (ex - 7.0f, ey + 7.0f, ex + 7.0f, ey - 7.0f, 3.0f);
            continue;
        }

        const float wx = p.wander * 4.0f;
        g.setGradientFill (juce::ColourGradient (purple.withAlpha (0.95f), ex + wx, ey,
                                                 purpleDeep.withAlpha (0.0f), ex + wx + 20.0f, ey, true));
        g.fillEllipse (ex - 16.0f, ey - 13.0f, 32.0f, 26.0f);

        g.setColour (juce::Colours::white);
        if (p.lock > 0.5f)
            g.fillRect (ex + wx - 3.0f, ey - 4.0f, 6.0f, 8.0f);
        else
            g.fillEllipse (ex + wx - 3.0f, ey - 3.0f, 6.0f, 6.0f);
    }

    juce::Path nose;
    nose.startNewSubPath (200.0f, 142.0f);
    nose.lineTo (193.0f, 156.0f);
    nose.lineTo (200.0f, 160.0f);
    nose.lineTo (207.0f, 156.0f);
    nose.closeSubPath();
    g.setColour (outline);
    g.fillPath (nose);

    g.restoreState();
}

// ======================= PAINT THE MONSTER (with effects) =======================

// The monster picture with the effect looks:
//  DELAY = ghost copies spread out in every direction (golden-angle spiral)
//  DISTORT = slices and a flash bar; CRUSH / BITS / RATE = chunky pixels
//  DRY/WET = how solid he is
// He is completely gone once goo is at full strength (fade reaches zero by goo = 0.4).
void VocalBuddyEditor::paintMonster (juce::Graphics& g, juce::Rectangle<float> dest, double t,
                                     const MonsterPose& p, float goo, const MonsterVals& v)
{
    const float fade = 1.0f - juce::jlimit (0.0f, 1.0f, goo / 0.4f);
    if (fade <= 0.001f)
        return;

    monsterImg.clear (monsterImg.getBounds());
    {
        juce::Graphics gi (monsterImg);
        renderMonster (gi, t, p);
    }

    const float alpha = (0.35f + 0.65f * v.mix) * fade;

    // DELAY: ghost copies spread out in every direction, fading with Feedback
    const int nGhost = juce::jlimit (0, 8, (int) std::round (v.delay * 8.0f));
    const float spacing = 16.0f + v.echo * 40.0f;
    for (int k = nGhost; k >= 1; --k)
    {
        const float ang = (float) k * 2.39996f;
        const float dist = spacing * (float) k;
        const float dx = std::cos (ang) * dist;
        const float dy = std::sin (ang) * dist * 0.7f;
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

    // CRUSH / BIT DEPTH / SAMPLE RATE: chunky pixels. Built as a small image and scaled up,
    // which is much faster than drawing a rectangle per pixel.
    if (v.crush > 0.02f)
    {
        const int n = juce::jlimit (8, 90, (int) std::round (juce::jmap (v.rate, 90.0f, 10.0f)));
        const int rows = juce::roundToInt (n * 1.25f);
        const int levels = juce::jlimit (2, 32, (int) std::round (juce::jmap (v.bits, 32.0f, 2.0f)));
        const float lv = (float) (levels - 1);

        juce::Image small (juce::Image::ARGB, n, rows, true);
        auto src = monsterImg.rescaled (n, rows, juce::Graphics::mediumResamplingQuality);

        for (int y = 0; y < rows; ++y)
        {
            for (int x = 0; x < n; ++x)
            {
                const auto c = src.getPixelAt (x, y);
                if (c.getAlpha() < 24)
                    continue;

                const auto q = juce::Colour::fromFloatRGBA (std::round (c.getFloatRed()   * lv) / lv,
                                                            std::round (c.getFloatGreen() * lv) / lv,
                                                            std::round (c.getFloatBlue()  * lv) / lv,
                                                            c.getFloatAlpha());
                small.setPixelAt (x, y, q);
            }
        }

        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.setOpacity (alpha * v.crush);
        g.drawImage (small, dest);
        g.setOpacity (1.0f);
    }
}
