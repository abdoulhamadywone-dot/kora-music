// Diagnostic Musique Tempo — plug-in processor: the sound passes untouched; while the host plays, the
// instrumental is analysed on a background thread. A file can also be analysed without playing it.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Analyzer.h"
#include "Updater.h"

juce::String keyNameFr(int key, bool minor);     // "Ré mineur"
juce::String keyShort(int key, bool minor);      // "Dm"

class TempoProcessor : public juce::AudioProcessor, private juce::Thread {
public:
    TempoProcessor();
    ~TempoProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Diagnostic Musique Tempo"; }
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

    // what the window shows (message thread)
    struct Shown {
        tempo::Result r;
        bool fromFile = false;
        juce::String fileName;
        bool analysingFile = false;
        float fileProgress = 0.0f;
        bool playing = false;
    };
    Shown shown();
    void restart();                                  // forget and listen again
    void analyseFile(const juce::File& f);           // in the background
    int octave = 0;                                  // the user's x2 (+1) / ÷2 (-1)
    float displayedBpm(const tempo::Result& r) const { return r.bpm * std::pow(2.0f, (float) octave); }
    std::atomic<float> hostBpm { 0.0f };

    juce::SharedResourcePointer<Updater> updater;
    juce::String uiLayout;
    int uiLayoutSerial = 0;
    static juce::File defaultLayoutFile();

private:
    void run() override;                             // the analysis thread
    tempo::Analyzer live;
    std::vector<float> mono;
    double rate = 48000.0;
    bool prepared = false;

    // file analysis
    juce::CriticalSection fileLock;
    juce::File pendingFile;
    tempo::Result fileResult;
    bool haveFileResult = false, showFile = false;
    juce::String fileName;
    std::atomic<bool> fileBusy { false };
    std::atomic<float> fileProgress { 0.0f };
    std::atomic<bool> playingNow { false };
    // the last answer saved with the project
    tempo::Result saved;
    bool haveSaved = false;

    JUCE_DECLARE_WEAK_REFERENCEABLE(TempoProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TempoProcessor)
};
