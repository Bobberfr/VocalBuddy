#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

// Notes allowed in each scale, relative to the key
static const bool kScale[8][12] = {
    { 1,1,1,1,1,1,1,1,1,1,1,1 },   // Chromatic
    { 1,0,1,0,1,1,0,1,0,1,0,1 },   // Major
    { 1,0,1,1,0,1,0,1,1,0,1,0 },   // Minor
    { 1,0,1,0,1,0,0,1,0,1,0,0 },   // Major Pentatonic
    { 1,0,0,1,0,1,0,1,0,0,1,0 },   // Minor Pentatonic
    { 1,0,0,1,0,1,1,1,0,0,1,0 },   // Blues
    { 1,0,1,1,0,1,0,1,1,0,0,1 },   // Harmonic Minor
    { 1,0,1,1,0,1,0,1,0,1,1,0 }    // Dorian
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

    add ("tune",     "Tune",        0.0f);
    add ("speed",    "Speed",      40.0f);
    add ("compress", "Compress",   30.0f);
    add ("distort",  "Distort",     0.0f);
    add ("crush",    "Crush",       0.0f);
    add ("bits",     "Bit Depth",  40.0f);
    add ("rate",     "Sample Rate", 40.0f);
    add ("bass",     "Bass",       50.0f);
    add ("treble",   "Treble",     50.0f);
    add ("reverb",   "Reverb",      0.0f);
    add ("delay",    "Delay",       0.0f);
    add ("echotime", "Echo Time",  40.0f);
    add ("feedback", "Feedback",   40.0f);
    add ("mix",      "Dry/Wet",   100.0f);
    add ("output",   "Output",     50.0f);
    add ("groove",   "Beat Gate",   0.0f);

    // AUTOPITCH (second autotune)
    add ("ap_strength", "Autopitch Strength", 50.0f);
    add ("ap_speed",    "Autopitch Speed",    40.0f);
    add ("ap_mix",      "Autopitch Mix",     100.0f);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "ap_on", 1 }, "Autopitch On", false));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "key", 1 }, "Key",
        StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "scale", 1 }, "Scale",
        StringArray { "Chromatic", "Major", "Minor", "Major Pent", "Minor Pent",
                      "Blues", "Harm Minor", "Dorian" }, 0));

    return layout;
}

void VocalBuddyProcessor::prepareToPlay (double sr, int samplesPerBlock)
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
        crushHeld[c] = 0.0f;
        crushCount[c] = 0.0f;
        dl[c].assign ((size_t) ((int) (sr * 2.0) + 1), 0.0f);
    }
    dlSize = (int) (sr * 2.0) + 1;
    dlIdx = 0;

    detBuf.assign ((size_t) kDet, 0.0f);
    yinX.assign ((size_t) kDet, 0.0f);
    yinD.assign ((size_t) kDet, 0.0f);
    yinC.assign ((size_t) kDet, 0.0f);

    dryBuffer.setSize (2, juce::jmax (samplesPerBlock, 512));

    sampleCounter = 0;
    lastC = 0;
    nextGrain = 0.0;
    hopCounter = 0;
    voiced = false;
    grainActive = false;
    hasLattice = false;
    histCount = 0;
    hasNote = false;
    curPeriod = (float) (sr / 200.0);
    targetShift = 0.0f;
    shiftSemis = 0.0f;
    voicedMix = 0.0f;

    autoPitch.prepare (sr);
    latency = (int) std::round (0.030 * sr);
    setLatencySamples (latency + autoPitch.latencySamples());

    distSmooth.reset (sr, 0.03);
    mixSmooth.reset (sr, 0.03);
    outSmooth.reset (sr, 0.03);
    distSmooth.setCurrentAndTargetValue (apvts.getRawParameterValue ("distort")->load() / 100.0f);
    mixSmooth.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load() / 100.0f);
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

