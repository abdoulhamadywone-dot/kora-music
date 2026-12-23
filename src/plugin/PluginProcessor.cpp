// Diagnostic Musique Denoise — plug-in processor (see PluginProcessor.h)
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "DmdModelData.h"
#include "HostSafe.h"
#include <mutex>

using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;
using NR = juce::NormalisableRange<float>;

static juce::String U(const char* t) { return juce::String::fromUTF8(t); }
static juce::String dbRed(float v, int) { return v < 0.05f ? U("0 dB") : "-" + juce::String(v, v < 10 ? 1 : 0) + " dB"; }
static juce::String dbSigned(float v, int) { return (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; }
static juce::String hz(float v, int) { return juce::String(juce::roundToInt(v)) + " Hz"; }

// The recogniser's weights, built into the plug-in, unpacked once and shared by every instance
// (freed when the last one closes).
static std::shared_ptr<const dmd::YamnetModel> sharedModel() {
    static std::mutex lock;
    static std::weak_ptr<const dmd::YamnetModel> shared;
    std::lock_guard<std::mutex> lk(lock);
    auto m = shared.lock();
    if (m == nullptr) {
        m = dmd::loadYamnetModel(DmdModelData::yamnetint8_bin, (size_t) DmdModelData::yamnetint8_binSize);
        shared = m;
    }
    return m;
}

juce::AudioProcessorValueTreeState::ParameterLayout DenoiseProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto boolean = [&](const char* id, const juce::String& name) {
        l.add(std::make_unique<APB>(juce::ParameterID { id, 1 }, name, false));
    };
    auto reduction = [&](const char* id, const juce::String& name, float max, float def) {
        l.add(std::make_unique<APF>(juce::ParameterID { id, 1 }, name, NR(0.0f, max, 0.1f), def,
                                    juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction(dbRed)));
    };
    boolean(ids::noiseOn, U("Souffle : actif"));
    reduction(ids::noiseAmt, U("Souffle : réduction"), 30.0f, 12.0f);
    boolean(ids::humOn, U("Ronflette : active"));
    l.add(std::make_unique<APC>(juce::ParameterID { ids::humMode, 1 }, U("Ronflette : fréquence"),
                                juce::StringArray { U("Auto (diagnostic)"), "50 Hz", "60 Hz" }, 0));
    boolean(ids::rumbleOn, U("Grondement : actif"));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::rumbleHz, 1 }, U("Grondement : coupure"),
                                NR(30.0f, 150.0f, 1.0f, 0.6f), 70.0f,
                                juce::AudioParameterFloatAttributes().withLabel("Hz").withStringFromValueFunction(hz)));
    boolean(ids::bleedOn, U("Repisse casque : active"));
    reduction(ids::bleedAmt, U("Repisse casque : réduction"), 30.0f, 12.0f);
    boolean(ids::gateOn, U("Voix autour : actif"));
    reduction(ids::gateAmt, U("Voix autour : réduction"), 40.0f, 18.0f);
    l.add(std::make_unique<APF>(juce::ParameterID { ids::gateThr, 1 }, U("Voix autour : priorité voix proche"),
                                NR(-12.0f, 12.0f, 0.1f), 0.0f,
                                juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction(dbSigned)));
    boolean(ids::ambOn, U("Ambiance sous la voix : active"));
    reduction(ids::ambAmt, U("Ambiance sous la voix : réduction"), 20.0f, 10.0f);
    boolean(ids::reverbOn, U("Écho de la pièce : actif"));
    reduction(ids::reverbAmt, U("Écho de la pièce : réduction"), 12.0f, 6.0f);
    l.add(std::make_unique<APC>(juce::ParameterID { ids::lookMode, 1 }, U("Mode"),
                                juce::StringArray { U("Anticipation 1,2 s"), U("Direct, sans retard") }, 1));
    boolean(ids::listen, U("Écouter ce qui est enlevé"));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::output, 1 }, U("Sortie"), NR(-12.0f, 12.0f, 0.1f), 0.0f,
                                juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction(dbSigned)));
    return l;
}

