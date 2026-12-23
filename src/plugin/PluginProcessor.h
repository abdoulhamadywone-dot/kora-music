// POTAL — plug-in processor
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Presets.h"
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
// 2.0
inline const char* model = "model";       // 0 LAMPE, 1 TRANSISTOR, 2 MODERNE (v1 projects open in MODERNE)
inline const char* peakRed = "pr";
inline const char* limit = "limit";
inline const char* hiFreq = "hf";
inline const char* input = "input";
inline const char* fetRatio = "fratio";   // 4, 8, 12, 20, all
inline const char* fetAttack = "fatt";
inline const char* fetRelease = "frel";
inline const char* blue = "blue";
inline const char* link = "link";
inline const char* hum = "hum";           // 0 off, 1: 50 Hz, 2: 60 Hz
inline const char* cal = "cal";           // CALER, dB
inline const char* micOn = "micon";
inline const char* mic = "mic";
inline const char* corr[4] = { "corr1", "corr2", "corr3", "corr4" };   // correction of the microphone used (measured)
inline const char* micAmount = "micamt";
inline const char* proximity = "prox";
} // namespace ids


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

    const juce::String getName() const override { return "Potal"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return comp::kNumPresets; }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int i) override { return juce::String::fromUTF8(comp::kPresets[juce::jlimit(0, comp::kNumPresets - 1, i)].name); }
    void changeProgramName(int, const juce::String&) override {}
    int program = 0;
    bool presetModified() const;                 // a knob was moved since the preset was chosen
    juce::String presetName() const;
    // the user's own presets: one small file each
    juce::String userPreset;                     // name of the one in use, empty: a factory preset
    static juce::File userPresetFolder();
    static juce::StringArray userPresets();
    bool saveUserPreset(const juce::String& name);
    bool loadUserPreset(const juce::String& name);

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    comp::Engine engine;
    juce::SharedResourcePointer<Updater> updater;

    // window size (scale), saved with the project; message thread only
    juce::String uiLayout;
    int uiLayoutSerial = 0;
    int micVerdict = -1;                         // what the analysis of the microphone found, -1: not done yet
    int meterMode = 0;                           // 0 GR, 1 IN, 2 OUT
    static juce::File defaultLayoutFile();

private:
    using Values = std::vector<std::pair<juce::String, float>>;
    static Values factoryValues(int i);
    static Values readUserPreset(const juce::String& name);
    void applyValues(const Values&);
    Values reference;                            // what the chosen preset set
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    bool prepared = false;

    JUCE_DECLARE_WEAK_REFERENCEABLE(CompProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CompProcessor)
};
