// Diagnostic Musique Compresseur — plug-in processor
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Comp.h"
#include "Updater.h"

namespace ids {
// Parameter IDs (stable: changing them breaks saved projects)
inline const char* on = "on";             // COMPRESSION on
inline const char* amount = "comp";       // Compression
inline const char* ratio = "ratio";       // 2, 4, 8, 20
inline const char* attack = "attack";
inline const char* release = "release";
inline const char* mix = "mix";
inline const char* out = "out";           // Sortie
inline const char* autoGain = "autogain";
inline const char* softOn = "softon";     // ADOUCISSEUR on
inline const char* soft = "soft";         // Adoucisseur
inline const char* listen = "listen";     // Écoute (what the softener takes away)
} // namespace ids

struct Preset { const char* name; float comp; int ratio; float attack, release, mix, soft; };
const std::vector<Preset>& presets();

class CompProcessor : public juce::AudioProcessor {
public:
    CompProcessor();
    ~CompProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Diagnostic Musique Compresseur"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return (int) presets().size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int i) override { return juce::String::fromUTF8(presets()[(size_t) juce::jlimit(0, getNumPrograms() - 1, i)].name); }
    void changeProgramName(int, const juce::String&) override {}
    int program = 0;
    bool presetModified() const;                 // a knob was moved since the preset was chosen

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    comp::Engine engine;
    juce::SharedResourcePointer<Updater> updater;

    // window size (scale), saved with the project; message thread only
    juce::String uiLayout;
    int uiLayoutSerial = 0;
    static juce::File defaultLayoutFile();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    bool prepared = false;

    JUCE_DECLARE_WEAK_REFERENCEABLE(CompProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CompProcessor)
};
