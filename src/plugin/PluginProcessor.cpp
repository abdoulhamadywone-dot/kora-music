#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"
#include "HostSafe.h"

using namespace koravox;
using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;
using API = juce::AudioParameterInt;
using NR = juce::NormalisableRange<float>;

juce::StringArray keyNames() {
    juce::StringArray s;
    for (int i = 0; i < 12; ++i) s.add(juce::String(noteNameFr(i)) + " (" + noteNameEn(i) + ")");
    return s;
}

juce::String intervalLabel(int mode, int v) {
    switch (mode) {
        case 0: { // scale degrees
            static const char* names[] = { "Unisson", "2de", "3ce", "4te", "5te", "6te", "7e", "Octave",
                                           "9e", "10e", "11e", "12e", "13e", "14e", "2 Oct" };
            int a = std::abs(v);
            if (a == 0) return "Unisson";
            return juce::String(v > 0 ? "+" : "-") + names[juce::jlimit(0, 14, a)];
        }
        case 1: return v == 0 ? "Unisson" : "Accord " + juce::String(v > 0 ? "+" : "") + juce::String(v);
        case 2: return v == 0 ? "0 dt" : juce::String(v > 0 ? "+" : "") + juce::String(v) + " dt";
        default: return "MIDI";
    }
}

static juce::String U(const char* t) { return juce::String::fromUTF8(t); }

static juce::String pct(float v, int) { return juce::String(juce::roundToInt(v * 100.0f)) + " %"; }
static juce::String dbs(float v, int) { return (v <= -59.9f ? juce::String("Off") : juce::String(v, 1) + " dB"); }
static juce::String ms(float v, int) { return juce::String(v, v < 10 ? 1 : 0) + " ms"; }
static juce::String semis(float v, int) { return juce::String(v > 0 ? "+" : "") + juce::String(v, 2) + " dt"; }
static juce::String cents(float v, int) { return juce::String(v > 0 ? "+" : "") + juce::String(juce::roundToInt(v)) + " ct"; }
static juce::String hz(float v, int) { return v >= 1000 ? juce::String(v / 1000.0f, 1) + " kHz" : juce::String(juce::roundToInt(v)) + " Hz"; }

static std::unique_ptr<APF> fp(const juce::String& id, const juce::String& name, NR r, float def,
                                juce::String (*fmt)(float, int)) {
    return std::make_unique<APF>(juce::ParameterID { id, 1 }, name, r, def,
                                 juce::AudioParameterFloatAttributes().withStringFromValueFunction(fmt));
}

