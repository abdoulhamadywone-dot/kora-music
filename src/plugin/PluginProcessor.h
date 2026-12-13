// Diagnostic Musique EQ — plug-in processor: 8 analog-matched bands (see src/dsp/Eq.h), output, auto gain.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Eq.h"

class EqProcessor : public juce::AudioProcessor {
public:
    EqProcessor();
    ~EqProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Diagnostic Musique EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    static juce::String pid(int band, const char* what) { return "b" + juce::String(band + 1) + "_" + what; }
    // the current settings (any thread)
    deq::Params currentParams() const;

    juce::AudioProcessorValueTreeState apvts;
    deq::Equalizer engine;
    std::atomic<int> solo { -1 };          // band listened to alone (-1: none); not saved
    std::atomic<int> selectedBand { 2 };   // band shown in the editor; saved with the project
    std::atomic<double> rate { 48000.0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    struct BandPtrs { std::atomic<float> *on, *type, *freq, *gain, *q, *slope, *place, *dyn, *thr; };
    BandPtrs bp[deq::kBands];
    std::atomic<float> *outDb = nullptr, *autoGain = nullptr;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EqProcessor)
};
