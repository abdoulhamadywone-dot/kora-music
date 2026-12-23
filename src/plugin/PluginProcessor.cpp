// LAABAL — plug-in processor (see PluginProcessor.h)
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "HostSafe.h"

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

namespace {
struct Default { int type; float freq, q; int slope; };
// a classic layout, every band off: switch on (or double-click the curve) what you need
const Default kDefaults[deq::kBands] = {
    { deq::LowCut, 30.0f, 0.71f, 3 }, { deq::LowShelf, 100.0f, 0.71f, 3 }, { deq::Bell, 250.0f, 1.0f, 3 },
    { deq::Bell, 700.0f, 1.0f, 3 },   { deq::Bell, 2000.0f, 1.0f, 3 },     { deq::Bell, 5000.0f, 1.0f, 3 },
    { deq::HighShelf, 10000.0f, 0.71f, 3 }, { deq::HighCut, 18000.0f, 0.71f, 1 } };

juce::NormalisableRange<float> logRange(float lo, float hi) {
    return { lo, hi,
             [](float a, float b, float v) { return a * std::pow(b / a, v); },
             [](float a, float b, float x) { return std::log(x / a) / std::log(b / a); },
             [](float, float, float x) { return x; } };
}
juce::String hzText(float v) {
    return v >= 1000.0f ? juce::String(v / 1000.0f, v >= 10000.0f ? 1 : 2).replaceCharacter('.', ',') + " kHz"
                        : juce::String(juce::roundToInt(v)) + " Hz";
}
juce::String dbText(float v) { return (v > 0.04f ? "+" : "") + juce::String(v, 1).replaceCharacter('.', ',') + " dB"; }
}

juce::AudioProcessorValueTreeState::ParameterLayout EqProcessor::createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    const StringArray types { U("Cloche"), U("Plateau grave"), U("Plateau aigu"), U("Coupe-bas"), U("Coupe-haut"), U("Coupure (notch)") };
    const StringArray slopes { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" };
    const StringArray places { U("Stéréo"), U("Mid (centre)"), U("Side (côtés)"), U("Gauche"), U("Droite") };
    for (int b = 0; b < deq::kBands; ++b) {
        const String n = U("Bande ") + String(b + 1) + " ";
        const auto& d = kDefaults[b];
        auto hz = AudioParameterFloatAttributes().withLabel("Hz").withStringFromValueFunction([](float v, int) { return hzText(v); });
        auto db = AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float v, int) { return dbText(v); });
        auto qa = AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return String(v, 2).replaceCharacter('.', ','); });
        auto th = AudioParameterFloatAttributes().withLabel("dBFS").withStringFromValueFunction([](float v, int) { return String(v, 1).replaceCharacter('.', ',') + " dBFS"; });
        auto dy = AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float v, int) {
            return std::abs(v) < 0.05f ? U("statique") : dbText(v); });
        l.add(std::make_unique<AudioParameterBool>(ParameterID { pid(b, "on"), 1 }, n + U("active"), false));
        l.add(std::make_unique<AudioParameterChoice>(ParameterID { pid(b, "type"), 1 }, n + U("type"), types, d.type));
        l.add(std::make_unique<AudioParameterFloat>(ParameterID { pid(b, "freq"), 1 }, n + U("fréquence"), logRange(10.0f, 30000.0f), d.freq, hz));
        l.add(std::make_unique<AudioParameterFloat>(ParameterID { pid(b, "gain"), 1 }, n + U("gain"), NormalisableRange<float>(-30.0f, 30.0f, 0.01f), 0.0f, db));
        l.add(std::make_unique<AudioParameterFloat>(ParameterID { pid(b, "q"), 1 }, n + U("largeur (Q)"), logRange(0.1f, 40.0f), d.q, qa));
        l.add(std::make_unique<AudioParameterChoice>(ParameterID { pid(b, "slope"), 1 }, n + U("pente"), slopes, d.slope));
        l.add(std::make_unique<AudioParameterChoice>(ParameterID { pid(b, "place"), 1 }, n + U("placement"), places, 0));
        l.add(std::make_unique<AudioParameterFloat>(ParameterID { pid(b, "dyn"), 1 }, n + U("dynamique"), NormalisableRange<float>(-24.0f, 24.0f, 0.01f), 0.0f, dy));
        l.add(std::make_unique<AudioParameterFloat>(ParameterID { pid(b, "thr"), 1 }, n + U("seuil"), NormalisableRange<float>(-60.0f, 0.0f, 0.01f), -24.0f, th));
    }
    l.add(std::make_unique<AudioParameterFloat>(ParameterID { "out", 1 }, U("Sortie"), NormalisableRange<float>(-24.0f, 24.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float v, int) { return dbText(v); })));
    l.add(std::make_unique<AudioParameterBool>(ParameterID { "autogain", 1 }, U("Gain auto"), false));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID { "analyser", 1 }, U("Analyseur"),
        StringArray { U("Avant + après"), U("Après"), U("Arrêté") }, 0, AudioParameterChoiceAttributes().withAutomatable(false)));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID { "scale", 1 }, U("Échelle"),
        StringArray { U("± 6 dB"), U("± 12 dB"), U("± 24 dB") }, 1, AudioParameterChoiceAttributes().withAutomatable(false)));
    return l;
}

