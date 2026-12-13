#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"
#include "Updater.h"
#include <array>

namespace ids {
// Parameter IDs (stable: changing them breaks saved projects)
inline const char* key = "key";
inline const char* scale = "scale";
inline const char* mode = "mode";
inline const char* chordRoot = "chordRoot";
inline const char* chordType = "chordType";
inline const char* leadLevel = "leadLevel";
inline const char* leadMute = "leadMute";
inline const char* correction = "correction";
inline const char* retune = "retune";
inline const char* leadPitch = "leadPitch";
inline const char* leadFormant = "leadFormant";
inline const char* tuneHuman = "tuneHuman";   // since 1.3.0
inline const char* flexTune = "flexTune";     // since 1.3.0
inline const char* tuneVib = "tuneVib";       // since 1.3.0
inline const char* dblLevel = "dblLevel";
inline const char* dblWidth = "dblWidth";
inline const char* dblTight = "dblTight";
inline const char* dblDetune = "dblDetune";
inline const char* harmLevel = "harmLevel";
inline const char* glide = "glide";
inline const char* snap = "snap";
inline const char* humanize = "humanize";
inline const char* sibGate = "sibGate";
inline const char* inGain = "inGain";
inline const char* hpf = "hpf";
inline const char* eqLow = "eqLow";
inline const char* eqMud = "eqMud";
inline const char* eqPres = "eqPres";
inline const char* eqAir = "eqAir";
inline const char* deEss = "deEss";
inline const char* compOn = "compOn";
inline const char* compThr = "compThr";
inline const char* compRatio = "compRatio";
inline const char* compAtk = "compAtk";
inline const char* compRel = "compRel";
inline const char* compGain = "compGain";
inline const char* echoMix = "echoMix";
inline const char* echoFb = "echoFb";
inline const char* echoDiv = "echoDiv";
inline const char* echoPP = "echoPP";
inline const char* revMix = "revMix";
inline const char* revSize = "revSize";
inline const char* revDamp = "revDamp";
inline const char* revPre = "revPre";
inline const char* revWidth = "revWidth";
inline const char* limiter = "limiter";
inline const char* output = "output";
inline const char* mix = "mix";
// since 1.4.0
inline const char* smoothAmt = "smoothAmt";   // Lissage (anti-resonances)
inline const char* smoothFin = "smoothFin";   // Lissage finesse
inline const char* leveler = "leveler";       // Niveleur
inline const char* velvet = "velvet";         // Velours
inline const char* smoothOn = "smoothOn";     // section power switches (all on by default)
inline const char* leadOn = "leadOn";
inline const char* dblOn = "dblOn";
inline const char* harmOn = "harmOn";
inline const char* eqOn = "eqOn";
inline const char* spaceOn = "spaceOn";

inline juce::String voice(int v, const char* what) { return "v" + juce::String(v + 1) + "_" + what; }
} // namespace ids

juce::String intervalLabel(int mode, int value);
juce::StringArray keyNames();

class KoraVoxProcessor : public juce::AudioProcessor {
public:
    KoraVoxProcessor();
    ~KoraVoxProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "KoraVox Harmonizer"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    koravox::Engine engine;

    // Preset helpers (message thread)
    void applyFactoryPreset(int index);
    bool saveUserPreset(const juce::File& file, const juce::String& name);
    bool loadUserPreset(const juce::File& file);
    static juce::File userPresetFolder();
    juce::String currentPresetName { juce::String::fromUTF8("Défaut (voix seule)") };

    // MIDI keyboard state (for MIDI harmony mode) — read by the editor
    std::atomic<int> heldNoteCount { 0 };
    // keeps the shared update checker (and a running download) alive while KoraVox is loaded
    juce::SharedResourcePointer<Updater> updater;

    // Interface layout (module order, hidden / floating modules, size). Saved with the project and
    // remembered as the default for new instances. Message thread only.
    juce::String uiLayout;
    int uiLayoutSerial = 0;            // bumped when the host restores a project's layout
    static juce::File defaultLayoutFile();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void readParams(koravox::EngineParams& p);
    void resetToDefaults();

    // cached raw parameter pointers (audio thread)
    struct VoicePtrs { std::atomic<float>* on, *iv, *lvl, *pan, *fmt, *det, *dly; };
    std::array<VoicePtrs, koravox::kNumVoices> vp {};
    std::atomic<float>* P(const char* id) { return apvts.getRawParameterValue(id); }

    std::array<bool, 128> held {};
    int currentProgram = 0;
    int lastLatency = -1;

    JUCE_DECLARE_WEAK_REFERENCEABLE(KoraVoxProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KoraVoxProcessor)
};
