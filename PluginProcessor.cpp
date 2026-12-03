#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

// Which notes are allowed in each scale (relative to the chosen key)
static const bool kScale[5][12] = {
    { 1,1,1,1,1,1,1,1,1,1,1,1 },   // Chromatic
    { 1,0,1,0,1,1,0,1,0,1,0,1 },   // Major
    { 1,0,1,1,0,1,0,1,1,0,1,0 },   // Minor
    { 1,0,1,0,1,0,0,1,0,1,0,0 },   // Major Pentatonic
    { 1,0,0,1,0,1,0,1,0,0,1,0 }    // Minor Pentatonic
};

VocalBuddyProcessor::VocalBuddyProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout VocalBuddyProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto add = [&layout] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 100.0f, 1.0f), def));
    };

    add ("tune",     "Tune",     0.0f);    // 0 = off, 100 = fully snapped to notes
    add ("speed",    "Speed",   40.0f);    // 0 = slow and natural, 100 = instant and robotic
    add ("compress", "Compress", 30.0f);
    add ("distort",  "Distort",   0.0f);
    add ("bass",     "Bass",     50.0f);   // 50 = flat
    add ("treble",   "Treble",   50.0f);   // 50 = flat
    add ("reverb",   "Reverb",    0.0f);   // 0 = dry, 100 = big room
    add ("output",   "Output",   50.0f);   // 50 = 0 dB

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "key", 1 }, "Key",
        StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "scale", 1 }, "Scale",
        StringArray { "Chromatic", "Major", "Minor", "Major Pent", "Minor Pent" }, 0));

    return layout;
}

void VocalBuddyProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    env = 0.0f;
    unvoicedHops = 0;
    reverb.setSampleRate (sr);
    reverb.reset();

    for (int c = 0; c < 2; ++c)
    {
        lowShelf[c].reset();
        highShelf[c].reset();
        inBuf[c].assign ((size_t) kBuf, 0.0f);
        outAcc[c].assign ((size_t) kBuf, 0.0f);
    }

    detBuf.assign ((size_t) kDet, 0.0f);
    yinX.assign ((size_t) kDet, 0.0f);
    yinD.assign ((size_t) kDet, 0.0f);
    yinC.assign ((size_t) kDet, 0.0f);

    sampleCounter = 0;
    lastC = 0;
    nextGrain = 0.0;
    hopCounter = 0;
    voiced = false;
    grainActive = false;
    hasLattice = false;
    curPeriod = (float) (sr / 200.0);
    targetShift = 0.0f;
    shiftSemis = 0.0f;
    voicedMix = 0.0f;

    // fixed delay (about 30 ms) so the autotune has room to look ahead.
    // We tell the host about it so it can line recordings back up.
    latency = (int) std::round (0.030 * sr);
    setLatencySamples (latency);

    distSmooth.reset (sr, 0.03);
    outSmooth.reset (sr, 0.03);
    distSmooth.setCurrentAndTargetValue (apvts.getRawParameterValue ("distort")->load() / 100.0f);
    outSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain ((apvts.getRawParameterValue ("output")->load() - 50.0f) / 50.0f * 12.0f));
}

bool VocalBuddyProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

// ======================= AUTOTUNE =======================

