// Koddé e Kossam — plug-in processor
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"
#include "HostSafe.h"

using namespace kossam;
using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;
using API = juce::AudioParameterInt;
using NR = juce::NormalisableRange<float>;

#ifndef KOSSAM_VERSION
#define KOSSAM_VERSION "0.0.0"
#endif

static juce::String U(const char* s) { return juce::String::fromUTF8(s); }

juce::StringArray keyNames() {
    juce::StringArray s;
    s.add(U("Auto (détectée)"));
    for (int i = 0; i < 12; ++i) s.add(juce::String(koravox::noteNameFr(i)) + " (" + koravox::noteNameEn(i) + ")");
    return s;
}

juce::String noteLabel(float midi) {
    if (midi <= 0.0f) return U("—");
    const int n = (int) std::lround(midi);
    return juce::String(koravox::noteNameFr(((n % 12) + 12) % 12)) + juce::String(n / 12 - 1);
}

static juce::StringArray scaleNames() {
    return { U("Majeure"), U("Mineure naturelle"), U("Mineure harmonique"), U("Mineure mélodique"), U("Dorien"),
             U("Phrygien"), U("Lydien"), U("Mixolydien"), U("Locrien"), U("Pentatonique majeure"),
             U("Pentatonique mineure"), U("Blues"), U("Chromatique") };
}
static juce::StringArray targetNames() {
    juce::StringArray s;
    for (int i = 0; i < (int) ModTarget::Count; ++i) s.add(U(modTargetName((ModTarget) i)));
    return s;
}
static juce::StringArray chordNames() {
    juce::StringArray s;
    for (int i = 0; i < (int) ChoirChord::Count; ++i) s.add(U(choirChordName((ChoirChord) i)));
    return s;
}