// Finds the voice's pitch (YIN), cleans it with a median filter, and snaps it
// to the nearest allowed note.
void VocalBuddyProcessor::detectPitch (long long idx, int key, int scaleIdx, float amount)
{
    auto markUnvoiced = [this]()
    {
        if (++unvoicedHops >= 3)
        {
            voiced = false;
            hasNote = false;
            detectedMidi.store (-1.0f);
        }
    };

    const int W = 1024;
    const int tauMax = juce::jmin ((int) (sampleRate / 90.0), kDet - W - 2);
    const int tauMin = juce::jmax (2, (int) (sampleRate / 1000.0));
    const int total = W + tauMax + 1;

    float* x = yinX.data();
    for (int i = 0; i < total; ++i)
        x[i] = detBuf[(size_t) ((idx - total + 1 + i) & kDetMask)];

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

    if (! wasVoiced)
    {
        histCount = 0;
        hasNote = false;
    }

    const float midiRaw = 69.0f + 12.0f * std::log2 (freq / 440.0f);
    if (histCount < 5)
    {
        midiHist[histCount++] = midiRaw;
    }
    else
    {
        for (int i = 0; i < 4; ++i)
            midiHist[i] = midiHist[i + 1];
        midiHist[4] = midiRaw;
    }

    float tmp[5];
    for (int i = 0; i < histCount; ++i)
        tmp[i] = midiHist[i];
    std::sort (tmp, tmp + histCount);
    const float midi = tmp[histCount / 2];
    detectedMidi.store (midi);

    auto allowed = [key, scaleIdx] (int note)
    {
        return kScale[scaleIdx][(((note - key) % 12) + 12) % 12];
    };

    const int base = (int) std::round (midi);
    float bestNote = (float) base;
    float bestDist = 1.0e9f;

    for (int cand = base - 6; cand <= base + 6; ++cand)
    {
        if (! allowed (cand))
            continue;

        const float dist = std::abs ((float) cand - midi);
        if (dist < bestDist)
        {
            bestDist = dist;
            bestNote = (float) cand;
        }
    }

    // stickiness: stay on the current note unless a new one is clearly closer
    if (hasNote && allowed ((int) heldNote) && std::abs (midi - heldNote) <= bestDist + 0.3f)
        bestNote = heldNote;

    heldNote = bestNote;
    hasNote = true;

    targetShift = juce::jlimit (-14.0f, 14.0f, amount * (bestNote - midi));

    if (! wasVoiced)
        shiftSemis = targetShift;
}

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

    // 0-50: fully snapped at 50. 50-100: the snap also gets faster and harder.
    const float amount = juce::jlimit (0.0f, 1.0f, tune / 50.0f);
    const float hard   = juce::jlimit (0.0f, 1.0f, (tune - 50.0f) / 50.0f);
    const float effSpeed = speed + (100.0f - speed) * hard;

    const float tau = 0.25f * std::pow (0.002f / 0.25f, effSpeed / 100.0f) * (1.0f - 0.75f * hard);
    const float shiftCoef = 1.0f - std::exp (-1.0f / (tau * (float) sampleRate));
    const float mixCoef   = 1.0f - std::exp (-1.0f / (0.008f * (float) sampleRate));

    float* ptr[2] { nullptr, nullptr };
    float* dryPtr[2] { nullptr, nullptr };
    for (int c = 0; c < chs; ++c)
    {
        ptr[c] = buffer.getWritePointer (c);
        dryPtr[c] = dryBuffer.getWritePointer (c);
    }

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
            hasNote = false;
            unvoicedHops = 0;
            detectedMidi.store (-1.0f);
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
            dryPtr[c][i] = dry;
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

    const float comp     = get ("compress") / 100.0f;
    const float dist     = get ("distort") / 100.0f;
    const float crush    = get ("crush") / 100.0f;
    const float bits01   = get ("bits") / 100.0f;
    const float rate01   = get ("rate") / 100.0f;
    const float mix01    = get ("mix") / 100.0f;
    const float bassDb   = (get ("bass")   - 50.0f) / 50.0f * 12.0f;
    const float trebDb   = (get ("treble") - 50.0f) / 50.0f * 12.0f;
    const float outDb    = (get ("output") - 50.0f) / 50.0f * 12.0f;
    const float delayMix = get ("delay") / 100.0f;
    const float echo01   = get ("echotime") / 100.0f;
    const float fb       = get ("feedback") / 100.0f * 0.85f;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())
                bpmNow.store ((float) *bpm);
            if (auto ppq = pos->getPpqPosition())
                beatPos.store ((float) (*ppq - std::floor (*ppq)));
        }
    }

    dryBuffer.setSize (2, n, false, false, true);

    runAutoTune (buffer, get ("tune"), get ("speed"),
                 juce::jlimit (0, 11, (int) get ("key")),
                 juce::jlimit (0, 7, (int) get ("scale")));

    // AUTOPITCH: the second, independent correction (runs after the original autotune)
    autoPitch.process (buffer, get ("ap_strength") / 100.0f, get ("ap_speed"),
                       on ("ap_on") ? get ("ap_mix") / 100.0f : 0.0f,
                       juce::jlimit (0, 11, (int) get ("key")),
                       juce::jlimit (0, 7, (int) get ("scale")));

    // BEAT GATE: chops the voice on the 1/16 grid, locked to the DAW tempo.
    // It runs after the autotune and only changes the volume, never the pitch.
    {
        const float depth = get ("groove") / 100.0f;
        const float bpmG = bpmNow.load();

        if (depth > 0.001f && bpmG > 20.0f)
        {
            const double sixteenthsPerSample = (double) bpmG / 60.0 * 4.0 / sampleRate;
            double ph = (double) beatPos.load() * 4.0;
            const float coef = 1.0f - std::exp (-1.0f / (0.004f * (float) sampleRate));

            for (int i = 0; i < n; ++i)
            {
                const float frac = (float) (ph - std::floor (ph));
                const float target = frac < 0.6f ? 1.0f : 1.0f - depth;
                gateGain += coef * (target - gateGain);

                for (int c = 0; c < channels; ++c)
                    buffer.getWritePointer (c)[i] *= gateGain;

                ph += sixteenthsPerSample;
            }
        }
        else
        {
            gateGain = 1.0f;
        }
    }

    distSmooth.setTargetValue (dist);
    mixSmooth.setTargetValue (mix01);
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (outDb));

    // EQ
    for (int c = 0; c < channels; ++c)
    {
        lowShelf[c].setCoefficients (juce::IIRCoefficients::makeLowShelf (
            sampleRate, 150.0, 0.707, juce::Decibels::decibelsToGain (bassDb)));
        highShelf[c].setCoefficients (juce::IIRCoefficients::makeHighShelf (
            sampleRate, 6000.0, 0.707, juce::Decibels::decibelsToGain (trebDb)));

        lowShelf[c].processSamples (buffer.getWritePointer (c), n);
        highShelf[c].processSamples (buffer.getWritePointer (c), n);
    }

    // Compressor, distortion, bitcrusher
    const float thresholdDb = -comp * 30.0f;
    const float ratio       = 1.0f + comp * 5.0f;
    const float makeupDb    = (-thresholdDb) * (1.0f - 1.0f / ratio) * 0.5f;
    const float atk = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate));
    const float rel = 1.0f - std::exp (-1.0f / (0.120f * (float) sampleRate));

    const bool  crushOn = crush > 0.001f;
    const float factor  = 1.0f + 40.0f * rate01 * rate01;
    const float levels  = std::pow (2.0f, (16.0f - 14.0f * bits01) - 1.0f);

    float* data[2] { nullptr, nullptr };
    for (int c = 0; c < channels; ++c)
        data[c] = buffer.getWritePointer (c);

    for (int i = 0; i < n; ++i)
    {
        float peak = 0.0f;
        for (int c = 0; c < channels; ++c)
            peak = juce::jmax (peak, std::abs (data[c][i]));

        env += (peak > env ? atk : rel) * (peak - env);

        const float levelDb = juce::Decibels::gainToDecibels (env, -100.0f);
        const float over    = levelDb - thresholdDb;
        const float gainDb  = over > 0.0f ? -over * (1.0f - 1.0f / ratio) : 0.0f;
        const float g       = juce::Decibels::decibelsToGain (gainDb + makeupDb);

        const float d     = distSmooth.getNextValue();
        const float drive = juce::Decibels::decibelsToGain (d * 24.0f);

        for (int c = 0; c < channels; ++c)
        {
            float x = data[c][i] * g;

            if (d > 0.001f)
                x = x * (1.0f - d) + std::tanh (x * drive) * d * 0.7f;

            if (crushOn)
            {
                crushCount[c] += 1.0f;
                if (crushCount[c] >= factor)
                {
                    crushCount[c] -= factor;
                    crushHeld[c] = x;
                }

                const float held = juce::jlimit (-1.0f, 1.0f, crushHeld[c]);
                const float crushed = std::round (held * levels) / levels;
                x = x * (1.0f - crush) + crushed * crush;
            }

            data[c][i] = x;
        }
    }

    // Delay: echoes that repeat the sound, fed back into the delay line
    if (dlSize > 1 && delayMix > 0.001f)
    {
        float delayMs = 50.0f + 750.0f * echo01;
        const float bpm = bpmNow.load();
        if (bpm > 20.0f)
        {
            // echo lands on a musical length (in quarter notes): 1/8, dotted 1/8, 1/4, dotted 1/4, 1/2
            static const float kDivs[5] = { 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
            const int idx = juce::jlimit (0, 4, (int) std::round (echo01 * 4.0f));
            delayMs = 60000.0f / bpm * kDivs[idx];
        }
        const int dSamp = juce::jlimit (1, dlSize - 1, (int) (delayMs * 0.001f * (float) sampleRate));

        for (int i = 0; i < n; ++i)
        {
            const int rp = (dlIdx - dSamp + dlSize) % dlSize;

            for (int c = 0; c < channels; ++c)
            {
                const float x = data[c][i];
                const float d = dl[c][(size_t) rp];
                dl[c][(size_t) dlIdx] = x + d * fb;
                data[c][i] = x + d * delayMix;
            }

            dlIdx = (dlIdx + 1) % dlSize;
        }
    }
    else if (dlSize > 1)
    {
        dlIdx = (dlIdx + n) % dlSize;
    }

    // Reverb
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

    // Dry/Wet and Output
    for (int i = 0; i < n; ++i)
    {
        const float m = mixSmooth.getNextValue();
        const float o = outSmooth.getNextValue();

        for (int c = 0; c < channels; ++c)
        {
            const float wet = data[c][i];
            const float dry = dryBuffer.getSample (c, i);
            data[c][i] = (dry * (1.0f - m) + wet * m) * o;
        }
    }

    float peak = 0.0f;
    for (int c = 0; c < channels; ++c)
        peak = juce::jmax (peak, buffer.getMagnitude (c, 0, n));
    outLevel.store (peak);

    // frequency split for the visuals only: energy below and above ~150 Hz
    {
        float lowE = 0.0f, highE = 0.0f;
        const float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 150.0f / (float) sampleRate);

        for (int i = 0; i < n; ++i)
        {
            float x = 0.0f;
            for (int c = 0; c < channels; ++c)
                x += buffer.getSample (c, i);
            x /= (float) juce::jmax (1, channels);

            lpState += a * (x - lpState);
            const float hi = x - lpState;
            lowE += lpState * lpState;
            highE += hi * hi;
        }

        bandLow.store (std::sqrt (lowE / (float) juce::jmax (1, n)));
        bandHigh.store (std::sqrt (highE / (float) juce::jmax (1, n)));
    }
}

