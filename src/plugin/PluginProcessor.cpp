// Diagnostic Musique Compresseur — plug-in processor
#include "PluginProcessor.h"
#include "PluginEditor.h"

#ifndef COMPR_VERSION
#define COMPR_VERSION "0.0.0"
#endif

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

const std::vector<Preset>& presets() {
    static const std::vector<Preset> list = {      //  comp  ratio  att    rel   mix   soft
        { "Voix naturelle",            0.45f, 1,  8.0f, 120.0f, 1.0f, 0.40f },
        { "Voix chantée douce",        0.42f, 0, 15.0f, 180.0f, 1.0f, 0.55f },
        { "Voix rap devant",           0.60f, 1,  3.0f,  80.0f, 1.0f, 0.45f },
        { "Voix agressive à calmer",   0.55f, 1,  2.0f, 100.0f, 1.0f, 0.85f },
        { "Chœurs collés",             0.62f, 1,  5.0f, 200.0f, 1.0f, 0.60f },
        { "Parallèle (énergie)",       0.80f, 2,  1.0f,  90.0f, 0.4f, 0.35f },
        { "Batterie punch",            0.50f, 1, 28.0f,  70.0f, 1.0f, 0.15f },
        { "Basse stable",              0.60f, 1, 12.0f, 150.0f, 1.0f, 0.00f },
        { "Morceau entier (colle)",    0.32f, 0, 30.0f, 200.0f, 1.0f, 0.30f },
        { "Adoucisseur seul",          0.00f, 0, 10.0f, 120.0f, 1.0f, 0.60f },
    };
    return list;
}

void CompProcessor::setCurrentProgram(int i) {
    program = juce::jlimit(0, getNumPrograms() - 1, i);
    const auto& q = presets()[(size_t) program];
    auto set = [this](const char* id, float v) { if (auto* prm = apvts.getParameter(id)) prm->setValueNotifyingHost(prm->convertTo0to1(v)); };
    set(ids::on, 1); set(ids::amount, q.comp); set(ids::ratio, (float) q.ratio); set(ids::attack, q.attack); set(ids::release, q.release);
    set(ids::mix, q.mix); set(ids::out, 0); set(ids::autoGain, 1); set(ids::softOn, 1); set(ids::soft, q.soft); set(ids::listen, 0);
}

bool CompProcessor::presetModified() const {
    const auto& q = presets()[(size_t) program];
    auto differs = [this](const char* id, float v) {
        auto* prm = apvts.getParameter(id);
        return prm != nullptr && std::abs(prm->getValue() - prm->convertTo0to1(v)) > 0.004f;
    };
    return differs(ids::on, 1) || differs(ids::amount, q.comp) || differs(ids::ratio, (float) q.ratio) || differs(ids::attack, q.attack)
        || differs(ids::release, q.release) || differs(ids::mix, q.mix) || differs(ids::out, 0) || differs(ids::autoGain, 1)
        || differs(ids::softOn, 1) || differs(ids::soft, q.soft);
}