juce::AudioProcessorValueTreeState::ParameterLayout KoraVoxProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout L;
    auto skewed = [](float lo, float hi, float centre) { NR r(lo, hi); r.setSkewForCentre(centre); return r; };

    // --- music
    L.add(std::make_unique<APC>(juce::ParameterID { ids::key, 1 }, U("Tonalité"), keyNames(), 0));
    L.add(std::make_unique<APC>(juce::ParameterID { ids::scale, 1 }, "Gamme",
        juce::StringArray::fromTokens(U("Majeur|Mineur naturel|Mineur harmonique|Mineur mélodique|Dorien|Phrygien|Lydien|Mixolydien|Locrien|Pentatonique majeur|Pentatonique mineur|Blues|Chromatique"), "|", ""), 0));
    L.add(std::make_unique<APC>(juce::ParameterID { ids::mode, 1 }, "Mode harmonie",
        juce::StringArray { "Gamme", "Accord", "Intervalle fixe", "Clavier MIDI" }, 0));
    L.add(std::make_unique<APC>(juce::ParameterID { ids::chordRoot, 1 }, "Accord fondamentale", keyNames(), 0));
    L.add(std::make_unique<APC>(juce::ParameterID { ids::chordType, 1 }, "Accord type",
        juce::StringArray { "Majeur", "Mineur", "7", "maj7", "m7", "sus2", "sus4", "dim", "aug", "6", "m6", "add9", "9", "m9" }, 0));

    // --- lead
    L.add(fp(ids::leadLevel, "Voix lead niveau", NR(-60, 6, 0.1f), 0, dbs));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::leadMute, 1 }, "Voix lead muet", false));
    L.add(fp(ids::correction, U("Autotune quantité"), NR(0, 1, 0.001f), 0, pct));
    L.add(fp(ids::retune, "Autotune vitesse", skewed(0, 400, 60), 40, ms));
    L.add(fp(ids::leadPitch, "Voix lead hauteur", NR(-12, 12, 0.01f), 0, semis));
    L.add(fp(ids::leadFormant, "Voix lead formant", NR(-12, 12, 0.01f), 0, semis));
    L.add(fp(ids::tuneHuman, "Autotune naturel", NR(0, 1, 0.001f), 0, pct));
    L.add(fp(ids::flexTune, "Autotune flex-tune", NR(0, 1, 0.001f), 0, pct));
    L.add(fp(ids::tuneVib, "Autotune vibrato", NR(0, 2, 0.001f), 1, pct));

    // --- doubler
    L.add(fp(ids::dblLevel, "Doublage niveau", NR(-60, 0, 0.1f), -60, dbs));
    L.add(fp(ids::dblWidth, "Doublage largeur", NR(0, 1, 0.001f), 0.85f, pct));
    L.add(fp(ids::dblTight, U("Doublage serré"), NR(0, 1, 0.001f), 0.5f, pct));
    L.add(fp(ids::dblDetune, U("Doublage désaccord"), NR(0, 30, 0.1f), 8, cents));

    // --- harmony global
    L.add(fp(ids::harmLevel, U("Chœur niveau"), NR(-24, 6, 0.1f), 0, dbs));
    L.add(fp(ids::glide, U("Chœur glisse"), skewed(3, 300, 40), 35, ms));
    L.add(fp(ids::snap, U("Chœur justesse"), NR(0, 1, 0.001f), 0.6f, pct));
    L.add(fp(ids::humanize, U("Chœur humain"), NR(0, 1, 0.001f), 0.35f, pct));
    L.add(fp(ids::sibGate, "Anti-sifflantes", NR(0, 1, 0.001f), 0.7f, pct));

    static const int defIv[kNumVoices] = { 2, 4, -3, 7, -7, 9 };
    static const float defPan[kNumVoices] = { -0.45f, 0.45f, -0.75f, 0.75f, 0.0f, 0.25f };
    for (int v = 0; v < kNumVoices; ++v) {
        juce::String n = "Voix " + juce::String(v + 1) + " ";
        L.add(std::make_unique<APB>(juce::ParameterID { ids::voice(v, "on"), 1 }, n + "active", false));
        L.add(std::make_unique<API>(juce::ParameterID { ids::voice(v, "iv"), 1 }, n + "intervalle", -14, 14, defIv[v],
            juce::AudioParameterIntAttributes().withStringFromValueFunction([](int x, int) { return juce::String(x); })));
        L.add(fp(ids::voice(v, "lvl"), n + "niveau", NR(-48, 6, 0.1f), -6, dbs));
        L.add(std::make_unique<APF>(juce::ParameterID { ids::voice(v, "pan"), 1 }, n + "panoramique", NR(-1, 1, 0.01f), defPan[v],
            juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float x, int) {
                int p = juce::roundToInt(x * 100);
                return p == 0 ? juce::String("C") : (p < 0 ? "G " + juce::String(-p) : "D " + juce::String(p)); })));
        L.add(fp(ids::voice(v, "fmt"), n + "formant", NR(-6, 6, 0.01f), 0, semis));
        L.add(fp(ids::voice(v, "det"), n + U("désaccord"), NR(-50, 50, 0.1f), 0, cents));
        L.add(fp(ids::voice(v, "dly"), n + "retard", NR(0, 120, 0.1f), 0, ms));
    }

    // --- chain
    L.add(fp(ids::inGain, U("Entrée"), NR(-24, 24, 0.1f), 0, dbs));
    L.add(fp(ids::hpf, "Coupe-bas", skewed(20, 400, 90), 20, hz));
    L.add(fp(ids::eqLow, "EQ graves", NR(-12, 12, 0.1f), 0, dbs));
    L.add(fp(ids::eqMud, "EQ boue (320 Hz)", NR(-12, 12, 0.1f), 0, dbs));
    L.add(fp(ids::eqPres, U("EQ présence"), NR(-12, 12, 0.1f), 0, dbs));
    L.add(fp(ids::eqAir, "EQ air", NR(-12, 12, 0.1f), 0, dbs));
    L.add(fp(ids::deEss, "De-esseur", NR(0, 1, 0.001f), 0, pct));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::compOn, 1 }, "Compresseur actif", false));
    L.add(fp(ids::compThr, "Comp seuil", NR(-48, 0, 0.1f), -18, dbs));
    L.add(fp(ids::compRatio, "Comp ratio", skewed(1, 20, 4), 3, [](float v, int) { return juce::String(v, 1) + ":1"; }));
    L.add(fp(ids::compAtk, "Comp attaque", skewed(0.1f, 100, 10), 8, ms));
    L.add(fp(ids::compRel, U("Comp relâche"), skewed(10, 1000, 150), 120, ms));
    L.add(fp(ids::compGain, "Comp gain", NR(0, 24, 0.1f), 0, dbs));
    L.add(fp(ids::echoMix, U("Écho niveau"), NR(0, 1, 0.001f), 0, pct));
    L.add(fp(ids::echoFb, U("Écho répétitions"), NR(0, 0.9f, 0.001f), 0.3f, pct));
    L.add(std::make_unique<APC>(juce::ParameterID { ids::echoDiv, 1 }, U("Écho temps"),
        juce::StringArray::fromTokens(U("1/16|1/8|1/8 pointée|1/4|1/4 pointée|1/2|1/4 triolet|1/8 triolet"), "|", ""), 2));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::echoPP, 1 }, U("Écho ping-pong"), true));
    L.add(fp(ids::revMix, "Reverb niveau", NR(0, 1, 0.001f), 0, pct));
    L.add(fp(ids::revSize, "Reverb taille", NR(0, 1, 0.001f), 0.45f, pct));
    L.add(fp(ids::revDamp, "Reverb amorti", NR(0, 1, 0.001f), 0.5f, pct));
    L.add(fp(ids::revPre, U("Reverb pré-délai"), NR(0, 200, 0.1f), 25, ms));
    L.add(fp(ids::revWidth, "Reverb largeur", NR(0, 1, 0.001f), 1, pct));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::limiter, 1 }, "Limiteur", true));
    L.add(fp(ids::output, "Sortie", NR(-24, 12, 0.1f), 0, dbs));
    L.add(fp(ids::mix, "Mix (dry/wet)", NR(0, 1, 0.001f), 1, pct));

    // --- since 1.4.0: voice smoothing and section power switches (added last: older projects
    //     and presets keep their parameters and sound exactly the same)
    L.add(fp(ids::smoothAmt, "Lissage", NR(0, 1, 0.001f), 0, pct));
    L.add(fp(ids::smoothFin, "Lissage finesse", NR(0, 1, 0.001f), 0.5f, pct));
    L.add(fp(ids::leveler, "Niveleur", NR(0, 1, 0.001f), 0, pct));
    L.add(fp(ids::velvet, "Velours", NR(0, 1, 0.001f), 0, pct));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::smoothOn, 1 }, "Lissage actif", true));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::leadOn, 1 }, "Voix lead active", true));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::dblOn, 1 }, "Doublage actif", true));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::harmOn, 1 }, U("Chœur actif"), true));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::eqOn, 1 }, U("Égaliseur actif"), true));
    L.add(std::make_unique<APB>(juce::ParameterID { ids::spaceOn, 1 }, "Espace actif", true));
    return L;
}