DenoiseProcessor::DenoiseProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Instrumental (side-chain)", juce::AudioChannelSet::stereo(), false)),
      apvts(*this, nullptr, "DiagnosticDenoise", createLayout()) {
    auto model = sharedModel();
    modelLoaded = model != nullptr;
    engine.setModel(std::move(model));
    startTimerHz(10);
}

DenoiseProcessor::~DenoiseProcessor() { stopTimer(); }

bool DenoiseProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != out) return false;
    if (layouts.inputBuses.size() > 1) {
        const auto sc = layouts.getChannelSet(true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

bool DenoiseProcessor::sidechainBusEnabled() const {
    if (getBusCount(true) < 2) return false;
    auto* bus = getBus(true, 1);
    return bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
}

void DenoiseProcessor::prepareToPlay(double sampleRate, int) {
    currentRate.store(sampleRate);
    const int nch = juce::jlimit(1, dmd::Engine::kMaxChannels, getMainBusNumOutputChannels());
    dmd::Params p;
    p.lookMode = (int) std::lround(P(ids::lookMode)->load());
    engine.setParams(p);                  // the mode sets the latency
    engine.prepare(sampleRate, nch);
    prepared = true;
    lastLatency = -1;
    updateLatency();
}

// The latency follows the mode. Direct (default since 1.2): about 40 ms, play and stop answer at
// once in the host. Anticipation holds the audio back 1.2 s to recognise the sounds before they
// play (the host compensates it, but starting and stopping the playback feels slow).
void DenoiseProcessor::updateLatency() {
    if (! prepared) return;
    const int lat = engine.latencyFor((int) std::lround(P(ids::lookMode)->load()));
    if (lat != lastLatency) { setLatencySamples(lat); lastLatency = lat; }
}

void DenoiseProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n <= 0) return;

    dmd::Params p;
    auto on = [this](const char* id) { return P(id)->load() >= 0.5f; };
    p.noiseOn = on(ids::noiseOn);   p.noiseDb = P(ids::noiseAmt)->load();
    p.humOn = on(ids::humOn);       p.humMode = (int) std::lround(P(ids::humMode)->load());
    p.rumbleOn = on(ids::rumbleOn); p.rumbleHz = P(ids::rumbleHz)->load();
    p.bleedOn = on(ids::bleedOn);   p.bleedDb = P(ids::bleedAmt)->load();
    p.gateOn = on(ids::gateOn);     p.gateDb = P(ids::gateAmt)->load();
    p.gateThresholdOffsetDb = P(ids::gateThr)->load();
    p.ambOn = on(ids::ambOn);       p.ambDb = P(ids::ambAmt)->load();
    p.reverbOn = on(ids::reverbOn); p.reverbDb = P(ids::reverbAmt)->load();
    p.removeMask = removeMask.load();
    p.lookMode = (int) std::lround(P(ids::lookMode)->load());
    p.offline = isNonRealtime();          // export: wait for the recogniser, same result every time
    p.listenRemoved = on(ids::listen);
    p.outputDb = P(ids::output)->load();
    run(buffer, p);
}

// Bypassed: everything fades out, but the latency stays (the host's delay compensation keeps
// the vocal in time with the other tracks) and the switch is click-free.
void DenoiseProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumSamples() <= 0) return;
    dmd::Params p;
    p.lookMode = (int) std::lround(P(ids::lookMode)->load());   // same latency as when active
    p.removeMask = removeMask.load();
    p.offline = isNonRealtime();
    run(buffer, p);
}