// Finds the pitch of the voice (YIN method) and works out how far to
// move it so it lands on the nearest allowed note.
void VocalBuddyProcessor::detectPitch (long long idx, int key, int scaleIdx, float amount)
{
    // If detection briefly fails, keep the last note for a few steps instead of dropping out
    auto markUnvoiced = [this]()
    {
        if (++unvoicedHops >= 3)
            voiced = false;
    };

    const int W = 1024;
    const int tauMax = juce::jmin ((int) (sampleRate / 90.0), kDet - W - 2);
    const int tauMin = juce::jmax (2, (int) (sampleRate / 1000.0));
    const int total = W + tauMax + 1;

    float* x = yinX.data();
    for (int i = 0; i < total; ++i)
        x[i] = detBuf[(size_t) ((idx - total + 1 + i) & kDetMask)];

    // too quiet = no singing happening
    float energy = 0.0f;
    for (int j = total - W; j < total; ++j)
        energy += x[j] * x[j];

    if (energy / (float) W < 1.0e-5f)
    {
        markUnvoiced();
        return;
    }

    float* d  = yinD.data();
    float* cm = yinC.data();
    d[0] = 0.0f;
    cm[0] = 1.0f;
    float running = 0.0f;

    for (int tau = 1; tau <= tauMax; ++tau)
    {
        float sum = 0.0f;
        const float* a = x;
        const float* b = x + tau;
        for (int j = 0; j < W; ++j)
        {
            const float diff = a[j] - b[j];
            sum += diff * diff;
        }
        d[tau] = sum;
        running += sum;
        cm[tau] = running > 0.0f ? sum * (float) tau / running : 1.0f;
    }

    int best = -1;
    for (int tau = tauMin; tau < tauMax; ++tau)
    {
        if (cm[tau] < 0.15f)
        {
            while (tau + 1 < tauMax && cm[tau + 1] < cm[tau])
                ++tau;
            best = tau;
            break;
        }
    }

    if (best < 0)
    {
        markUnvoiced();
        return;
    }

    float tauF = (float) best;
    if (best > 1 && best < tauMax)
    {
        const float s0 = cm[best - 1], s1 = cm[best], s2 = cm[best + 1];
        const float den = 2.0f * (s0 - 2.0f * s1 + s2);
        if (std::abs (den) > 1.0e-9f)
            tauF += (s0 - s2) / den;
    }

    const float freq = (float) sampleRate / tauF;
    if (freq < 80.0f || freq > 1000.0f)
    {
        markUnvoiced();
        return;
    }

    const bool wasVoiced = voiced;
    voiced = true;
    unvoicedHops = 0;
    curPeriod = wasVoiced ? 0.7f * curPeriod + 0.3f * tauF : tauF;

    const float midi = 69.0f + 12.0f * std::log2 (freq / 440.0f);
    const int base = (int) std::round (midi);

    float bestNote = (float) base;
    float bestDist = 1.0e9f;
    for (int cand = base - 6; cand <= base + 6; ++cand)
    {
        const int pc = (((cand - key) % 12) + 12) % 12;
        if (! kScale[scaleIdx][pc])
            continue;

        const float dist = std::abs ((float) cand - midi);
        if (dist < bestDist)
        {
            bestDist = dist;
            bestNote = (float) cand;
        }
    }

    targetShift = juce::jlimit (-12.0f, 12.0f, amount * (bestNote - midi));

    if (! wasVoiced)
        shiftSemis = targetShift;
}

// Cuts out a little slice of the voice (2 pitch-periods long) and adds it
// into the output. Placing slices closer or further apart changes the pitch.
void VocalBuddyProcessor::fireGrain (long long idx, int chs)
{
    const float ratio = std::pow (2.0f, shiftSemis / 12.0f);
    const int maxPeriod = (int) (sampleRate / 90.0) + 2;
    const int T0 = juce::jlimit (16, maxPeriod, (int) std::round (curPeriod));
    const double tOut = (double) curPeriod / (double) ratio;

    const long long desired = idx + T0 - latency;
    long long c = desired;

    if (hasLattice)
    {
        const long long k = std::llround ((double) (desired - lastC) / (double) T0);
        c = lastC + k * T0;
    }

    while (c + T0 > idx)
        c -= T0;
    while (c - T0 < idx - kBuf / 2)
        c += T0;

    lastC = c;
    hasLattice = true;

    const float scale = 1.0f / ratio;
    const int len = 2 * T0;

    for (int j = 0; j < len; ++j)
    {
        const float w = scale * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * ((float) j + 0.5f) / (float) len));
        const long long src = c - T0 + j;
        const size_t dst = (size_t) ((idx + j) & kMask);

        for (int ch = 0; ch < chs; ++ch)
            outAcc[ch][dst] += w * inBuf[ch][(size_t) (src & kMask)];
    }

    nextGrain += tOut;
    if (nextGrain < (double) idx)
        nextGrain = (double) idx + tOut;
}