EqProcessor::EqProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "DiagnosticEQ", createLayout()) {
    for (int b = 0; b < deq::kBands; ++b) {
        auto get = [&](const char* w) { return apvts.getRawParameterValue(pid(b, w)); };
        bp[b] = { get("on"), get("type"), get("freq"), get("gain"), get("q"), get("slope"), get("place"), get("dyn"), get("thr") };
    }
    outDb = apvts.getRawParameterValue("out");
    autoGain = apvts.getRawParameterValue("autogain");
    engine.setParams(currentParams());
}

deq::Params EqProcessor::currentParams() const {
    deq::Params p;
    for (int b = 0; b < deq::kBands; ++b) {
        auto& o = p.band[b];
        const auto& s = bp[b];
        o.on = s.on->load() > 0.5f;
        o.type = juce::jlimit(0, deq::kNumTypes - 1, (int) s.type->load());
        o.freq = s.freq->load(); o.gain = s.gain->load(); o.q = s.q->load();
        o.slope = juce::jlimit(0, deq::kNumSlopes - 1, (int) s.slope->load());
        o.place = juce::jlimit(0, deq::kNumPlaces - 1, (int) s.place->load());
        o.dynRange = std::abs(s.dyn->load()) < 0.05f ? 0.0f : s.dyn->load();
        o.dynThreshold = s.thr->load();
    }
    p.outputDb = outDb->load();
    p.autoGain = autoGain->load() > 0.5f;
    p.solo = solo.load();
    return p;
}

std::vector<std::pair<juce::String, float>> EqProcessor::presetValues(int i) const {
    std::vector<std::pair<juce::String, float>> v;
    const auto& q = eqPresets()[(size_t) juce::jlimit(0, (int) eqPresets().size() - 1, i)];
    for (int b = 0; b < deq::kBands; ++b) {
        const auto& d = kDefaults[b];
        EqBand e { b, d.type, d.freq, 0, d.q, 0, -24, d.slope };
        bool on = false;
        for (auto& x : q.bands) if (x.band == b) { e = x; on = true; }
        v.insert(v.end(), { { pid(b, "on"), on ? 1.0f : 0.0f }, { pid(b, "type"), (float) e.type }, { pid(b, "freq"), e.freq }, { pid(b, "gain"), e.gain },
                            { pid(b, "q"), e.q }, { pid(b, "slope"), (float) e.slope }, { pid(b, "place"), 0.0f }, { pid(b, "dyn"), e.dyn }, { pid(b, "thr"), e.thr } });
    }
    v.push_back({ "out", 0.0f });
    return v;
}

void EqProcessor::setCurrentProgram(int i) {
    program = juce::jlimit(0, getNumPrograms() - 1, i);
    for (auto& [id, x] : presetValues(program)) if (auto* p = apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(x));
}

bool EqProcessor::presetModified() const {
    for (auto& [id, x] : presetValues(program))
        if (auto* p = apvts.getParameter(id)) if (std::abs(p->getValue() - p->convertTo0to1(x)) > 0.002f) return true;
    return false;
}

void EqProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    rate = sampleRate;
    engine.setParams(currentParams());
    engine.prepare(sampleRate, samplesPerBlock);
    setLatencySamples(0);
}

bool EqProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void EqProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int in = getTotalNumInputChannels(), out = getTotalNumOutputChannels();
    for (int c = in; c < out; ++c) buffer.clear(c, 0, buffer.getNumSamples());
    engine.setParams(currentParams());
    engine.process(buffer.getArrayOfWritePointers(), juce::jmin(in, out, buffer.getNumChannels()), buffer.getNumSamples());
}

juce::AudioProcessorEditor* EqProcessor::createEditor() { return new EqEditor(*this); }

void EqProcessor::getStateInformation(juce::MemoryBlock& dest) {
    auto state = apvts.copyState();
    state.setProperty("program", program, nullptr);
    state.setProperty("selected", selectedBand.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, dest);
}

void EqProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size)) {
        if (! xml->hasTagName(apvts.state.getType())) return;
        auto tree = juce::ValueTree::fromXml(*xml);
        selectedBand = juce::jlimit(0, deq::kBands - 1, (int) tree.getProperty("selected", 2));
        program = juce::jlimit(0, getNumPrograms() - 1, (int) tree.getProperty("program", 0));
        apvts.replaceState(tree);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    dm::keepModuleLoaded();         // see HostSafe.h
    return new EqProcessor();
}
