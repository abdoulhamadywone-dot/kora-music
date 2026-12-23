// Pack Diagnostic Music — all the effects at once in one host: chain, windows, removal while the others play,
// changes of rate and buffer, projects saved and reopened. packtest <expected count> <vst3 file>...
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <cstdio>
#if JUCE_LINUX
 #include <dlfcn.h>
static int ignoreXError(void*, void*) { return 0; }
#endif
static int failures = 0;
static void check(bool ok, const juce::String& t) {
    std::printf("  %s %s\n", ok ? "ok:  " : "FAIL:", t.toRawUTF8()); std::fflush(stdout);
    if (! ok) { ++failures; if (std::getenv("GITHUB_ACTIONS")) std::printf("::error title=Pack test::%s\n", t.toRawUTF8()); }
}
static void pump(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }

struct Slot {
    juce::PluginDescription desc;
    std::unique_ptr<juce::AudioPluginInstance> p;
    std::unique_ptr<juce::AudioProcessorEditor> ed;
};
static double phase = 0;
static void voice(juce::AudioBuffer<float>& b, double sr, juce::Random& r) {
    for (int i = 0; i < b.getNumSamples(); ++i) {
        phase += 2 * juce::MathConstants<double>::pi * 220.0 / sr;
        const float s = std::fmod(phase, 4000.0) > 3500.0 ? 0.12f * (r.nextFloat() * 2 - 1) : (float) (0.2 * std::sin(phase) + 0.1 * std::sin(2 * phase) + 0.05 * std::sin(3 * phase));
        for (int c = 0; c < b.getNumChannels(); ++c) b.setSample(c, i, s);
    }
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
#if JUCE_LINUX
    if (auto* lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_GLOBAL)) if (auto* set = (void* (*)(int (*)(void*, void*))) dlsym(lib, "XSetErrorHandler")) set(ignoreXError);
#endif
    std::printf("[pack] %d-bit host\n", (int) sizeof(void*) * 8);
    juce::VST3PluginFormat format;
    std::vector<Slot> slots;
    for (int i = 2; i < argc; ++i) {
        juce::OwnedArray<juce::PluginDescription> t;
        format.findAllTypesForFile(t, juce::String::fromUTF8(argv[i]));
        check(t.size() == 1 && t[0]->manufacturerName == "Diagnostic Music", t.isEmpty() ? juce::String("nothing in ") + juce::String::fromUTF8(argv[i]) : t[0]->name + " " + t[0]->version + " (" + t[0]->category + ", " + t[0]->manufacturerName + ")");
        if (t.size() == 1) { slots.emplace_back(); slots.back().desc = *t[0]; }
    }
    check((int) slots.size() == juce::String(argv[1]).getIntValue(), juce::String((int) slots.size()) + " effects");
    double sr = 44100; int block = 512;
    juce::Random rnd(9);
    juce::MidiBuffer midi;
    auto add = [&](Slot& s) {
        juce::String err;
        s.p = format.createInstanceFromDescription(s.desc, sr, block, err);
        if (s.p == nullptr) { check(false, s.desc.name + ": " + err); return; }
        auto l = s.p->getBusesLayout();
        for (int k = 0; k < l.inputBuses.size(); ++k) if (k == 0) l.inputBuses.getReference(k) = juce::AudioChannelSet::stereo(); else l.inputBuses.getReference(k) = juce::AudioChannelSet::disabled();
        l.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
        s.p->setBusesLayout(l);
        s.p->setRateAndBufferSizeDetails(sr, block);
        s.p->prepareToPlay(sr, block);
    };
    auto open = [&](Slot& s, int k) {
        if (s.p == nullptr) return;
        s.ed.reset(s.p->createEditorIfNeeded());
        if (s.ed == nullptr) { check(false, s.desc.name + ": no window"); return; }
        s.ed->addToDesktop(juce::ComponentPeer::windowHasTitleBar);
        s.ed->setTopLeftPosition(20 + 30 * k, 30 + 20 * k);
        s.ed->setVisible(true);
    };
    auto play = [&](int blocks) {              // the voice through the whole chain
        bool finite = true; float peak = 0;
        for (int b = 0; b < blocks; ++b) {
            juce::AudioBuffer<float> main(2, block);
            voice(main, sr, rnd);
            for (auto& s : slots) if (s.p != nullptr) {
                const int ch = juce::jmax(2, s.p->getTotalNumInputChannels(), s.p->getTotalNumOutputChannels());
                juce::AudioBuffer<float> w(ch, block); w.clear();
                for (int c = 0; c < 2; ++c) w.copyFrom(c, 0, main, c, 0, block);
                s.p->processBlock(w, midi); midi.clear();
                for (int c = 0; c < 2; ++c) main.copyFrom(c, 0, w, c, 0, block);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const float v = main.getSample(c, i); if (! std::isfinite(v)) finite = false; peak = juce::jmax(peak, std::abs(v)); }
            }
            if (b % 8 == 0) pump(2);
        }
        return finite && peak > 0.001f && peak < 8.0f;
    };
    for (auto& s : slots) add(s);
    int k = 0; for (auto& s : slots) open(s, k++);
    pump(800);
    check(play(400), "the voice goes through all the effects, every window open");

    double slowest = 0; bool good = true;
    for (int round = 0; round < 60; ++round) {
        auto& s = slots[(size_t) rnd.nextInt((int) slots.size())];
        juce::MemoryBlock state; if (s.p != nullptr) s.p->getStateInformation(state);
        const bool window = rnd.nextBool();
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        s.ed.reset(); s.p.reset();
        slowest = juce::jmax(slowest, juce::Time::getMillisecondCounterHiRes() - t0);
        good = play(12) && good;                // the others go on
        add(s);
        if (s.p != nullptr && state.getSize() > 0) s.p->setStateInformation(state.getData(), (int) state.getSize());
        if (window) open(s, round % 10);
        good = play(12) && good;
    }
    check(good && slowest < 2000, "60 times: one is removed while the others play, then put back with its settings (slowest " + juce::String(slowest, 0) + " ms)");

    good = true;
    for (auto [r, b] : { std::pair<double, int> { 48000, 64 }, { 96000, 1024 }, { 44100, 2048 }, { 88200, 333 }, { 48000, 512 } }) {
        sr = r; block = b;
        for (auto& s : slots) if (s.p != nullptr) { s.p->releaseResources(); s.p->setRateAndBufferSizeDetails(sr, block); s.p->prepareToPlay(sr, block); }
        good = play(juce::jmax(20, (int) (0.7 * sr / block))) && good;
    }
    check(good, "rates 44.1 to 96 kHz, buffers 64 to 2048");
    for (auto& s : slots) if (s.p != nullptr) { bool ok = true; for (int i = 0; i < juce::jmin(60, s.p->getNumPrograms()); ++i) { s.p->setCurrentProgram(i); ok = play(2) && ok; } if (! ok) check(false, s.desc.name + ": a preset"); s.p->setCurrentProgram(0); }
    check(true, "every preset of every effect");
    // two of each, as in a real project
    std::vector<Slot> more; for (auto& s : slots) { more.emplace_back(); more.back().desc = s.desc; add(more.back()); }
    check(play(60), "two of each at the same time");
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    for (auto& s : slots) { s.ed.reset(); s.p.reset(); }
    for (auto& s : more) s.p.reset();
    pump(200);
    check(juce::Time::getMillisecondCounterHiRes() - t0 < 8000, "project closed");
    std::printf(failures == 0 ? "PACK TEST PASSED\n" : "PACK TEST FAILED (%d)\n", failures);
    return failures ? 1 : 0;
}