juce::AudioProcessorValueTreeState::ParameterLayout CompProcessor::createLayout() {
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using NR = juce::NormalisableRange<float>;
    using Att = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [](float v, int) { return juce::String(juce::roundToInt(v * 100)) + " %"; };
    auto ms = [](float v, int) { return juce::String(v, v < 10.0f ? 1 : 0) + " ms"; };
    auto db = [](float v, int) { return (v > 0.04f ? "+" : "") + juce::String(v, 1) + " dB"; };
    auto pf = [&](const char* id, const juce::String& n, NR r, float d, std::function<juce::String(float, int)> f) {
        l.add(std::make_unique<APF>(juce::ParameterID { id, 1 }, n, r, d, Att().withStringFromValueFunction(f)));
    };
    NR at(0.1f, 50.0f, 0.1f); at.setSkewForCentre(6.0f);
    NR re(20.0f, 800.0f, 1.0f); re.setSkewForCentre(140.0f);
    l.add(std::make_unique<APB>(juce::ParameterID { ids::on, 1 }, "Compresseur", true));
    pf(ids::amount, "Compression", NR(0.0f, 1.0f, 0.01f), 0.45f, pct);
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { ids::ratio, 1 }, "Ratio", juce::StringArray { "2:1", "4:1", "8:1", "20:1" }, 1));
    pf(ids::attack, "Attaque", at, 8.0f, ms);
    pf(ids::release, U("Relâche"), re, 120.0f, ms);
    pf(ids::mix, "Mix", NR(0.0f, 1.0f, 0.01f), 1.0f, pct);
    pf(ids::out, "Sortie", NR(-18.0f, 18.0f, 0.1f), 0.0f, db);
    l.add(std::make_unique<APB>(juce::ParameterID { ids::autoGain, 1 }, "Gain auto", true));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::softOn, 1 }, "Adoucisseur actif", true));
    pf(ids::soft, "Adoucisseur", NR(0.0f, 1.0f, 0.01f), 0.4f, pct);
    l.add(std::make_unique<APB>(juce::ParameterID { ids::listen, 1 }, U("Écoute"), false));
    return l;
}

CompProcessor::CompProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "COMPRESSEUR", createLayout()) {
    engine.prepare(48000.0, 512);
    setLatencySamples(engine.latencySamples());
}

bool CompProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return in.size() <= out.size();
}

void CompProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const double sr = sampleRate > 1000.0 && sampleRate < 1.0e6 ? sampleRate : 48000.0;
    engine.prepare(sr, std::max(1, samplesPerBlock));
    setLatencySamples(engine.latencySamples());
    prepared = true;
}

void CompProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = std::min(getTotalNumInputChannels(), buffer.getNumChannels());
    const int numOut = std::min(getTotalNumOutputChannels(), buffer.getNumChannels());
    if (!prepared || n <= 0 || numIn <= 0 || numOut <= 0) return;
    comp::Params p;
    auto P = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    static const float ratios[] = { 2.0f, 4.0f, 8.0f, 20.0f };
    p.compOn = P(ids::on) > 0.5f;
    p.amount = P(ids::amount);
    p.ratio = ratios[juce::jlimit(0, 3, juce::roundToInt(P(ids::ratio)))];
    p.attackMs = P(ids::attack);
    p.releaseMs = P(ids::release);
    p.mix = P(ids::mix);
    p.outDb = P(ids::out);
    p.autoGain = P(ids::autoGain) > 0.5f;
    p.softOn = P(ids::softOn) > 0.5f;
    p.soft = P(ids::soft);
    p.listen = P(ids::listen) > 0.5f;
    const float* ins[2] = { buffer.getReadPointer(0), buffer.getReadPointer(numIn > 1 ? 1 : 0) };
    float* outs[2] = { buffer.getWritePointer(0), buffer.getWritePointer(numOut > 1 ? 1 : 0) };
    // the engine reads a sample before writing it, so it can work in place
    engine.process(ins, numIn, outs, numOut, n, p);
}

juce::File CompProcessor::defaultLayoutFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Diagnostic Music").getChildFile("Compresseur").getChildFile("layout.txt");
}

void CompProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("program", program);
    xml->setAttribute("version", COMPR_VERSION);
    if (uiLayout.isNotEmpty()) xml->setAttribute("uiLayout", uiLayout);
    copyXmlToBinary(*xml, destData);
}

void CompProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(apvts.state.getType())) {
        program = juce::jlimit(0, getNumPrograms() - 1, xml->getIntAttribute("program", 0));
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
        const auto layout = xml->getStringAttribute("uiLayout");
        if (layout.isNotEmpty()) {
            juce::MessageManager::callAsync([safe = juce::WeakReference<CompProcessor>(this), layout] {
                if (auto* self = safe.get()) { self->uiLayout = layout; ++self->uiLayoutSerial; }
            });
        }
    }
}

juce::AudioProcessorEditor* CompProcessor::createEditor() { return new CompEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompProcessor(); }