juce::AudioProcessorValueTreeState::ParameterLayout KossamProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [](float v, int) { return juce::String(juce::roundToInt(v * 100)) + " %"; };
    auto db = [](float v, int) { return v <= -59.9f ? juce::String(U("Coupé")) : (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; };
    auto st = [](float v, int) { return (v > 0 ? "+" : "") + juce::String(v, 2) + " dt"; };
    auto bip = [](float v, int) { return (v > 0 ? "+" : "") + juce::String(juce::roundToInt(v * 100)) + " %"; };
    auto ms = [](float v, int) { return juce::String(juce::roundToInt(v)) + " ms"; };

    // ---- bender
    l.add(std::make_unique<APF>(juce::ParameterID { ids::pitch, 1 }, "Hauteur", NR(-12.0f, 12.0f, 0.01f), 0.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(st)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::formant, 1 }, "Formant", NR(-12.0f, 12.0f, 0.01f), 0.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(st)));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::link, 1 }, U("Lier hauteur et formant"), false));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::fine, 1 }, U("Fin (cents)"), false));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::flatten, 1 }, "Flatten", false));
    l.add(std::make_unique<API>(juce::ParameterID { ids::flatNote, 1 }, "Note Flatten", 36, 83, 50,
                                juce::AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return noteLabel((float) v); })));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::mix, 1 }, "Mix", NR(0.0f, 1.0f, 0.01f), 1.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::voiceOn, 1 }, U("Voix transformée"), true));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::voiceLvl, 1 }, "Niveau voix", NR(-60.0f, 6.0f, 0.1f, 2.5f), 0.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(db)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::outLvl, 1 }, "Sortie", NR(-24.0f, 12.0f, 0.1f), 0.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(db)));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::limiter, 1 }, "Limiteur", true));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::tune, 1 }, "Autotune", false));
    l.add(std::make_unique<APC>(juce::ParameterID { ids::key, 1 }, U("Tonalité"), keyNames(), 0));
    l.add(std::make_unique<APC>(juce::ParameterID { ids::scale, 1 }, "Gamme", scaleNames(), 0));

    // ---- modulators
    juce::StringArray shapes { U("Sinus"), U("Triangle"), U("Carré"), U("Rampe montante"), U("Rampe descendante"),
                               U("Aléatoire"), U("Séquence (16 pas)") };
    juce::StringArray divs;
    for (auto& d : divisions()) divs.add(U(d.name));
    for (const char* m : { "m1", "m2" }) {
        const juce::String M = juce::String(m).toUpperCase() + " ";
        l.add(std::make_unique<APB>(juce::ParameterID { ids::mod(m, "on"), 1 }, M + "actif", false));
        l.add(std::make_unique<APC>(juce::ParameterID { ids::mod(m, "shape"), 1 }, M + "forme", shapes, 0));
        l.add(std::make_unique<APF>(juce::ParameterID { ids::mod(m, "rate"), 1 }, M + "vitesse", NR(0.05f, 20.0f, 0.01f, 0.35f), 2.0f,
                                    juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, v < 1 ? 2 : 1) + " Hz"; })));
        l.add(std::make_unique<APB>(juce::ParameterID { ids::mod(m, "sync"), 1 }, M + "sur le tempo", true));
        l.add(std::make_unique<APC>(juce::ParameterID { ids::mod(m, "div"), 1 }, M + "valeur", divs, 4));
        l.add(std::make_unique<APF>(juce::ParameterID { ids::mod(m, "phase"), 1 }, M + "phase", NR(0.0f, 1.0f, 0.01f), 0.0f,
                                    juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v * 360)) + juce::String::fromUTF8("°"); })));
        l.add(std::make_unique<APF>(juce::ParameterID { ids::mod(m, "smooth"), 1 }, M + "lissage", NR(0.0f, 1.0f, 0.01f), 0.0f,
                                    juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
        l.add(std::make_unique<APF>(juce::ParameterID { ids::mod(m, "warp"), 1 }, M + U("déformation"), NR(-1.0f, 1.0f, 0.01f), 0.0f,
                                    juce::AudioParameterFloatAttributes().withStringFromValueFunction(bip)));
        l.add(std::make_unique<API>(juce::ParameterID { ids::mod(m, "steps"), 1 }, M + "pas", 1, 16, 8));
        for (int i = 0; i < 16; ++i) {
            // default pattern: a little melody, so a new sequence already does something
            static const float def[16] = { 0, 0.25f, 0.5833f, 0.25f, 0, -0.4167f, 0, 0.25f, 0, 0.25f, 0.5833f, 1.0f, 0.5833f, 0.25f, 0, -0.4167f };
            l.add(std::make_unique<APF>(juce::ParameterID { ids::step(m, i), 1 }, M + "pas " + juce::String(i + 1), NR(-1.0f, 1.0f, 0.0001f), def[i]));
        }
        l.add(std::make_unique<APC>(juce::ParameterID { ids::mod(m, "target"), 1 }, M + "cible", targetNames(), 1));
        l.add(std::make_unique<APF>(juce::ParameterID { ids::mod(m, "depth"), 1 }, M + "profondeur", NR(-1.0f, 1.0f, 0.001f), 0.25f,
                                    juce::AudioParameterFloatAttributes().withStringFromValueFunction(bip)));
    }
    l.add(std::make_unique<APB>(juce::ParameterID { ids::mod("am", "on"), 1 }, "AM actif", false));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::mod("am", "atk"), 1 }, "AM attaque", NR(0.5f, 200.0f, 0.1f, 0.4f), 10.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(ms)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::mod("am", "rel"), 1 }, U("AM relâche"), NR(5.0f, 1000.0f, 1.0f, 0.4f), 120.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(ms)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::mod("am", "sens"), 1 }, U("AM sensibilité"), NR(-24.0f, 24.0f, 0.1f), 6.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(db)));
    l.add(std::make_unique<APC>(juce::ParameterID { ids::mod("am", "target"), 1 }, "AM cible", targetNames(), 2));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::mod("am", "depth"), 1 }, "AM profondeur", NR(-1.0f, 1.0f, 0.001f), 0.3f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(bip)));
    l.add(std::make_unique<APB>(juce::ParameterID { ids::mod("pt", "on"), 1 }, "PT actif", false));
    l.add(std::make_unique<API>(juce::ParameterID { ids::mod("pt", "centre"), 1 }, "PT note centrale", 36, 84, 57,
                                juce::AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return noteLabel((float) v); })));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::mod("pt", "range"), 1 }, "PT plage", NR(1.0f, 24.0f, 0.5f), 12.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 1) + " dt"; })));
    l.add(std::make_unique<APC>(juce::ParameterID { ids::mod("pt", "target"), 1 }, "PT cible", targetNames(), 2));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::mod("pt", "depth"), 1 }, "PT profondeur", NR(-1.0f, 1.0f, 0.001f), 0.3f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(bip)));

    // ---- vocoder
    l.add(std::make_unique<APB>(juce::ParameterID { ids::voc("on"), 1 }, "Vocodeur actif", false));
    l.add(std::make_unique<APC>(juce::ParameterID { ids::voc("type"), 1 }, "Vocodeur type",
                                juce::StringArray { U("Talkbox (California Love)"), U("Vocodeur 28 bandes") }, 0));
    l.add(std::make_unique<APC>(juce::ParameterID { ids::voc("source"), 1 }, "Vocodeur notes",
                                juce::StringArray { U("Clavier MIDI"), U("Suit la voix"), U("Accord sur la voix") }, 1));
    l.add(std::make_unique<APC>(juce::ParameterID { ids::voc("chord"), 1 }, "Vocodeur accord", chordNames(), 3));
    l.add(std::make_unique<API>(juce::ParameterID { ids::voc("oct"), 1 }, "Vocodeur octave", -2, 1, 0));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::voc("timbre"), 1 }, "Vocodeur timbre", NR(0.0f, 1.0f, 0.01f), 0.25f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::voc("detune"), 1 }, U("Vocodeur désaccord"), NR(0.0f, 50.0f, 0.1f), 8.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return juce::String(v, 1) + " ct"; })));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::voc("glide"), 1 }, "Vocodeur glisse", NR(0.0f, 400.0f, 1.0f, 0.5f), 40.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(ms)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::voc("sib"), 1 }, "Vocodeur consonnes", NR(0.0f, 1.0f, 0.01f), 0.6f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::voc("lvl"), 1 }, "Vocodeur niveau", NR(-60.0f, 6.0f, 0.1f, 2.5f), 0.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(db)));

    // ---- crowd
    l.add(std::make_unique<APB>(juce::ParameterID { ids::choir("on"), 1 }, "Foule active", false));
    l.add(std::make_unique<API>(juce::ParameterID { ids::choir("singers"), 1 }, "Foule chanteurs", 2, 32, 16));
    l.add(std::make_unique<APC>(juce::ParameterID { ids::choir("chord"), 1 }, "Foule accord", chordNames(), 0));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::choir("width"), 1 }, "Foule largeur", NR(0.0f, 1.0f, 0.01f), 0.8f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::choir("human"), 1 }, "Foule humain", NR(0.0f, 1.0f, 0.01f), 0.5f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::choir("variety"), 1 }, "Foule timbres", NR(0.0f, 1.0f, 0.01f), 0.6f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::choir("dist"), 1 }, "Foule distance", NR(0.0f, 1.0f, 0.01f), 0.35f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(pct)));
    l.add(std::make_unique<APF>(juce::ParameterID { ids::choir("lvl"), 1 }, "Foule niveau", NR(-60.0f, 6.0f, 0.1f, 2.5f), 0.0f,
                                juce::AudioParameterFloatAttributes().withStringFromValueFunction(db)));
    return l;
}