// ======================= PRESETS =======================

juce::StringArray VocalBuddyProcessor::getPresetNames()
{
    return { "Clean Vocal", "Natural Pop", "Hard Tune", "Heavy Tune", "Rap",
             "Lo-Fi", "Dreamy", "Ghost Echo", "Heavy Crush" };
}

void VocalBuddyProcessor::applyPreset (int index)
{
    // order: tune, speed, compress, distort, crush, bits, rate,
    //        bass, treble, reverb, delay, echotime, feedback, mix, output
    static const float kPresets[9][15] = {
        {   0.0f, 40.0f, 40.0f,  0.0f,  0.0f, 40.0f, 40.0f, 50.0f, 58.0f, 10.0f,  0.0f, 40.0f, 40.0f, 100.0f, 50.0f },  // Clean Vocal
        {  50.0f, 40.0f, 45.0f,  0.0f,  0.0f, 40.0f, 40.0f, 50.0f, 60.0f, 15.0f, 15.0f, 40.0f, 35.0f, 100.0f, 50.0f },  // Natural Pop
        {  75.0f,100.0f, 50.0f, 10.0f,  0.0f, 40.0f, 40.0f, 50.0f, 55.0f, 15.0f, 10.0f, 40.0f, 35.0f, 100.0f, 50.0f },  // Hard Tune
        { 100.0f,100.0f, 55.0f, 20.0f,  0.0f, 40.0f, 40.0f, 55.0f, 62.0f, 20.0f, 15.0f, 40.0f, 35.0f, 100.0f, 50.0f },  // Heavy Tune
        {   0.0f, 40.0f, 60.0f,  5.0f,  0.0f, 40.0f, 40.0f, 58.0f, 58.0f,  8.0f,  0.0f, 40.0f, 40.0f, 100.0f, 50.0f },  // Rap
        {  30.0f, 50.0f, 40.0f, 45.0f, 35.0f, 45.0f, 45.0f, 40.0f, 35.0f, 20.0f, 20.0f, 50.0f, 45.0f, 100.0f, 50.0f },  // Lo-Fi
        {  40.0f, 30.0f, 35.0f,  0.0f,  0.0f, 40.0f, 40.0f, 45.0f, 65.0f, 60.0f, 40.0f, 70.0f, 55.0f, 100.0f, 50.0f },  // Dreamy
        {   0.0f, 40.0f, 30.0f,  0.0f,  0.0f, 40.0f, 40.0f, 50.0f, 60.0f, 50.0f, 60.0f, 60.0f, 60.0f, 100.0f, 50.0f },  // Ghost Echo
        {   0.0f, 40.0f, 70.0f, 50.0f, 60.0f, 70.0f, 50.0f, 60.0f, 45.0f, 25.0f, 20.0f, 50.0f, 40.0f, 100.0f, 50.0f }   // Heavy Crush
    };
    static const char* kIdList[15] = { "tune", "speed", "compress", "distort", "crush", "bits", "rate",
                                       "bass", "treble", "reverb", "delay", "echotime", "feedback", "mix", "output" };

    if (index < 0 || index >= 9)
        return;

    for (int i = 0; i < 15; ++i)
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
