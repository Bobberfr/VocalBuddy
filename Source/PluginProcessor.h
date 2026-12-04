#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

class VocalBuddyProcessor : public juce::AudioProcessor
{
public:
    VocalBuddyProcessor();
    ~VocalBuddyProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VocalBuddy"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Public so the editor can attach its knobs to the parameters
    juce::AudioProcessorValueTreeState apvts;

    // One-click presets
    static juce::StringArray getPresetNames();
    void applyPreset (int index);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- autotune ----
    void runAutoTune (juce::AudioBuffer<float>& buffer, float tune, float speed, int key, int scaleIdx);
    void detectPitch (long long idx, int key, int scaleIdx, float amount);
    void fireGrain (long long idx, int chs);

    static constexpr int kBuf = 16384;
    static constexpr int kMask = kBuf - 1;
    static constexpr int kDet = 4096;
    static constexpr int kDetMask = kDet - 1;

    std::vector<float> inBuf[2], outAcc[2];
    std::vector<float> detBuf, yinX, yinD, yinC;

    long long sampleCounter = 0;
    long long lastC = 0;
    double nextGrain = 0.0;
    int hopCounter = 0;
    int latency = 1323;
    bool voiced = false;
    bool grainActive = false;
    bool hasLattice = false;
    float curPeriod = 200.0f;
    float targetShift = 0.0f;
    float shiftSemis = 0.0f;
    float voicedMix = 0.0f;
    int unvoicedHops = 0;

    // pitch history (median filter) and note stickiness
    float midiHist[5] { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    int histCount = 0;
    float heldNote = 60.0f;
    bool hasNote = false;

    // the untouched (but delay-matched) input, used for the dry/wet knob
    juce::AudioBuffer<float> dryBuffer;

    // ---- EQ / compressor / distortion / crush / reverb / output ----
    juce::IIRFilter lowShelf[2], highShelf[2];
    juce::SmoothedValue<float> distSmooth, mixSmooth, outSmooth;
    float crushHeld[2] { 0.0f, 0.0f };
    float crushCount[2] { 0.0f, 0.0f };
    float env = 0.0f;
    double sampleRate = 44100.0;
    juce::Reverb reverb;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalBuddyProcessor)
};