void DenoiseProcessor::run(juce::AudioBuffer<float>& buffer, const dmd::Params& p) {
    const int n = buffer.getNumSamples();
    engine.setParams(p);
    auto main = getBusBuffer(buffer, false, 0);
    const int nch = juce::jmin(main.getNumChannels(), dmd::Engine::kMaxChannels);
    if (nch <= 0) return;
    const float* side[2] = { nullptr, nullptr };
    int numSide = 0;
    if (sidechainBusEnabled()) {
        auto sc = getBusBuffer(buffer, true, 1);
        numSide = juce::jmin(2, sc.getNumChannels());
        for (int c = 0; c < numSide; ++c) side[c] = sc.getReadPointer(c);
    }
    sideConnected.store(numSide > 0);
    engine.process(main.getArrayOfWritePointers(), nch, numSide > 0 ? side : nullptr, numSide, n);
    if (engine.isAnalysing()) anaSamples.fetch_add(n);
}

// ------------------------------------------------------------------ diagnostic
void DenoiseProcessor::startAnalysis() {
    anaSamples.store(0);
    engine.startAnalysis();
}

void DenoiseProcessor::stopAnalysis() { engine.stopAnalysis(); }

DenoiseProcessor::Diagnosis DenoiseProcessor::getDiagnosis() const {
    const juce::ScopedLock sl(diagLock);
    return diagnosis;
}

void DenoiseProcessor::resetLearned() {
    engine.clearLearned();
    {
        const juce::ScopedLock sl(diagLock);
        diagnosis = Diagnosis();
    }
    ++diagnosisCount;
}

void DenoiseProcessor::setRemoveMask(unsigned int mask) {
    if (removeMask.exchange(mask) == mask) return;
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));   // the project has changed
}

void DenoiseProcessor::setSoundRemoved(int c, bool remove) {
    if (c < 0 || c >= dmd::kNumCategories) return;
    const unsigned int bit = 1u << c, m = removeMask.load();
    setRemoveMask(remove ? (m | bit) : (m & ~bit));
    if (remove) setParam(ids::gateOn, 1.0f);
}

int DenoiseProcessor::soundsToRemove(const dmd::SceneReport& scene, const dmd::Report& r) const {
    static const int music = dmd::categoryIndex("music");
    const unsigned int mask = removeMask.load();
    int n = 0;
    for (int c = 0; c < dmd::kNumCategories; ++c) {
        if (! ((mask >> c) & 1u) || scene.count[c] < 3) continue;
        if (c == music && r.sidechain && r.bleedFound) continue;
        ++n;
    }
    return n;
}

void DenoiseProcessor::setParam(const char* id, float plain) {
    if (auto* prm = apvts.getParameter(id)) {
        const float v = prm->convertTo0to1(plain);
        if (std::abs(prm->getValue() - v) < 1.0e-6f) return;
        prm->beginChangeGesture();
        prm->setValueNotifyingHost(v);
        prm->endChangeGesture();
    }
}

void DenoiseProcessor::applyDiagnosis(const dmd::Report& r) {
    // what was found is ticked, the rest unticked; the user can change any of it afterwards
    setParam(ids::noiseOn, r.noiseFound ? 1.0f : 0.0f);
    setParam(ids::humOn, r.humFound ? 1.0f : 0.0f);
    setParam(ids::rumbleOn, r.rumbleFound ? 1.0f : 0.0f);
    // without the instrumental on the side-chain the bleed cannot be removed (only reported)
    setParam(ids::bleedOn, r.bleedFound && r.sidechain ? 1.0f : 0.0f);
    // voices and noises around: found between the phrases, or a sound to remove was recognised
    const bool sounds = soundsToRemove(engine.getScene(), r) > 0;
    setParam(ids::gateOn, r.ambienceFound || sounds ? 1.0f : 0.0f);
    setParam(ids::ambOn, r.ambUnderFound ? 1.0f : 0.0f);
    setParam(ids::reverbOn, r.reverbFound ? 1.0f : 0.0f);
}

void DenoiseProcessor::timerCallback() {
    updateLatency();
    if (! engine.analysisFinished()) return;
    const auto r = engine.getReport();
    {
        const juce::ScopedLock sl(diagLock);
        diagnosis.done = true;
        diagnosis.report = r;
        diagnosis.when = juce::Time::getCurrentTime().formatted("%d/%m/%Y %H:%M");
    }
    if (r.valid) applyDiagnosis(r);
    ++diagnosisCount;
}

