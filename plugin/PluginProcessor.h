#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "StandelAmp.h"

#include <array>
#include <atomic>
#include <memory>

class StandelProcessor final : public juce::AudioProcessor
{
public:
    StandelProcessor();
    ~StandelProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Standel 25L15"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    // One amp + oversampler per quality setting, all prepared up front so the
    // quality can be switched without re-initialising on the audio thread.
    static constexpr int numQualities = 3;   // 1x, 2x, 4x
    std::array<std::unique_ptr<standel::StandelAmp>, numQualities> amps;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, numQualities> oversamplers;
    juce::AudioBuffer<float> mono;
    int activeQuality = -1;

    std::atomic<float>* pInGain = nullptr;
    std::atomic<float>* pVol1 = nullptr;
    std::atomic<float>* pBass = nullptr;
    std::atomic<float>* pTreble = nullptr;
    std::atomic<float>* pContour = nullptr;
    std::atomic<float>* pHiCut = nullptr;
    std::atomic<float>* pLoad = nullptr;
    std::atomic<float>* pOut = nullptr;
    std::atomic<float>* pQuality = nullptr;
    std::atomic<float>* pPower = nullptr;
    juce::AudioBuffer<float> dry;
    juce::LinearSmoothedValue<float> powerGain { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StandelProcessor)
};
