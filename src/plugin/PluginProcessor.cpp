// Diagnostic Musique Denoise — plug-in processor (see PluginProcessor.h)
#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;
using NR = juce::NormalisableRange<float>;

static juce::String U(const char* t) { return juce::String::fromUTF8(t); }
static juce::String dbRed(float v, int) { return v < 0.05f ? U("0 dB") : "-" + juce::String(v, v < 10 ? 1 : 0) + " dB"; }
static juce::String dbSigned(float v, int) { return (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; }
static juce::String hz(float v, int) { return juce::String(juce::roundToInt(v)) + " Hz"; }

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
    l.add(std::make_unique<APF>(juce::ParameterID { ids::gateThr, 1 }, U("Voix autour : seuil"),
                                NR(-12.0f, 12.0f, 0.1f), 0.0f,
                                juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction(dbSigned)));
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
    engine.prepare(sampleRate, nch);
    const int lat = engine.latencySamples();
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
    p.listenRemoved = on(ids::listen);
    p.outputDb = P(ids::output)->load();
    run(buffer, p);
}

// Bypassed: everything fades out, but the latency stays (the host's delay compensation keeps
// the vocal in time with the other tracks) and the switch is click-free.
void DenoiseProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumSamples() > 0) run(buffer, dmd::Params());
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
    setParam(ids::gateOn, r.ambienceFound ? 1.0f : 0.0f);
}

void DenoiseProcessor::timerCallback() {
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
};
const BoolField kBools[] = {
    { "valid", &dmd::Report::valid }, { "noiseFound", &dmd::Report::noiseFound }, { "humFound", &dmd::Report::humFound },
    { "rumbleFound", &dmd::Report::rumbleFound }, { "sidechain", &dmd::Report::sidechain },
    { "bleedFound", &dmd::Report::bleedFound }, { "musicInGaps", &dmd::Report::musicInGaps },
    { "ambienceFound", &dmd::Report::ambienceFound },
};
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
        xml->removeChildElement(le, true);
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
    {
        const juce::ScopedLock sl(diagLock);
        diagnosis = d;
    }
    ++diagnosisCount;
}

juce::AudioProcessorEditor* DenoiseProcessor::createEditor() { return new DenoiseEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DenoiseProcessor(); }
