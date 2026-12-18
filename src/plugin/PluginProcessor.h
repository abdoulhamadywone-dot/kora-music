// Koddé e Kossam — plug-in processor (parameters, MIDI for the vocoder, presets, state)
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"
#include "Updater.h"
#include <array>

namespace ids {
// Parameter IDs (stable: changing them breaks saved projects)
inline const char* pitch = "pitch";
inline const char* formant = "formant";
inline const char* link = "link";
inline const char* fine = "fine";
inline const char* flatten = "flatten";
inline const char* flatNote = "flatNote";
inline const char* mix = "mix";
inline const char* voiceOn = "voiceOn";
inline const char* voiceLvl = "voiceLvl";
inline const char* outLvl = "outLvl";
inline const char* limiter = "limiter";
inline const char* key = "key";          // 0 = Auto (detected from the voice), 1..12 = Do..Si
inline const char* tune = "tune";        // Autotune (off by default: nothing is corrected)
inline const char* scale = "scale";
// modulators: "m1_<what>", "m2_<what>", "am_<what>", "pt_<what>"
inline juce::String mod(const char* m, const char* what) { return juce::String(m) + "_" + what; }
inline juce::String step(const char* m, int i) { return juce::String(m) + "_s" + juce::String(i + 1); }
// vocoder "voc_<what>", crowd "choir_<what>"
inline juce::String voc(const char* what) { return juce::String("voc_") + what; }
inline juce::String choir(const char* what) { return juce::String("choir_") + what; }
} // namespace ids

juce::StringArray keyNames();
juce::String noteLabel(float midi);   // "Ré3"

class KossamProcessor : public juce::AudioProcessor {
public:
    KossamProcessor();
    ~KossamProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Kodde e Kossam"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    kossam::Engine engine;

    void applyFactoryPreset(int index);
    bool saveUserPreset(const juce::File& file, const juce::String& name);
    bool loadUserPreset(const juce::File& file);
    static juce::File userPresetFolder();
    juce::String currentPresetName { juce::String::fromUTF8("Défaut") };

    std::atomic<int> heldNoteCount { 0 };
    std::atomic<int> heldNotes[8] {};          // for the display
    juce::SharedResourcePointer<Updater> updater;

    // window size (scale), saved with the project; message thread only
    juce::String uiLayout;
    int uiLayoutSerial = 0;
    static juce::File defaultLayoutFile();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void readParams(kossam::EngineParams& p);
    void readLfo(const char* m, kossam::LfoParams& l);
    void resetToDefaults();
    std::atomic<float>* P(const juce::String& id) { return apvts.getRawParameterValue(id); }

    std::array<bool, 128> held {};
    int currentProgram = 0;
    int lastLatency = -1;
    bool prepared = false;
    double freePpq = 0.0;              // the synced modulators' own clock while the host is stopped

    JUCE_DECLARE_WEAK_REFERENCEABLE(KossamProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KossamProcessor)
};
