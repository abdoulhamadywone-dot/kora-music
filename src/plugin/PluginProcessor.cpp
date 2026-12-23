// POTAL — plug-in processor
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "HostSafe.h"

#ifndef COMPR_VERSION
#define COMPR_VERSION "0.0.0"
#endif

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

// ============================================================================ presets
CompProcessor::Values CompProcessor::factoryValues(int i) {
    const auto& q = comp::kPresets[juce::jlimit(0, comp::kNumPresets - 1, i)];
    Values v { { ids::on, 1.0f }, { ids::model, (float) q.model }, { ids::mix, q.mix }, { ids::out, 0.0f }, { ids::autoGain, 1.0f },
               { ids::softOn, q.soft >= 0 ? 1.0f : 0.0f }, { ids::soft, juce::jmax(0.0f, q.soft) }, { ids::listen, 0.0f },
               { ids::micOn, q.mic >= 0 ? 1.0f : 0.0f }, { ids::proximity, 0.0f } };
    if (q.mic >= 0) { v.push_back({ ids::mic, (float) q.mic }); v.push_back({ ids::micAmount, q.micAmt }); }
    if (q.model == comp::Lampe) {
        v.push_back({ ids::peakRed, q.main }); v.push_back({ ids::limit, (float) q.sub }); v.push_back({ ids::hiFreq, q.att });
    } else if (q.model == comp::Transistor) {
        v.push_back({ ids::input, q.main }); v.push_back({ ids::fetRatio, (float) q.sub }); v.push_back({ ids::fetAttack, q.att });
        v.push_back({ ids::fetRelease, q.rel }); v.push_back({ ids::blue, q.blue ? 1.0f : 0.0f });
    } else {
        v.push_back({ ids::amount, q.main }); v.push_back({ ids::ratio, (float) q.sub }); v.push_back({ ids::attack, q.att }); v.push_back({ ids::release, q.rel });
    }
    return v;
}

void CompProcessor::applyValues(const Values& v) {
    for (auto& [id, x] : v) if (auto* prm = apvts.getParameter(id)) prm->setValueNotifyingHost(prm->convertTo0to1(x));
}

void CompProcessor::setCurrentProgram(int i) {
    program = juce::jlimit(0, getNumPrograms() - 1, i);
    userPreset.clear();
    reference = factoryValues(program);
    applyValues(reference);
}

bool CompProcessor::presetModified() const {
    for (auto& [id, x] : reference)
        if (auto* prm = apvts.getParameter(id))
            if (id != ids::listen && std::abs(prm->getValue() - prm->convertTo0to1(x)) > 0.004f) return true;
    return false;
}

juce::String CompProcessor::presetName() const {
    return userPreset.isNotEmpty() ? userPreset : U(comp::kPresets[juce::jlimit(0, comp::kNumPresets - 1, program)].name);
}

juce::File CompProcessor::userPresetFolder() { return defaultLayoutFile().getSiblingFile(U("Mes préréglages")); }

juce::StringArray CompProcessor::userPresets() {
    juce::StringArray n;
    for (auto& f : userPresetFolder().findChildFiles(juce::File::findFiles, false, "*.potal")) n.add(f.getFileNameWithoutExtension());
    n.sortNatural();
    return n;
}

bool CompProcessor::saveUserPreset(const juce::String& wanted) {
    const auto name = juce::File::createLegalFileName(wanted.trim()).substring(0, 40).trim();
    if (name.isEmpty()) return false;
    juce::XmlElement xml("POTAL");
    xml.setAttribute("version", COMPR_VERSION);
    Values v;
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm))
            if (r->paramID != ids::cal && r->paramID != ids::listen && ! r->paramID.startsWith("corr")) {      // level and microphone of the voice belong to the project
                const float x = r->convertFrom0to1(r->getValue());
                v.push_back({ r->paramID, x });
                auto* e = xml.createNewChildElement("P");
                e->setAttribute("id", r->paramID);
                e->setAttribute("v", (double) x);
            }
    if (!userPresetFolder().createDirectory() || !xml.writeTo(userPresetFolder().getChildFile(name + ".potal"))) return false;
    userPreset = name;
    reference = v;
    return true;
}

CompProcessor::Values CompProcessor::readUserPreset(const juce::String& name) {
    Values v;
    if (auto xml = juce::parseXML(userPresetFolder().getChildFile(name + ".potal")))
        if (xml->hasTagName("POTAL"))
            for (auto* e : xml->getChildIterator()) v.push_back({ e->getStringAttribute("id"), (float) e->getDoubleAttribute("v") });
    return v;
}

