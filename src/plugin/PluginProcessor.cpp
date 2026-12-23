// Diagnostic Musique Tempo — plug-in processor
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "HostSafe.h"

#ifndef TEMPO_VERSION
#define TEMPO_VERSION "0.0.0"
#endif

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

juce::String keyNameFr(int key, bool minor) {
    static const char* names[] = { "Do", "Do#", "Ré", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };
    return U(names[((key % 12) + 12) % 12]) + (minor ? " mineur" : " majeur");
}
juce::String keyShort(int key, bool minor) {
    static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return juce::String(names[((key % 12) + 12) % 12]) + (minor ? "m" : "");
}

TempoProcessor::TempoProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread("Tempo analysis") {
    live.prepare(48000.0);
    rate = 48000.0;
    startThread(juce::Thread::Priority::low);
}

TempoProcessor::~TempoProcessor() { stopThread(4000); }

bool TempoProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return in.size() <= out.size();
}

void TempoProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const double sr = sampleRate > 1000.0 && sampleRate < 1.0e6 ? sampleRate : 48000.0;
    // hosts call this often (Cubase on every start): the analysis is kept unless the rate changes
    if (!prepared || std::abs(sr - rate) > 0.5) {
        const juce::ScopedLock sl(fileLock);
        live.prepare(sr);
        rate = sr;
    }
    mono.assign((size_t) std::max(1, samplesPerBlock) * 2, 0.0f);
    prepared = true;
}

void TempoProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    // the sound passes untouched; only listen
    bool playing = true;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition()) {
            playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) hostBpm.store((float) *bpm);
        }
    playingNow.store(playing);
    const int n = buffer.getNumSamples(), ch = std::min(buffer.getNumChannels(), getTotalNumInputChannels());
    // mono in, stereo out: the voice on both sides
    for (int c = std::max(1, ch); c < std::min(buffer.getNumChannels(), getTotalNumOutputChannels()); ++c) buffer.copyFrom(c, 0, buffer, 0, 0, n);
    if (!prepared || !playing || n <= 0 || ch <= 0) return;
    if ((int) mono.size() < n) return;               // never allocate here (larger blocks than announced: skip them)
    for (int i = 0; i < n; ++i) {
        float s = 0.0f;
        for (int c = 0; c < ch; ++c) s += buffer.getSample(c, i);
        mono[(size_t) i] = s / (float) ch;
    }
    live.push(mono.data(), n);
}

void TempoProcessor::run() {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    while (!threadShouldExit()) {
        // a file to analyse?
        juce::File f;
        {
            const juce::ScopedLock sl(fileLock);
            f = pendingFile;
            pendingFile = juce::File();
        }
        if (f != juce::File()) {
            fileBusy.store(true);
            fileProgress.store(0.0f);
            tempo::Result r;
            bool ok = false;
            if (std::unique_ptr<juce::AudioFormatReader> reader { formats.createReaderFor(f) }) {
                tempo::Analyzer a;
                a.prepare(reader->sampleRate);
                const int chunk = 32768;
                juce::AudioBuffer<float> buf((int) std::max<juce::uint32>(1, reader->numChannels), chunk);
                std::vector<float> m((size_t) chunk);
                const juce::int64 total = reader->lengthInSamples;
                for (juce::int64 pos = 0; pos < total && !threadShouldExit(); pos += chunk) {
                    const int n = (int) std::min<juce::int64>(chunk, total - pos);
                    reader->read(&buf, 0, n, pos, true, true);
                    for (int i = 0; i < n; ++i) {
                        float s = 0.0f;
                        for (int c = 0; c < buf.getNumChannels(); ++c) s += buf.getSample(c, i);
                        m[(size_t) i] = s / (float) buf.getNumChannels();
                    }
                    a.feed(m.data(), n);
                    fileProgress.store((float) (pos + n) / (float) std::max<juce::int64>(1, total));
                }
                a.estimate();
                r = a.result();
                ok = true;
            }
            {
                const juce::ScopedLock sl(fileLock);
                fileResult = r;
                haveFileResult = ok;
                showFile = true;
                fileName = ok ? f.getFileName() : U("Fichier illisible : ") + f.getFileName();
                octave = 0;
            }
            fileBusy.store(false);
        }
        bool fresh = false;
        {
            const juce::ScopedLock sl(fileLock);
            fresh = live.work();
            // new music played after a file: the window follows what plays
            if (fresh && showFile && live.result().seconds > 6.0f) showFile = false;
        }
        wait(25);
    }
}

