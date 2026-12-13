// Diagnostic Musique Denoise — plug-in processor (parameters, side-chain, state, diagnostic,
// the list of recognised sounds and which of them are removed).
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"
#include "Updater.h"

namespace ids {
// Parameter IDs (stable: changing them breaks saved projects)
inline const char* noiseOn = "noiseOn";
inline const char* noiseAmt = "noiseAmt";
inline const char* humOn = "humOn";
inline const char* humMode = "humMode";
inline const char* rumbleOn = "rumbleOn";
inline const char* rumbleHz = "rumbleHz";
inline const char* bleedOn = "bleedOn";
inline const char* bleedAmt = "bleedAmt";
inline const char* gateOn = "gateOn";
inline const char* gateAmt = "gateAmt";
inline const char* gateThr = "gateThr";
inline const char* ambOn = "ambOn";          // 1.1: background under the voice
inline const char* ambAmt = "ambAmt";
inline const char* reverbOn = "reverbOn";    // 1.1: room echo
inline const char* reverbAmt = "reverbAmt";
inline const char* lookMode = "lookMode";    // 1.1: 0 = Mixage (look-ahead), 1 = Direct
inline const char* listen = "listen";
inline const char* output = "output";
} // namespace ids

class DenoiseProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    DenoiseProcessor();
    ~DenoiseProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Diagnostic Musique Denoise"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    dmd::Engine engine;

    // ---- diagnostic (message thread)
    void startAnalysis();
    void stopAnalysis();
    // true from the click on "Analyser" (even before the host sends audio) to the click on "Terminer"
    bool isAnalysing() const {
        const int req = engine.pendingAnalysisRequest();
        return req == 1 || (engine.isAnalysing() && req != 2);
    }
    double analysedSeconds() const { return (double) anaSamples.load() / juce::jmax(1.0, currentRate.load()); }
    // the last finished diagnostic (also restored with the project)
    struct Diagnosis {
        bool done = false;            // a diagnostic was run
        dmd::Report report;
        juce::String when;            // date and time, for display
    };
    Diagnosis getDiagnosis() const;
    // bumped each time a diagnostic finishes (the editor refreshes its report on change)
    std::atomic<int> diagnosisCount { 0 };
    void resetLearned();              // forget the learnt noise profile / hum / boundary

    // ---- recognised sounds (bit c = kCategories[c] is removed); saved with the project
    unsigned int getRemoveMask() const { return removeMask.load(); }
    // ticking a sound to remove also switches on "Voix et bruits autour" (the stage that removes it)
    void setSoundRemoved(int category, bool remove);
    void setRemoveMask(unsigned int mask);
    void clearSounds() { engine.clearScene(); }
    // recognised sounds that are ticked and were heard long enough to matter (0.36 s); music heard
    // while the instrumental is on the side-chain is the headphone bleed, which has its own stage
    int soundsToRemove(const dmd::SceneReport& scene, const dmd::Report& r) const;
    bool recogniserReady() const { return modelLoaded; }

    bool sidechainConnected() const { return sideConnected.load(); }
    bool sidechainPlaying() const { return engine.sidechainActive(); }
    bool sidechainBusEnabled() const;

    // keeps the shared update checker (and a running download) alive while the plug-in is loaded
    juce::SharedResourcePointer<Updater> updater;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void run(juce::AudioBuffer<float>& buffer, const dmd::Params& p);
    void applyDiagnosis(const dmd::Report& r);
    void setParam(const char* id, float plainValue);
    void updateLatency();
    std::atomic<float>* P(const char* id) { return apvts.getRawParameterValue(id); }

    mutable juce::CriticalSection diagLock;
    Diagnosis diagnosis;
    std::atomic<long long> anaSamples { 0 };
    std::atomic<double> currentRate { 44100.0 };
    std::atomic<bool> sideConnected { false };
    int lastLatency = -1;
    std::atomic<unsigned int> removeMask { dmd::defaultRemoveMask() };
    bool modelLoaded = false;
    std::atomic<bool> prepared { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DenoiseProcessor)
};
