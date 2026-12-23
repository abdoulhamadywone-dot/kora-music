// Diagnostic Musique Deesser — plug-in processor
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "HostSafe.h"

#ifndef DEESSER_VERSION
#define DEESSER_VERSION "0.0.0"
#endif

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

juce::AudioProcessorValueTreeState::ParameterLayout DeesserProcessor::createLayout() {
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using NR = juce::NormalisableRange<float>;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [](float v, int) { return juce::String(juce::roundToInt(v * 100)) + " %"; };
    l.add(std::make_unique<APB>(juce::ParameterID { ids::deess, 1 }, "Deesser", true));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::amount, 1 }, "Sifflantes", NR(0.0f, 1.0f, 0.01f), 0.5f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::redeess, 1 }, "Redeesser", true));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::soft, 1 }, "Douceur", NR(0.0f, 1.0f, 0.01f), 0.4f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::clarity, 1 }, U("Clarté"), NR(0.0f, 1.0f, 0.01f), 0.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::listen, 1 }, U("Écoute"), false));
    return l;
}

DeesserProcessor::DeesserProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "DEESSER", createLayout()) {
    engine.prepare(48000.0, 512);
    setLatencySamples(engine.latencySamples());
}

bool DeesserProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return in.size() <= out.size();
}

void DeesserProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const double sr = sampleRate > 1000.0 && sampleRate < 1.0e6 ? sampleRate : 48000.0;
    engine.prepare(sr, std::max(1, samplesPerBlock));
    scratch.setSize(2, std::max(1, samplesPerBlock), false, true, true);
    setLatencySamples(engine.latencySamples());
    prepared = true;
}

void DeesserProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = std::min(getTotalNumInputChannels(), buffer.getNumChannels());
    const int numOut = std::min(getTotalNumOutputChannels(), buffer.getNumChannels());
    if (!prepared || n <= 0 || numIn <= 0 || numOut <= 0) return;
    dees::Params p;
    p.deessOn = apvts.getRawParameterValue(ids::deess)->load() > 0.5f;
    p.amount = apvts.getRawParameterValue(ids::amount)->load();
    p.redeessOn = apvts.getRawParameterValue(ids::redeess)->load() > 0.5f;
    p.softness = apvts.getRawParameterValue(ids::soft)->load();
    p.clarity = apvts.getRawParameterValue(ids::clarity)->load();
    p.listen = apvts.getRawParameterValue(ids::listen)->load() > 0.5f;
    const float* ins[2] = { buffer.getReadPointer(0), buffer.getReadPointer(numIn > 1 ? 1 : 0) };
    float* outs[2] = { buffer.getWritePointer(0), buffer.getWritePointer(numOut > 1 ? 1 : 0) };
    // the engine reads a sample before writing it, so it can work in place
    engine.process(ins, numIn, outs, numOut, n, p);
}

juce::File DeesserProcessor::defaultLayoutFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Diagnostic Music").getChildFile("Deesser").getChildFile("layout.txt");
}

void DeesserProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("version", DEESSER_VERSION);
    if (uiLayout.isNotEmpty()) xml->setAttribute("uiLayout", uiLayout);
    copyXmlToBinary(*xml, destData);
}

void DeesserProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(apvts.state.getType())) {
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
        const auto layout = xml->getStringAttribute("uiLayout");
        if (layout.isNotEmpty()) {
            juce::MessageManager::callAsync([safe = juce::WeakReference<DeesserProcessor>(this), layout] {
                if (auto* self = safe.get()) { self->uiLayout = layout; ++self->uiLayoutSerial; }
            });
        }
    }
}

juce::AudioProcessorEditor* DeesserProcessor::createEditor() { return new DeesserEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    dm::keepModuleLoaded();         // see HostSafe.h
    return new DeesserProcessor();
}