bool CompProcessor::loadUserPreset(const juce::String& name) {
    auto v = readUserPreset(name);
    if (v.empty()) return false;
    userPreset = name;
    reference = v;
    applyValues(reference);
    return true;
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
    // 2.0
    auto num = [](float v, int) { return juce::String(v, 0); };
    auto speed = [](float v, int) { return juce::String(v, 1); };
    auto pb = [&](const char* id, const juce::String& n, bool d) { l.add(std::make_unique<APB>(juce::ParameterID { id, 1 }, n, d)); };
    auto pc = [&](const char* id, const juce::String& n, juce::StringArray a, int d) { l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id, 1 }, n, a, d)); };
    juce::StringArray micNames;
    for (auto& m : comp::mics) micNames.add(U(m.name));
    pc(ids::model, U("Modèle"), { "Lampe", "Transistor", "Moderne" }, 1);
    pf(ids::peakRed, U("Réduction (Lampe)"), NR(0.0f, 100.0f, 0.5f), 40.0f, num);
    pb(ids::limit, "Limiteur (Lampe)", false);
    pf(ids::hiFreq, "HF (Lampe)", NR(0.0f, 1.0f, 0.01f), 0.2f, pct);
    pf(ids::input, U("Entrée (Transistor)"), NR(-12.0f, 36.0f, 0.1f), 6.0f, db);
    pc(ids::fetRatio, "Ratio (Transistor)", { "4", "8", "12", "20", "ALL" }, 0);
    pf(ids::fetAttack, "Attaque (Transistor)", NR(1.0f, 7.0f, 0.1f), 3.0f, speed);
    pf(ids::fetRelease, U("Relâche (Transistor)"), NR(1.0f, 7.0f, 0.1f), 5.0f, speed);
    pb(ids::blue, U("Révision bleue"), false);
    pb(ids::link, U("Stéréo liée"), true);
    pc(ids::hum, "Analogique", { "OFF", "50 Hz", "60 Hz" }, 0);
    pf(ids::cal, "Calage du niveau", NR(-24.0f, 36.0f, 0.1f), 0.0f, db);
    pb(ids::micOn, "Micro actif", false);
    pc(ids::mic, "Micro voulu", micNames, 0);
    static const char* corrNames[] = { "graves", "bas-médiums", "présence", "aigus" };
    for (int i = 0; i < 4; ++i) pf(ids::corr[i], U("Correction ") + U(corrNames[i]), NR(-12.0f, 12.0f, 0.1f), 0.0f, db);
    pf(ids::micAmount, "Dosage micro", NR(0.0f, 1.0f, 0.01f), 1.0f, pct);
    pf(ids::proximity, U("Proximité"), NR(-1.0f, 1.0f, 0.01f), 0.0f, [](float v, int) { return std::abs(v) < 0.005f ? juce::String("0") : (v > 0 ? "+" : "") + juce::String(juce::roundToInt(v * 100)); });
    return l;
}

CompProcessor::CompProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "COMPRESSEUR", createLayout()) {
    reference = factoryValues(0);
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
    auto I = [&](const char* id) { return juce::roundToInt(P(id)); };
    p.model = juce::jlimit(0, 2, I(ids::model));
    p.peakRed = P(ids::peakRed);
    p.limiter = P(ids::limit) > 0.5f;
    p.hiFreq = P(ids::hiFreq);
    p.inputDb = P(ids::input);
    p.fetRatio = juce::jlimit(0, 4, I(ids::fetRatio));
    p.fetAttack = P(ids::fetAttack);
    p.fetRelease = P(ids::fetRelease);
    p.blue = P(ids::blue) > 0.5f;
    p.link = P(ids::link) > 0.5f;
    p.hum = I(ids::hum);
    p.calDb = P(ids::cal);
    p.micOn = P(ids::micOn) > 0.5f;
    p.mic = juce::jlimit(0, comp::kMics - 1, I(ids::mic));
    for (int i = 0; i < 4; ++i) p.corr[i] = P(ids::corr[i]);
    p.micAmount = P(ids::micAmount);
    p.proximity = P(ids::proximity);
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
    xml->setAttribute("userPreset", userPreset);
    xml->setAttribute("meter", meterMode);
    xml->setAttribute("micVerdict", micVerdict);
    if (uiLayout.isNotEmpty()) xml->setAttribute("uiLayout", uiLayout);
    copyXmlToBinary(*xml, destData);
}

void CompProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(apvts.state.getType())) {
        program = juce::jlimit(0, getNumPrograms() - 1, xml->getIntAttribute("program", 0));
        userPreset = xml->getStringAttribute("userPreset");
        micVerdict = juce::jlimit(-1, (int) comp::Muddy, xml->getIntAttribute("micVerdict", -1));
        meterMode = juce::jlimit(0, 2, xml->getIntAttribute("meter", 0));
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
        if (xml->getChildByAttribute("id", ids::model) == nullptr) {         // saved by version 1: same sound as before
            program = 0;
            if (auto* m = apvts.getParameter(ids::model)) m->setValueNotifyingHost(m->convertTo0to1((float) comp::Moderne));
        }
        reference = userPreset.isNotEmpty() ? readUserPreset(userPreset) : factoryValues(program);
        const auto layout = xml->getStringAttribute("uiLayout");
        if (layout.isNotEmpty()) {
            juce::MessageManager::callAsync([safe = juce::WeakReference<CompProcessor>(this), layout] {
                if (auto* self = safe.get()) { self->uiLayout = layout; ++self->uiLayoutSerial; }
            });
        }
    }
}

juce::AudioProcessorEditor* CompProcessor::createEditor() { return new CompEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    dm::keepModuleLoaded();         // see HostSafe.h
    return new CompProcessor();
}
