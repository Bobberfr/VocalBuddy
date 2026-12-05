#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>

// AUTOPITCH: a smooth, natural pitch correction, separate from the original autotune.
// It finds the voice's pitch with autocorrelation, works out the nearest note in the
// chosen key and scale, and glides toward it at the retune speed. The shifting uses two
// read heads that crossfade when they reach the edge of their range, so the voice stays
// smooth and the correction sounds natural at low strength.
class AutoPitch
{
public:
    static constexpr int kWin = 1024;       // crossfade read window (samples)
    static constexpr int kBase = 512;       // shortest read delay (samples)
    static constexpr int kRingSize = 8192;
    static constexpr int kRingMask = kRingSize - 1;
    static constexpr int kAnaSize = 4096;
    static constexpr int kAnaMask = kAnaSize - 1;
    static constexpr int kAnaWin = 768;     // pitch analysis window (samples)
    static constexpr int kHop = 384;        // analyse every this many samples
    static constexpr int kXfade = 256;      // length of a jump crossfade (samples)

    void prepare (double sampleRate);

    // the delay this engine adds, so the host and the dry/wet can line up
    int latencySamples() const { return kBase + kWin / 2; }

    // strength 0..1, speedMs = retune time, mix 0..1
    void process (juce::AudioBuffer<float>& buffer, float strength, float speedMs, float mix, int key, int scaleIdx);

    // read by the editor: the detected pitch and the note it's being corrected to (MIDI, -1 = none)
    std::atomic<float> detectedMidi { -1.0f };
    std::atomic<float> targetMidi { -1.0f };

private:
    void analyse (float strength, float speedMs, int key, int scaleIdx);
    static float readRing (const std::vector<float>& ring, double writeIdx, double delay);

    double sr = 44100.0;
    std::vector<float> ana;
    std::vector<float> ring[2];

    int anaW = 0;
    int w = 0;
    int hopCount = 0;

    double headA = 0.0;
    double headB = 0.0;
    bool fading = false;
    int fadeCount = 0;

    float curShift = 0.0f;
    bool voiced = false;
};
