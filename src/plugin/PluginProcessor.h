// Diagnostic Musique Deesser — plug-in processor
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Deesser.h"
#include "Updater.h"

namespace ids {
// Parameter IDs (stable: changing them breaks saved projects)
inline const char* deess = "deess";       // DEESSER on
inline const char* amount = "sib";        // Sifflantes
inline const char* redeess = "redeess";   // REDEESSER on
inline const char* soft = "soft";         // Douceur
inline const char* clarity = "clarity";   // Clarté
inline const char* listen = "listen";     // Écoute
} // namespace ids

class DeesserProcessor : public juce::AudioProcessor {
public:
    DeesserProcessor();
    ~DeesserProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Diagnostic Musique Deesser"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return juce::String::fromUTF8("Défaut"); }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    dees::Engine engine;
    juce::SharedResourcePointer<Updater> updater;

    // window size (scale), saved with the project; message thread only
    juce::String uiLayout;
    int uiLayoutSerial = 0;
    static juce::File defaultLayoutFile();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    bool prepared = false;
    juce::AudioBuffer<float> scratch;

    JUCE_DECLARE_WEAK_REFERENCEABLE(DeesserProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DeesserProcessor)
};