TempoProcessor::Shown TempoProcessor::shown() {
    const juce::ScopedLock sl(fileLock);
    Shown s;
    s.analysingFile = fileBusy.load();
    s.fileProgress = fileProgress.load();
    s.playing = playingNow.load();
    if (showFile) { s.fromFile = true; s.fileName = fileName; s.r = haveFileResult ? fileResult : tempo::Result(); }
    else {
        s.r = live.result();
        if (!s.r.hasTempo && !s.r.hasKey && haveSaved) { s.r = saved; s.fileName = U("enregistré avec le projet"); }
    }
    return s;
}

void TempoProcessor::restart() {
    const juce::ScopedLock sl(fileLock);
    live.requestReset();
    showFile = false;
    haveFileResult = false;
    haveSaved = false;
    octave = 0;
}

void TempoProcessor::analyseFile(const juce::File& f) {
    {
        const juce::ScopedLock sl(fileLock);
        pendingFile = f;
    }
    notify();
}

juce::File TempoProcessor::defaultLayoutFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Diagnostic Music").getChildFile("Tempo").getChildFile("layout.txt");
}

void TempoProcessor::getStateInformation(juce::MemoryBlock& destData) {
    juce::XmlElement xml("TEMPO");
    xml.setAttribute("version", TEMPO_VERSION);
    const auto s = shown();
    if (s.r.hasTempo || s.r.hasKey) {
        xml.setAttribute("bpm", s.r.bpm);
        xml.setAttribute("conf", s.r.confidence);
        xml.setAttribute("hasTempo", s.r.hasTempo);
        xml.setAttribute("hasKey", s.r.hasKey);
        xml.setAttribute("key", s.r.key);
        xml.setAttribute("minor", s.r.minor);
        xml.setAttribute("keyConf", s.r.keyConfidence);
        xml.setAttribute("seconds", s.r.seconds);
    }
    xml.setAttribute("octave", octave);
    if (uiLayout.isNotEmpty()) xml.setAttribute("uiLayout", uiLayout);
    copyXmlToBinary(xml, destData);
}

void TempoProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml || !xml->hasTagName("TEMPO")) return;
    {
        const juce::ScopedLock sl(fileLock);
        if (xml->hasAttribute("bpm")) {
            saved.hasTempo = xml->getBoolAttribute("hasTempo");
            saved.bpm = (float) xml->getDoubleAttribute("bpm");
            saved.confidence = (float) xml->getDoubleAttribute("conf");
            saved.hasKey = xml->getBoolAttribute("hasKey");
            saved.key = xml->getIntAttribute("key");
            saved.minor = xml->getBoolAttribute("minor");
            saved.keyConfidence = (float) xml->getDoubleAttribute("keyConf");
            saved.seconds = (float) xml->getDoubleAttribute("seconds");
            haveSaved = true;
        }
        octave = juce::jlimit(-2, 2, xml->getIntAttribute("octave", 0));
    }
    const auto layout = xml->getStringAttribute("uiLayout");
    if (layout.isNotEmpty())
        juce::MessageManager::callAsync([safe = juce::WeakReference<TempoProcessor>(this), layout] {
            if (auto* self = safe.get()) { self->uiLayout = layout; ++self->uiLayoutSerial; }
        });
}

juce::AudioProcessorEditor* TempoProcessor::createEditor() { return new TempoEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    dm::keepModuleLoaded();         // see HostSafe.h
    return new TempoProcessor();
}