KoraVoxProcessor::KoraVoxProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "KoraVox", createLayout()) {
    for (int v = 0; v < kNumVoices; ++v) {
        vp[(size_t) v] = { P(ids::voice(v, "on").toRawUTF8()), P(ids::voice(v, "iv").toRawUTF8()),
                           P(ids::voice(v, "lvl").toRawUTF8()), P(ids::voice(v, "pan").toRawUTF8()),
                           P(ids::voice(v, "fmt").toRawUTF8()), P(ids::voice(v, "det").toRawUTF8()),
                           P(ids::voice(v, "dly").toRawUTF8()) };
    }
    setLatencySamples(0);
}

bool KoraVoxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    auto in = layouts.getMainInputChannelSet();
    auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return true;
}

void KoraVoxProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine.prepare(sampleRate, juce::jmax(64, samplesPerBlock));
    int lat = engine.getLatencySamples();
    if (lat != lastLatency) { setLatencySamples(lat); lastLatency = lat; }
    held.fill(false);
}

void KoraVoxProcessor::readParams(EngineParams& p) {
    auto f = [this](const char* id) { return P(id)->load(); };
    auto i = [this](const char* id) { return (int) std::lround(P(id)->load()); };
    auto b = [this](const char* id) { return P(id)->load() > 0.5f; };
    p.key = i(ids::key);
    p.scale = (Scale) i(ids::scale);
    p.mode = (HarmonyMode) i(ids::mode);
    p.chordRoot = i(ids::chordRoot);
    p.chord = (ChordType) i(ids::chordType);
    p.leadLevelDb = f(ids::leadLevel);
    p.leadMute = b(ids::leadMute) || p.leadLevelDb <= -59.9f;
    p.correction = f(ids::correction);
    p.retuneMs = f(ids::retune);
    p.leadPitch = f(ids::leadPitch);
    p.leadFormant = f(ids::leadFormant);
    p.tuneHumanize = f(ids::tuneHuman);
    p.flexTune = f(ids::flexTune);
    p.vibrato = f(ids::tuneVib);
    p.doubleLevelDb = f(ids::dblLevel);
    p.doubleWidth = f(ids::dblWidth);
    p.doubleTightness = f(ids::dblTight);
    p.doubleDetune = f(ids::dblDetune);
    p.harmonyLevelDb = f(ids::harmLevel);
    p.glideMs = f(ids::glide);
    p.harmonySnap = f(ids::snap);
    p.humanize = f(ids::humanize);
    p.sibilanceGate = f(ids::sibGate);
    for (int v = 0; v < kNumVoices; ++v) {
        auto& s = vp[(size_t) v];
        auto& d = p.voices[(size_t) v];
        d.on = s.on->load() > 0.5f;
        d.interval = (int) std::lround(s.iv->load());
        d.levelDb = s.lvl->load();
        d.pan = s.pan->load();
        d.formant = s.fmt->load();
        d.detuneCents = s.det->load();
        d.delayMs = s.dly->load();
    }
    p.inputDb = f(ids::inGain);
    p.hpfHz = f(ids::hpf);
    p.lowDb = f(ids::eqLow); p.mudDb = f(ids::eqMud); p.presenceDb = f(ids::eqPres); p.airDb = f(ids::eqAir);
    p.deEss = f(ids::deEss);
    p.compOn = b(ids::compOn);
    p.compThreshDb = f(ids::compThr); p.compRatio = f(ids::compRatio);
    p.compAttackMs = f(ids::compAtk); p.compReleaseMs = f(ids::compRel); p.compMakeupDb = f(ids::compGain);
    p.echoMix = f(ids::echoMix); p.echoFeedback = f(ids::echoFb); p.echoDivision = i(ids::echoDiv); p.echoPingPong = b(ids::echoPP);
    p.reverbMix = f(ids::revMix); p.reverbSize = f(ids::revSize); p.reverbDamp = f(ids::revDamp);
    p.reverbPreMs = f(ids::revPre); p.reverbWidth = f(ids::revWidth);
    p.limiterOn = b(ids::limiter);
    p.outputDb = f(ids::output);
    p.mix = f(ids::mix);

    // since 1.4.0
    p.smoothAmount = f(ids::smoothAmt);
    p.smoothFinesse = f(ids::smoothFin);
    p.leveler = f(ids::leveler);
    p.velvet = f(ids::velvet);
    p.smoothOn = b(ids::smoothOn);
    p.eqOn = b(ids::eqOn);
    p.spaceOn = b(ids::spaceOn);
    // A section switched off sounds as if it were not there; its settings are kept for when it
    // is switched on again (every change below is smoothed by the engine).
    if (! b(ids::leadOn)) {                 // the voice as sung: no correction, no shift, unity level
        p.correction = 0.0f;
        p.leadPitch = 0.0f;
        p.leadFormant = 0.0f;
        p.leadLevelDb = 0.0f;
        p.leadMute = b(ids::leadMute);
    }
    if (! b(ids::dblOn)) p.doubleLevelDb = -60.0f;
    if (! b(ids::harmOn)) for (auto& v : p.voices) v.on = false;
}

void KoraVoxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = juce::jmax(1, getTotalNumInputChannels());
    const int numOut = juce::jmax(1, getTotalNumOutputChannels());
    if (n == 0 || buffer.getNumChannels() == 0) return;

    for (const auto meta : midi) {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) held[(size_t) m.getNoteNumber()] = true;
        else if (m.isNoteOff()) held[(size_t) m.getNoteNumber()] = false;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) held.fill(false);
    }
    int notes[kNumVoices]; int numNotes = 0;
    for (int k = 0; k < 128 && numNotes < kNumVoices; ++k) if (held[(size_t) k]) notes[numNotes++] = k;
    heldNoteCount.store(numNotes);

    EngineParams p;
    readParams(p);
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm()) p.bpm = *bpm;

    const float* ins[2] = { buffer.getReadPointer(0), buffer.getReadPointer(juce::jmin(1, buffer.getNumChannels() - 1)) };
    float* outs[2] = { buffer.getWritePointer(0), buffer.getWritePointer(juce::jmin(1, buffer.getNumChannels() - 1)) };
    engine.process(ins, juce::jmin(numIn, buffer.getNumChannels()), outs, juce::jmin(numOut, buffer.getNumChannels()), n, p,
                   notes, numNotes);
}

// ---------------------------------------------------------------- presets / state
int KoraVoxProcessor::getNumPrograms() { return (int) factoryPresets().size(); }
const juce::String KoraVoxProcessor::getProgramName(int index) {
    auto& fp = factoryPresets();
    if (index < 0 || index >= (int) fp.size()) return {};
    return juce::String::fromUTF8(fp[(size_t) index].category) + " - " + juce::String::fromUTF8(fp[(size_t) index].name);
}
void KoraVoxProcessor::setCurrentProgram(int index) {
    if (index < 0 || index >= getNumPrograms()) return;
    currentProgram = index;
    applyFactoryPreset(index);
}

