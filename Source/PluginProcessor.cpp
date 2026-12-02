#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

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

    add ("compress", "Compress", 30.0f);   // 0 = off, 100 = squashed
    add ("distort",  "Distort",   0.0f);   // 0 = clean, 100 = crunchy
    add ("bass",     "Bass",     50.0f);   // 50 = flat
    add ("treble",   "Treble",   50.0f);   // 50 = flat
    add ("output",   "Output",   50.0f);   // 50 = 0 dB

    return layout;
}

void VocalBuddyProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    env = 0.0f;

    for (int c = 0; c < 2; ++c)
    {
        lowShelf[c].reset();
        highShelf[c].reset();
    }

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