void VocalBuddyProcessor::runAutoTune (juce::AudioBuffer<float>& buffer, float tune, float speed, int key, int scaleIdx)
{
    const int num = buffer.getNumSamples();
    const int chs = juce::jmin (buffer.getNumChannels(), 2);
    const bool active = tune > 0.1f;

    // 0-60 on the knob: pull toward the note, fully snapped by 60.
    // 60-100: the snap also gets faster and harder (robotic, stair-stepped).
    const float amount = juce::jlimit (0.0f, 1.0f, tune / 60.0f);
    const float hard   = juce::jlimit (0.0f, 1.0f, (tune - 60.0f) / 40.0f);
    const float effSpeed = speed + (100.0f - speed) * hard;

    // retune speed: slow (0.25 s) to instant (2 ms, down to 0.5 ms at full hard)
    const float tau = 0.25f * std::pow (0.002f / 0.25f, effSpeed / 100.0f) * (1.0f - 0.75f * hard);
    const float shiftCoef = 1.0f - std::exp (-1.0f / (tau * (float) sampleRate));
    const float mixCoef   = 1.0f - std::exp (-1.0f / (0.008f * (float) sampleRate));

    float* ptr[2] { nullptr, nullptr };
    for (int c = 0; c < chs; ++c)
        ptr[c] = buffer.getWritePointer (c);

    for (int i = 0; i < num; ++i)
    {
        const long long idx = sampleCounter;

        float mono = 0.0f;
        for (int c = 0; c < chs; ++c)
        {
            const float x = ptr[c][i];
            inBuf[c][(size_t) (idx & kMask)] = x;
            mono += x;
        }
        detBuf[(size_t) (idx & kDetMask)] = mono / (float) juce::jmax (1, chs);

        if (active)
        {
            if (++hopCounter >= 256)
            {
                hopCounter = 0;
                detectPitch (idx, key, scaleIdx, amount);
            }
        }
        else
        {
            voiced = false;
            unvoicedHops = 0;
        }

        shiftSemis += shiftCoef * (targetShift - shiftSemis);

        const float mixTarget = (active && voiced) ? 1.0f : 0.0f;
        voicedMix += mixCoef * (mixTarget - voicedMix);

        if (active && voiced)
        {
            if (! grainActive)
            {
                grainActive = true;
                hasLattice = false;
                nextGrain = (double) idx;
            }

            if ((double) idx >= nextGrain)
                fireGrain (idx, chs);
        }
        else
        {
            grainActive = false;
        }

        for (int c = 0; c < chs; ++c)
        {
            const size_t pos = (size_t) (idx & kMask);
            const float wet = outAcc[c][pos];
            outAcc[c][pos] = 0.0f;
            const float dry = inBuf[c][(size_t) ((idx - latency) & kMask)];
            ptr[c][i] = dry + voicedMix * (wet - dry);
        }

        ++sampleCounter;
    }
}

// ======================= MAIN PROCESSING =======================

void VocalBuddyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n        = buffer.getNumSamples();
    const int channels = juce::jmin (buffer.getNumChannels(), 2);

    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    const float comp   = get ("compress") / 100.0f;
    const float dist   = get ("distort") / 100.0f;
    const float bassDb = (get ("bass")   - 50.0f) / 50.0f * 12.0f;
    const float trebDb = (get ("treble") - 50.0f) / 50.0f * 12.0f;
    const float outDb  = (get ("output") - 50.0f) / 50.0f * 12.0f;

    // ---- Autotune goes first ----
    runAutoTune (buffer, get ("tune"), get ("speed"),
                 juce::jlimit (0, 11, (int) get ("key")),
                 juce::jlimit (0, 4, (int) get ("scale")));

    distSmooth.setTargetValue (dist);
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (outDb));

    // ---- EQ (bass shelf at 150 Hz, treble shelf at 6 kHz) ----
    for (int c = 0; c < channels; ++c)
    {
        lowShelf[c].setCoefficients (juce::IIRCoefficients::makeLowShelf (
            sampleRate, 150.0, 0.707, juce::Decibels::decibelsToGain (bassDb)));
        highShelf[c].setCoefficients (juce::IIRCoefficients::makeHighShelf (
            sampleRate, 6000.0, 0.707, juce::Decibels::decibelsToGain (trebDb)));

        lowShelf[c].processSamples (buffer.getWritePointer (c), n);
        highShelf[c].processSamples (buffer.getWritePointer (c), n);
    }

    // ---- Compressor settings ----
    const float thresholdDb = -comp * 30.0f;
    const float ratio       = 1.0f + comp * 5.0f;
    const float makeupDb    = (-thresholdDb) * (1.0f - 1.0f / ratio) * 0.5f;
    const float atk = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate));
    const float rel = 1.0f - std::exp (-1.0f / (0.120f * (float) sampleRate));

    float* data[2] { nullptr, nullptr };
    for (int c = 0; c < channels; ++c)
        data[c] = buffer.getWritePointer (c);

    for (int i = 0; i < n; ++i)
    {
        // compressor
        float peak = 0.0f;
        for (int c = 0; c < channels; ++c)
            peak = juce::jmax (peak, std::abs (data[c][i]));

        env += (peak > env ? atk : rel) * (peak - env);

        const float levelDb = juce::Decibels::gainToDecibels (env, -100.0f);
        const float over    = levelDb - thresholdDb;
        const float gainDb  = over > 0.0f ? -over * (1.0f - 1.0f / ratio) : 0.0f;
        const float g       = juce::Decibels::decibelsToGain (gainDb + makeupDb);

        // distortion + output
        const float d     = distSmooth.getNextValue();
        const float o     = outSmooth.getNextValue();
        const float drive = juce::Decibels::decibelsToGain (d * 24.0f);

        for (int c = 0; c < channels; ++c)
        {
            float x = data[c][i] * g;
            if (d > 0.001f)
                x = x * (1.0f - d) + std::tanh (x * drive) * d * 0.7f;
            data[c][i] = x * o;
        }
    }

    // ---- Reverb ----
    const float rev = get ("reverb") / 100.0f;
    if (rev > 0.001f && channels > 0)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize   = 0.3f + 0.6f * rev;
        rp.damping    = 0.5f;
        rp.wetLevel   = rev * 0.35f;
        rp.dryLevel   = 1.0f - rev * 0.15f;
        rp.width      = 1.0f;
        rp.freezeMode = 0.0f;
        reverb.setParameters (rp);

        if (channels == 2)
            reverb.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
        else
            reverb.processMono (buffer.getWritePointer (0), n);
    }
}

juce::StringArray VocalBuddyProcessor::getPresetNames()
{
    return { "Clean Vocal", "Natural Pop", "Hard Tune", "Heavy Tune", "Rap", "Lo-Fi", "Dreamy" };
}

void VocalBuddyProcessor::applyPreset (int index)
{
    // order: tune, speed, compress, distort, bass, treble, reverb, output
    static const float kPresets[7][8] = {
        {   0.0f,  40.0f, 40.0f,  0.0f, 50.0f, 58.0f, 10.0f, 50.0f },   // Clean Vocal
        {  50.0f,  40.0f, 45.0f,  0.0f, 50.0f, 60.0f, 15.0f, 50.0f },   // Natural Pop
        {  75.0f, 100.0f, 50.0f, 10.0f, 50.0f, 55.0f, 15.0f, 50.0f },   // Hard Tune
        { 100.0f, 100.0f, 55.0f, 20.0f, 55.0f, 62.0f, 20.0f, 50.0f },   // Heavy Tune
        {   0.0f,  40.0f, 60.0f,  5.0f, 58.0f, 58.0f,  8.0f, 50.0f },   // Rap
        {  30.0f,  50.0f, 40.0f, 45.0f, 40.0f, 35.0f, 20.0f, 50.0f },   // Lo-Fi
        {  40.0f,  30.0f, 35.0f,  0.0f, 45.0f, 65.0f, 60.0f, 50.0f }    // Dreamy
    };
    static const char* kIdList[8] = { "tune", "speed", "compress", "distort",
                                      "bass", "treble", "reverb", "output" };

    if (index < 0 || index >= 7)
        return;

    for (int i = 0; i < 8; ++i)
        if (auto* p = apvts.getParameter (kIdList[i]))
            p->setValueNotifyingHost (p->convertTo0to1 (kPresets[index][i]));
}

juce::AudioProcessorEditor* VocalBuddyProcessor::createEditor()
{
    return new VocalBuddyEditor (*this);
}

void VocalBuddyProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void VocalBuddyProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VocalBuddyProcessor();
}
