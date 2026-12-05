#include "PluginProcessor.h"

using APVTS = juce::AudioProcessorValueTreeState;

StandelProcessor::StandelProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STANDEL", createLayout())
{
    pInput   = apvts.getRawParameterValue ("input");
    pInGain  = apvts.getRawParameterValue ("inGain");
    pVol1    = apvts.getRawParameterValue ("volume1");
    pVol2    = apvts.getRawParameterValue ("volume2");
    pBass    = apvts.getRawParameterValue ("bass");
    pTreble  = apvts.getRawParameterValue ("treble");
    pContour = apvts.getRawParameterValue ("contour");
    pHiCut   = apvts.getRawParameterValue ("hiCut");
    pLoad    = apvts.getRawParameterValue ("load");
    pOut     = apvts.getRawParameterValue ("outGain");
    pQuality = apvts.getRawParameterValue ("quality");
}

APVTS::ParameterLayout StandelProcessor::createLayout()
{
    using namespace juce;
    APVTS::ParameterLayout l;
    auto knob = [] (const char* id, const char* name, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                      NormalisableRange<float> (0.0f, 10.0f, 0.01f), def);
    };
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "input", 1 }, "Input jack",
                                                    StringArray { "Ch 1 (bright)", "Ch 2", "Ch 1 + Ch 2" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "inGain", 1 }, "Input level",
                                                  NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (knob ("volume1", "Volume", 5.0f));
    l.add (knob ("volume2", "Volume Ch 2", 0.0f));
    l.add (knob ("bass", "Bass", 5.0f));
    l.add (knob ("treble", "Treble", 5.0f));
    l.add (knob ("contour", "Contour", 5.0f));
    l.add (knob ("hiCut", "Hi Cut", 0.0f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "load", 1 }, "Output load",
                                                    StringArray { "Resistive 8 ohm", "JBL D130 (reactive)" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "outGain", 1 }, "Output",
                                                  NormalisableRange<float> (-36.0f, 12.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "quality", 1 }, "Oversampling",
                                                    StringArray { "1x", "2x", "4x" }, 1));
    return l;
}

bool StandelProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    const auto in = layouts.getMainInputChannelSet();
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void StandelProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    mono.setSize (1, samplesPerBlock, false, false, true);
    for (int q = 0; q < numQualities; ++q)
    {
        const size_t stages = (size_t) q;   // 0: 1x, 1: 2x, 2: 4x
        oversamplers[(size_t) q] = std::make_unique<juce::dsp::Oversampling<float>> (
            1, stages, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        oversamplers[(size_t) q]->initProcessing ((size_t) samplesPerBlock);
        amps[(size_t) q] = std::make_unique<standel::StandelAmp>();
        amps[(size_t) q]->prepare (sampleRate * (double) (1 << q));
    }
    activeQuality = -1;
}

void StandelProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nIn = getTotalNumInputChannels();
    const int nOut = getTotalNumOutputChannels();
    if (n == 0) return;
    if (mono.getNumSamples() < n) mono.setSize (1, n, false, false, true);

    const int q = juce::jlimit (0, numQualities - 1, (int) pQuality->load());
    if (q != activeQuality)
    {
        oversamplers[(size_t) q]->reset();
        setLatencySamples ((int) std::round (oversamplers[(size_t) q]->getLatencyInSamples()));
        activeQuality = q;
    }
    auto& amp = *amps[(size_t) q];
    auto& os = *oversamplers[(size_t) q];

    standel::AmpParams p;
    p.input = (int) pInput->load();
    p.inputVoltsFS = 2.0 * juce::Decibels::decibelsToGain ((double) pInGain->load());
    p.volume1 = pVol1->load() / 10.0;
    p.volume2 = pVol2->load() / 10.0;
    p.bass = pBass->load() / 10.0;
    p.treble = pTreble->load() / 10.0;
    p.contour = pContour->load() / 10.0;
    p.hiCut = pHiCut->load() / 10.0;
    p.cabinet = false;                 // pure head: no speaker/cabinet emulation
    p.d130Load = pLoad->load() > 0.5f;
    p.outputGain = juce::Decibels::decibelsToGain ((double) pOut->load());
    amp.setParams (p);

    // mono sum of the input (a guitar amp has one input per jack)
    auto* m = mono.getWritePointer (0);
    juce::FloatVectorOperations::clear (m, n);
    for (int c = 0; c < nIn; ++c)
        juce::FloatVectorOperations::addWithMultiply (m, buffer.getReadPointer (c), 1.0f / (float) nIn, n);

    float* chans[] = { m };
    juce::dsp::AudioBlock<float> block (chans, 1, (size_t) n);
    auto up = os.processSamplesUp (block);
    auto* x = up.getChannelPointer (0);
    for (size_t i = 0; i < up.getNumSamples(); ++i)
        x[i] = (float) amp.process ((double) x[i]);
    os.processSamplesDown (block);

    for (int c = 0; c < nOut; ++c)
        buffer.copyFrom (c, 0, m, n);
}

juce::AudioProcessorEditor* StandelProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

void StandelProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void StandelProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StandelProcessor(); }