// ------------------------------------------------------------------ state
namespace {
// every number of the report, by name (saved with the project so the diagnostic is still shown)
struct FloatField { const char* name; float dmd::Report::*field; };
struct BoolField { const char* name; bool dmd::Report::*field; };
const FloatField kFloats[] = {
    { "seconds", &dmd::Report::seconds }, { "leadDb", &dmd::Report::leadDb }, { "backgroundDb", &dmd::Report::backgroundDb },
    { "noiseDb", &dmd::Report::noiseDb }, { "humHz", &dmd::Report::humHz }, { "humDb", &dmd::Report::humDb },
    { "humAboveDb", &dmd::Report::humAboveDb }, { "rumbleDb", &dmd::Report::rumbleDb },
    { "rumbleAboveDb", &dmd::Report::rumbleAboveDb }, { "bleedDb", &dmd::Report::bleedDb },
    { "bleedCancelDb", &dmd::Report::bleedCancelDb }, { "bleedMatch", &dmd::Report::bleedMatch },
    { "activeFlatnessDb", &dmd::Report::activeFlatnessDb }, { "ambienceDb", &dmd::Report::ambienceDb },
    { "ambiencePercent", &dmd::Report::ambiencePercent }, { "gateThresholdDb", &dmd::Report::gateThresholdDb },
    { "gapActivePercent", &dmd::Report::gapActivePercent }, { "hfFlux", &dmd::Report::hfFlux },
    { "midFlux", &dmd::Report::midFlux }, { "flatnessDb", &dmd::Report::flatnessDb },
    { "rt60", &dmd::Report::rt60 }, { "ambUnderDb", &dmd::Report::ambUnderDb },
};
const BoolField kBools[] = {
    { "valid", &dmd::Report::valid }, { "noiseFound", &dmd::Report::noiseFound }, { "humFound", &dmd::Report::humFound },
    { "rumbleFound", &dmd::Report::rumbleFound }, { "sidechain", &dmd::Report::sidechain },
    { "bleedFound", &dmd::Report::bleedFound }, { "musicInGaps", &dmd::Report::musicInGaps },
    { "ambienceFound", &dmd::Report::ambienceFound }, { "reverbFound", &dmd::Report::reverbFound },
    { "ambUnderFound", &dmd::Report::ambUnderFound },
};

// The sound groups are saved by name, so a group added in a later version gets its default.
juce::String maskToString(unsigned int mask, bool removed) {
    juce::StringArray a;
    for (int c = 0; c < dmd::kNumCategories; ++c)
        if ((((mask >> c) & 1u) != 0) == removed) a.add(dmd::kCategories[c].id);
    return a.joinIntoString(" ");
}

} // namespace

void DenoiseProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("version", DMD_VERSION);

    const auto l = engine.getLearned();
    auto* le = xml->createNewChildElement("Learned");
    le->setAttribute("humHz", l.humHz);
    le->setAttribute("gateThresholdDb", l.gateThresholdDb);
    le->setAttribute("hasProfile", l.hasProfile);
    le->setAttribute("rt60", l.rt60);
    le->setAttribute("reverbShare", l.reverbShare);
    juce::StringArray prof;
    for (float v : l.profileDb) prof.add(juce::String(v, 2));
    le->setAttribute("profileDb", prof.joinIntoString(" "));

    const auto d = getDiagnosis();
    if (d.done) {
        auto* de = xml->createNewChildElement("Diagnosis");
        de->setAttribute("when", d.when);
        for (const auto& f : kFloats) de->setAttribute(f.name, d.report.*(f.field));
        for (const auto& b : kBools) de->setAttribute(b.name, d.report.*(b.field));
    }

    // the sounds: which are removed, and what was heard (the list comes back with the project)
    auto* se = xml->createNewChildElement("Sounds");
    const unsigned int mask = removeMask.load();
    se->setAttribute("remove", maskToString(mask, true));
    se->setAttribute("keep", maskToString(mask, false));
    const auto scene = engine.getScene();
    se->setAttribute("seconds", scene.seconds);
    juce::StringArray heard;
    for (int c = 0; c < dmd::kNumCategories; ++c)
        if (scene.count[c] > 0)
            heard.add(juce::String(dmd::kCategories[c].id) + ":" + juce::String(scene.count[c]) + ":"
                      + juce::String(scene.best[c], 3) + ":" + juce::String(scene.lastSeconds[c], 2));
    se->setAttribute("heard", heard.joinIntoString(" "));
    copyXmlToBinary(*xml, destData);
}

void DenoiseProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName(apvts.state.getType())) return;

    dmd::Learned l;
    Diagnosis d;
    if (auto* le = xml->getChildByName("Learned")) {
        l.humHz = (float) le->getDoubleAttribute("humHz", 0.0);
        l.gateThresholdDb = (float) le->getDoubleAttribute("gateThresholdDb", -200.0);
        const auto prof = juce::StringArray::fromTokens(le->getStringAttribute("profileDb"), " ", "");
        l.hasProfile = le->getBoolAttribute("hasProfile", false) && prof.size() == dmd::kProfileBands;
        for (int b = 0; b < dmd::kProfileBands && b < prof.size(); ++b) l.profileDb[b] = prof[b].getFloatValue();
        l.rt60 = (float) le->getDoubleAttribute("rt60", 0.0);
        l.reverbShare = (float) le->getDoubleAttribute("reverbShare", 0.0);
        xml->removeChildElement(le, true);
    }
    unsigned int mask = dmd::defaultRemoveMask();
    dmd::SceneReport scene;
    if (auto* se = xml->getChildByName("Sounds")) {
        for (const auto& id : juce::StringArray::fromTokens(se->getStringAttribute("remove"), " ", "")) {
            const int c = dmd::categoryIndex(id.toRawUTF8());
            if (c >= 0) mask |= 1u << c;
        }
        for (const auto& id : juce::StringArray::fromTokens(se->getStringAttribute("keep"), " ", "")) {
            const int c = dmd::categoryIndex(id.toRawUTF8());
            if (c >= 0) mask &= ~(1u << c);
        }
        scene.seconds = (float) se->getDoubleAttribute("seconds", 0.0);
        for (const auto& h : juce::StringArray::fromTokens(se->getStringAttribute("heard"), " ", "")) {
            const auto f = juce::StringArray::fromTokens(h, ":", "");
            const int c = f.size() == 4 ? dmd::categoryIndex(f[0].toRawUTF8()) : -1;
            if (c < 0) continue;
            scene.count[c] = juce::jmax(0, f[1].getIntValue());
            scene.best[c] = f[2].getFloatValue();
            scene.lastSeconds[c] = f[3].getFloatValue();
        }
        xml->removeChildElement(se, true);
    }
    if (auto* de = xml->getChildByName("Diagnosis")) {
        d.done = true;
        d.when = de->getStringAttribute("when");
        for (const auto& f : kFloats) d.report.*(f.field) = (float) de->getDoubleAttribute(f.name, d.report.*(f.field));
        for (const auto& b : kBools) d.report.*(b.field) = de->getBoolAttribute(b.name, d.report.*(b.field));
        xml->removeChildElement(de, true);
    }
    apvts.replaceState(juce::ValueTree::fromXml(*xml));
    engine.setLearned(l);
    removeMask.store(mask);
    engine.restoreScene(scene);
    updateLatency();
    {
        const juce::ScopedLock sl(diagLock);
        diagnosis = d;
    }
    ++diagnosisCount;
}

juce::AudioProcessorEditor* DenoiseProcessor::createEditor() { return new DenoiseEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    dm::keepModuleLoaded();         // see HostSafe.h
    return new DenoiseProcessor();
}