KossamProcessor::KossamProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "KoddeEKossam", createLayout()) {
    setLatencySamples(0);
}

bool KossamProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    auto in = layouts.getMainInputChannelSet();
    auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return true;
}

void KossamProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    // a host that sends nonsense is not followed into it
    if (!(sampleRate >= 8000.0 && sampleRate <= 768000.0)) sampleRate = 44100.0;
    engine.prepare(sampleRate, juce::jlimit(64, 65536, samplesPerBlock));
    const int lat = engine.getLatencySamples();
    if (lat != lastLatency) { setLatencySamples(lat); lastLatency = lat; }
    held.fill(false);
    prepared = true;
}

void KossamProcessor::readLfo(const char* m, LfoParams& l) {
    l.on = P(ids::mod(m, "on"))->load() > 0.5f;
    l.shape = (ModShape) juce::jlimit(0, (int) ModShape::Count - 1, (int) std::lround(P(ids::mod(m, "shape"))->load()));
    l.rateHz = P(ids::mod(m, "rate"))->load();
    l.sync = P(ids::mod(m, "sync"))->load() > 0.5f;
    l.division = (int) std::lround(P(ids::mod(m, "div"))->load());
    l.phase = P(ids::mod(m, "phase"))->load();
    l.smooth = P(ids::mod(m, "smooth"))->load();
    l.warp = P(ids::mod(m, "warp"))->load();
    l.steps = (int) std::lround(P(ids::mod(m, "steps"))->load());
    for (int i = 0; i < 16; ++i) l.seq[(size_t) i] = P(ids::step(m, i))->load();
    l.target = (ModTarget) juce::jlimit(0, (int) ModTarget::Count - 1, (int) std::lround(P(ids::mod(m, "target"))->load()));
    l.depth = P(ids::mod(m, "depth"))->load();
}

