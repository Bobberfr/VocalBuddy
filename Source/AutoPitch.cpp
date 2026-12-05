#include "AutoPitch.h"
#include <cmath>

// Notes allowed in each scale, relative to the key (same layout as the main plugin's table)
static const bool kAPScales[8][12] = {
    { 1,1,1,1,1,1,1,1,1,1,1,1 },   // Chromatic
    { 1,0,1,0,1,1,0,1,0,1,0,1 },   // Major
    { 1,0,1,1,0,1,0,1,1,0,1,0 },   // Minor
    { 1,0,1,0,1,0,0,1,0,1,0,0 },   // Major Pentatonic
    { 1,0,0,1,0,1,0,1,0,0,1,0 },   // Minor Pentatonic
    { 1,0,0,1,0,1,1,1,0,0,1,0 },   // Blues
    { 1,0,1,1,0,1,0,1,1,0,0,1 },   // Harmonic Minor
    { 1,0,1,1,0,1,0,1,0,1,1,0 }    // Dorian
};

void AutoPitch::prepare (double sampleRate)
{
    sr = sampleRate;
    ana.assign ((size_t) kAnaSize, 0.0f);
    for (int c = 0; c < 2; ++c)
        ring[c].assign ((size_t) kRingSize, 0.0f);

    anaW = 0;
    w = 0;
    hopCount = 0;
    headA = (double) (kBase + kWin / 2);
    headB = headA;
    fading = false;
    fadeCount = 0;
    curShift = 0.0f;
    voiced = false;
    detectedMidi.store (-1.0f);
    targetMidi.store (-1.0f);
}

// Reads a ring buffer at a fractional delay behind the write position (linear interpolation)
float AutoPitch::readRing (const std::vector<float>& r, double writeIdx, double delay)
{
    const double pos = writeIdx - delay;
    const int i0 = (int) std::floor (pos);
    const float frac = (float) (pos - (double) i0);
    const float a = r[(size_t) (i0 & kRingMask)];
    const float b = r[(size_t) ((i0 + 1) & kRingMask)];
    return a + frac * (b - a);
}

// Finds the pitch of the newest window, then decides how far to glide toward the nearest allowed note
void AutoPitch::analyse (float strength, float speedMs, int key, int scaleIdx)
{
    const int W = kAnaWin;
    const int minLag = juce::jmax (2, (int) (sr / 1000.0));
    const int maxLag = juce::jmin ((int) (sr / 80.0), kAnaSize - W - 2);

    float x[kAnaWin];
    float r0 = 0.0f;
    for (int k = 0; k < W; ++k)
    {
        x[k] = ana[(size_t) ((anaW - W + k) & kAnaMask)];
        r0 += x[k] * x[k];
    }

    bool hasPitch = false;
    float bestCorr = 0.0f;
    int bestLag = 0;

    if (r0 > 1.0e-4f * (float) W)
    {
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            float r = 0.0f;
            for (int k = 0; k < W; ++k)
                r += x[k] * ana[(size_t) ((anaW - W + k - lag) & kAnaMask)];

            if (r > bestCorr)
            {
                bestCorr = r;
                bestLag = lag;
            }
        }

        hasPitch = bestLag > 0 && bestCorr / r0 > 0.6f;
    }

    float midi = 0.0f;
    voiced = hasPitch;
    if (hasPitch)
    {
        const float f = (float) sr / (float) bestLag;
        midi = 69.0f + 12.0f * std::log2 (f / 440.0f);

        // ignore anything outside a singing range
        if (midi < 40.0f || midi > 96.0f)
            voiced = false;
    }

    float desired = 0.0f;

    if (voiced)
    {
        const int base = (int) std::round (midi);
        float bestNote = (float) base;
        float bestDist = 1.0e9f;

        for (int cand = base - 6; cand <= base + 6; ++cand)
        {
            const int pc = (((cand - key) % 12) + 12) % 12;
            if (! kAPScales[scaleIdx][pc])
                continue;

            const float d = std::abs ((float) cand - midi);
            if (d < bestDist)
            {
                bestDist = d;
                bestNote = (float) cand;
            }
        }

        const float offset = juce::jlimit (-12.0f, 12.0f, bestNote - midi);
        desired = strength * offset;

        detectedMidi.store (midi);
        targetMidi.store (bestNote);
    }
    else
    {
        detectedMidi.store (-1.0f);
        targetMidi.store (-1.0f);
    }

    // glide toward the desired shift; with no voice it drifts back to zero
    const float hopSec = (float) kHop / (float) sr;
    const float coef = 1.0f - std::exp (-hopSec / (juce::jmax (1.0f, speedMs) * 0.001f));
    curShift += coef * (desired - curShift);
}

void AutoPitch::process (juce::AudioBuffer<float>& buffer, float strength, float speedMs, float mix, int key, int scaleIdx)
{
    const int n = buffer.getNumSamples();
    const int chs = juce::jmin (buffer.getNumChannels(), 2);
    if (chs == 0 || n == 0)
        return;

    const int latency = latencySamples();

    for (int i = 0; i < n; ++i)
    {
        float x[2];
        x[0] = buffer.getSample (0, i);
        x[1] = chs > 1 ? buffer.getSample (1, i) : x[0];

        const float mono = 0.5f * (x[0] + x[1]);
        ana[(size_t) anaW] = mono;
        anaW = (anaW + 1) & kAnaMask;

        if (++hopCount >= kHop)
        {
            hopCount = 0;
            analyse (strength, speedMs, key, scaleIdx);
        }

        // the read head moves at the rate the current shift needs
        const float rate = std::pow (2.0f, curShift / 12.0f);
        const double step = 1.0 - (double) rate;
        headA += step;

        float wB = 0.0f;

        // when the head reaches the edge of its range, start a crossfade to a head one window away
        if (! fading && (headA < kBase + 8 || headA > kBase + kWin - 8))
        {
            headB = headA + (headA < kBase + 8 ? (double) kWin : -(double) kWin);
            fading = true;
            fadeCount = kXfade;
        }

        if (fading)
        {
            headB += step;
            const float t = 1.0f - (float) fadeCount / (float) kXfade;
            wB = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);

            if (--fadeCount <= 0)
            {
                fading = false;
                headA = headB;
                wB = 0.0f;
            }
        }

        for (int c = 0; c < chs; ++c)
            ring[c][(size_t) w] = x[c];

        for (int c = 0; c < chs; ++c)
        {
            const float yA = readRing (ring[c], (double) w, headA);
            const float yB = wB > 0.0f ? readRing (ring[c], (double) w, headB) : 0.0f;
            const float wet = (1.0f - wB) * yA + wB * yB;

            // the dry signal is the input from exactly one latency ago, so dry and wet line up
            const float dry = ring[c][(size_t) ((w - latency) & kRingMask)];
            buffer.setSample (c, i, dry * (1.0f - mix) + wet * mix);
        }

        w = (w + 1) & kRingMask;
    }
}
