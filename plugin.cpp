#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

class BassVerbProcessor : public juce::AudioProcessor
{
public:
    BassVerbProcessor()
        : AudioProcessor(BusesProperties()
                             .withInput("Input", juce::AudioChannelSet::stereo(), true)
                             .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          apvts(*this, nullptr, "PARAMS", createLayout())
    {
    }

    //==============================================================================
    void prepareToPlay(double sampleRate, int samplesPerBlock) override
    {
        juce::dsp::ProcessSpec spec{ sampleRate,
                                     (juce::uint32) samplesPerBlock,
                                     (juce::uint32) juce::jmax(1, getTotalNumOutputChannels()) };
        bass.prepare(spec);
        bass.state = juce::dsp::IIR::Coefficients<float>::makeLowShelf(
            sampleRate, 100.0f, 0.707f, 1.0f);
        bass.reset();

        reverb.setSampleRate(sampleRate);
        reverb.reset();
    }

    void releaseResources() override {}

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        auto out = layouts.getMainOutputChannelSet();
        return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
               && out == layouts.getMainInputChannelSet();
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;

        const int numSamples = buffer.getNumSamples();
        const int numChannels = buffer.getNumChannels();
        const double sr = getSampleRate();

        // --- Bass boost (low shelf) ---
        const float bassDb = *apvts.getRawParameterValue("bassGain");
        const float bassHz = *apvts.getRawParameterValue("bassFreq");
        bass.state = juce::dsp::IIR::Coefficients<float>::makeLowShelf(
            sr, bassHz, 0.707f, juce::Decibels::decibelsToGain(bassDb));

        juce::dsp::AudioBlock<float> block(buffer);
        bass.process(juce::dsp::ProcessContextReplacing<float>(block));

        // --- Reverb ---
        const float mix = *apvts.getRawParameterValue("mix");
        juce::Reverb::Parameters p;
        p.roomSize   = *apvts.getRawParameterValue("room");
        p.damping    = *apvts.getRawParameterValue("damping");
        p.width      = *apvts.getRawParameterValue("width");
        p.wetLevel   = mix;
        p.dryLevel   = 1.0f - mix;
        p.freezeMode = 0.0f;
        reverb.setParameters(p);

        if (numChannels >= 2)
            reverb.processStereo(buffer.getWritePointer(0), buffer.getWritePointer(1), numSamples);
        else if (numChannels == 1)
            reverb.processMono(buffer.getWritePointer(0), numSamples);

        // --- Output gain ---
        const float outDb = *apvts.getRawParameterValue("output");
        buffer.applyGain(juce::Decibels::decibelsToGain(outDb));
    }

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override
    {
        return new juce::GenericAudioProcessorEditor(*this);
    }
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "BassVerb"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override
    {
        if (auto xml = apvts.copyState().createXml())
            copyXmlToBinary(*xml, destData);
    }

    void setStateInformation(const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary(data, size))
            if (xml->hasTagName(apvts.state.getType()))
                apvts.replaceState(juce::ValueTree::fromXml(*xml));
    }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        using F = juce::AudioParameterFloat;
        using R = juce::NormalisableRange<float>;
        juce::AudioProcessorValueTreeState::ParameterLayout l;

        l.add(std::make_unique<F>(juce::ParameterID{ "bassGain", 1 }, "Bass Boost (dB)", R(0.0f, 18.0f, 0.1f), 6.0f));
        l.add(std::make_unique<F>(juce::ParameterID{ "bassFreq", 1 }, "Bass Freq (Hz)", R(40.0f, 250.0f, 1.0f, 0.5f), 100.0f));
        l.add(std::make_unique<F>(juce::ParameterID{ "room",     1 }, "Reverb Size",    R(0.0f, 1.0f, 0.01f), 0.5f));
        l.add(std::make_unique<F>(juce::ParameterID{ "damping",  1 }, "Reverb Damping", R(0.0f, 1.0f, 0.01f), 0.5f));
        l.add(std::make_unique<F>(juce::ParameterID{ "width",    1 }, "Reverb Width",   R(0.0f, 1.0f, 0.01f), 1.0f));
        l.add(std::make_unique<F>(juce::ParameterID{ "mix",      1 }, "Reverb Mix",     R(0.0f, 1.0f, 0.01f), 0.25f));
        l.add(std::make_unique<F>(juce::ParameterID{ "output",   1 }, "Output (dB)",    R(-24.0f, 12.0f, 0.1f), 0.0f));
        return l;
    }

    juce::AudioProcessorValueTreeState apvts;
    juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                   juce::dsp::IIR::Coefficients<float>> bass;
    juce::Reverb reverb;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BassVerbProcessor)
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BassVerbProcessor();
}