void KossamProcessor::readParams(EngineParams& p) {
    auto f = [this](const juce::String& id) { return P(id)->load(); };
    auto i = [this](const juce::String& id) { return (int) std::lround(P(id)->load()); };
    auto b = [this](const juce::String& id) { return P(id)->load() > 0.5f; };
    const bool fine = b(ids::fine);
    // without "Fin", the knobs work in whole semitones (like a keyboard)
    p.pitch = fine ? f(ids::pitch) : std::round(f(ids::pitch));
    p.formant = fine ? f(ids::formant) : std::round(f(ids::formant));
    p.flatten = b(ids::flatten);
    p.flattenNote = (float) i(ids::flatNote);
    p.mix = f(ids::mix);
    p.voiceOn = b(ids::voiceOn) && f(ids::voiceLvl) > -59.9f;
    p.voiceDb = f(ids::voiceLvl);
    p.outDb = f(ids::outLvl);
    p.limiter = b(ids::limiter);
    p.key = i(ids::key) - 1;              // -1: detected from the voice
    p.scale = i(ids::scale);
    p.correct = b(ids::tune);
    readLfo("m1", p.m1);
    readLfo("m2", p.m2);
    p.am.on = b(ids::mod("am", "on"));
    p.am.attackMs = f(ids::mod("am", "atk"));
    p.am.releaseMs = f(ids::mod("am", "rel"));
    p.am.sensitivity = f(ids::mod("am", "sens"));
    p.am.target = (ModTarget) juce::jlimit(0, (int) ModTarget::Count - 1, i(ids::mod("am", "target")));
    p.am.depth = f(ids::mod("am", "depth"));
    p.pt.on = b(ids::mod("pt", "on"));
    p.pt.centre = (float) i(ids::mod("pt", "centre"));
    p.pt.range = f(ids::mod("pt", "range"));
    p.pt.target = (ModTarget) juce::jlimit(0, (int) ModTarget::Count - 1, i(ids::mod("pt", "target")));
    p.pt.depth = f(ids::mod("pt", "depth"));
    p.vocOn = b(ids::voc("on"));
    p.vocType = (VocType) juce::jlimit(0, 1, i(ids::voc("type")));
    p.vocSource = (VocSource) juce::jlimit(0, 2, i(ids::voc("source")));
    p.vocChord = (ChoirChord) juce::jlimit(0, (int) ChoirChord::Count - 1, i(ids::voc("chord")));
    p.vocOctave = i(ids::voc("oct"));
    p.vocTimbre = f(ids::voc("timbre"));
    p.vocDetune = f(ids::voc("detune"));
    p.vocGlideMs = f(ids::voc("glide"));
    p.vocSibilance = f(ids::voc("sib"));
    p.vocDb = f(ids::voc("lvl"));
    if (p.vocDb <= -59.9f) p.vocOn = false;
    p.choirOn = b(ids::choir("on"));
    p.choirSingers = i(ids::choir("singers"));
    p.choirChord = (ChoirChord) juce::jlimit(0, (int) ChoirChord::Count - 1, i(ids::choir("chord")));
    p.choirWidth = f(ids::choir("width"));
    p.choirHuman = f(ids::choir("human"));
    p.choirVariety = f(ids::choir("variety"));
    p.choirDistance = f(ids::choir("dist"));
    p.choirDb = f(ids::choir("lvl"));
    if (p.choirDb <= -59.9f) p.choirOn = false;
}

void KossamProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() == 0) return;
    if (!prepared) { buffer.clear(); return; }   // a host that plays before preparing gets silence, not a crash
    const int numIn = juce::jmax(1, getTotalNumInputChannels());
    const int numOut = juce::jmax(1, getTotalNumOutputChannels());

    for (const auto meta : midi) {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) held[(size_t) m.getNoteNumber()] = true;
        else if (m.isNoteOff()) held[(size_t) m.getNoteNumber()] = false;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) held.fill(false);
    }
    int notes[CarrierSynth::kVoices];
    int numNotes = 0;
    for (int k = 0; k < 128 && numNotes < CarrierSynth::kVoices; ++k) if (held[(size_t) k]) notes[numNotes++] = k;
    heldNoteCount.store(numNotes);
    for (int k = 0; k < 8; ++k) heldNotes[k].store(k < numNotes ? notes[k] : 0);

    EngineParams p;
    readParams(p);
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition()) {
            if (auto bpm = pos->getBpm()) p.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) p.ppqAtBlock = *ppq;
            else p.ppqAtBlock = freePpq;
            p.playing = pos->getIsPlaying();
        }
    // not playing (or no position): the synced modulators keep running on their own clock
    if (!p.playing) p.ppqAtBlock = freePpq;
    freePpq = p.ppqAtBlock + (double) n / getSampleRate() * (p.bpm > 20.0 ? p.bpm : 120.0) / 60.0;

    const float* ins[2] = { buffer.getReadPointer(0), buffer.getReadPointer(juce::jmin(1, buffer.getNumChannels() - 1)) };
    float* outs[2] = { buffer.getWritePointer(0), buffer.getWritePointer(juce::jmin(1, buffer.getNumChannels() - 1)) };
    engine.process(ins, juce::jmin(numIn, buffer.getNumChannels()), outs, juce::jmin(numOut, buffer.getNumChannels()), n, p,
                   notes, numNotes);
}

// ---------------------------------------------------------------- presets / state
int KossamProcessor::getNumPrograms() { return (int) factoryPresets().size(); }
const juce::String KossamProcessor::getProgramName(int index) {
    auto& fp = factoryPresets();
    if (index < 0 || index >= (int) fp.size()) return {};
    return U(fp[(size_t) index].category) + " - " + U(fp[(size_t) index].name);
}
void KossamProcessor::setCurrentProgram(int index) {
    if (index < 0 || index >= getNumPrograms()) return;
    currentProgram = index;
    applyFactoryPreset(index);
}

void KossamProcessor::resetToDefaults() {
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(param))
            rp->setValueNotifyingHost(rp->getDefaultValue());
}

void KossamProcessor::applyFactoryPreset(int index) {
    auto& list = factoryPresets();
    if (index < 0 || index >= (int) list.size()) return;
    resetToDefaults();
    for (auto& kv : list[(size_t) index].values)
        if (auto* rp = apvts.getParameter(kv.first))
            rp->setValueNotifyingHost(rp->convertTo0to1(kv.second));
    currentProgram = index;
    currentPresetName = U(list[(size_t) index].name);
}

juce::File KossamProcessor::userPresetFolder() {
    auto dir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Kodde e Kossam").getChildFile("Presets");
    dir.createDirectory();
    return dir;
}

bool KossamProcessor::saveUserPreset(const juce::File& file, const juce::String& name) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (!xml) return false;
    xml->setAttribute("presetName", name);
    currentPresetName = name;
    return xml->writeTo(file);
}

bool KossamProcessor::loadUserPreset(const juce::File& file) {
    auto xml = juce::XmlDocument::parse(file);
    if (!xml || !xml->hasTagName(apvts.state.getType())) return false;
    apvts.replaceState(juce::ValueTree::fromXml(*xml));
    currentPresetName = xml->getStringAttribute("presetName", file.getFileNameWithoutExtension());
    return true;
}

juce::File KossamProcessor::defaultLayoutFile() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Diagnostic Music").getChildFile("Kodde e Kossam").getChildFile("layout.txt");
}

void KossamProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("presetName", currentPresetName);
    xml->setAttribute("version", KOSSAM_VERSION);
    if (uiLayout.isNotEmpty()) xml->setAttribute("uiLayout", uiLayout);
    copyXmlToBinary(*xml, destData);
}

void KossamProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(apvts.state.getType())) {
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
        currentPresetName = xml->getStringAttribute("presetName", U("Défaut"));
        const auto layout = xml->getStringAttribute("uiLayout");
        if (layout.isNotEmpty()) {
            juce::MessageManager::callAsync([safe = juce::WeakReference<KossamProcessor>(this), layout] {
                if (auto* self = safe.get()) { self->uiLayout = layout; ++self->uiLayoutSerial; }
            });
        }
    }
}

juce::AudioProcessorEditor* KossamProcessor::createEditor() { return new KossamEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    dm::keepModuleLoaded();         // see HostSafe.h
    return new KossamProcessor();
}