void KoraVoxProcessor::resetToDefaults() {
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(param))
            rp->setValueNotifyingHost(rp->getDefaultValue());
}

void KoraVoxProcessor::applyFactoryPreset(int index) {
    auto& list = factoryPresets();
    if (index < 0 || index >= (int) list.size()) return;
    resetToDefaults();
    for (auto& kv : list[(size_t) index].values)
        if (auto* rp = apvts.getParameter(kv.first))
            rp->setValueNotifyingHost(rp->convertTo0to1(kv.second));
    currentProgram = index;
    currentPresetName = juce::String::fromUTF8(list[(size_t) index].name);
}

juce::File KoraVoxProcessor::userPresetFolder() {
    auto dir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("KoraVox").getChildFile("Presets");
    dir.createDirectory();
    return dir;
}

bool KoraVoxProcessor::saveUserPreset(const juce::File& file, const juce::String& name) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (!xml) return false;
    xml->setAttribute("presetName", name);
    currentPresetName = name;
    return xml->writeTo(file);
}

bool KoraVoxProcessor::loadUserPreset(const juce::File& file) {
    auto xml = juce::XmlDocument::parse(file);
    if (!xml || !xml->hasTagName(apvts.state.getType())) return false;
    apvts.replaceState(juce::ValueTree::fromXml(*xml));
    currentPresetName = xml->getStringAttribute("presetName", file.getFileNameWithoutExtension());
    return true;
}

juce::File KoraVoxProcessor::defaultLayoutFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("KoraVox").getChildFile("layout.txt");
}

void KoraVoxProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("presetName", currentPresetName);
    xml->setAttribute("version", KORAVOX_VERSION);
    if (uiLayout.isNotEmpty()) xml->setAttribute("uiLayout", uiLayout);
    copyXmlToBinary(*xml, destData);
}

void KoraVoxProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(apvts.state.getType())) {
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
        currentPresetName = xml->getStringAttribute("presetName", juce::String::fromUTF8("Défaut"));
        const auto layout = xml->getStringAttribute("uiLayout");
        if (layout.isNotEmpty()) {
            // the host may call this on any thread: the editor picks the layout up on its timer
            juce::MessageManager::callAsync([safe = juce::WeakReference<KoraVoxProcessor>(this), layout] {
                if (auto* self = safe.get()) { self->uiLayout = layout; ++self->uiLayoutSerial; }
            });
        }
    }
}

juce::AudioProcessorEditor* KoraVoxProcessor::createEditor() { return new KoraVoxEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    dm::keepModuleLoaded();         // see HostSafe.h
    return new KoraVoxProcessor();
}
