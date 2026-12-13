// Diagnostic Musique EQ — opens the editor in-process with a few bands and music-like noise flowing,
// and writes a picture of the window (EQ_SNAPSHOT=/path/file.png) for visual checks.
#include "../src/plugin/PluginProcessor.h"
#include "../src/plugin/PluginEditor.h"
#include <random>
#if JUCE_LINUX
 #include <dlfcn.h>
static int ignoreXError(void*, void*) { return 0; }
#endif

int main() {
    juce::ScopedJuceInitialiser_GUI gui;
#if JUCE_LINUX
    if (auto* lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_GLOBAL))
        if (auto* set = (void* (*)(int (*)(void*, void*))) dlsym(lib, "XSetErrorHandler")) set(ignoreXError);
#endif
    EqProcessor proc;
    auto set = [&](int b, const char* w, float v) {
        auto* p = proc.apvts.getParameter(EqProcessor::pid(b, w)); p->setValueNotifyingHost(p->convertTo0to1(v)); };
    set(0, "on", 1); set(0, "freq", 40);
    set(1, "on", 1); set(1, "gain", 2.5f); set(1, "freq", 120);
    set(2, "on", 1); set(2, "freq", 320); set(2, "gain", -4.0f); set(2, "q", 2.5f);
    set(4, "on", 1); set(4, "freq", 3200); set(4, "gain", 3.0f); set(4, "dyn", -6.0f); set(4, "thr", -40.0f);
    set(5, "on", 1); set(5, "freq", 6500); set(5, "gain", -3.0f); set(5, "q", 4.0f); set(5, "place", 2);
    set(6, "on", 1); set(6, "freq", 11000); set(6, "gain", 2.0f);
    proc.selectedBand = 4;
    proc.prepareToPlay(48000, 512);

    auto editor = std::unique_ptr<juce::AudioProcessorEditor>(proc.createEditor());
    juce::DocumentWindow w("EQ", juce::Colours::black, 0);
    w.setContentNonOwned(editor.get(), true);
    w.setVisible(true);

    std::mt19937 rng(5); std::normal_distribution<float> nd(0, 1);
    juce::AudioBuffer<float> buf(2, 512); juce::MidiBuffer midi;
    float b0 = 0, b1 = 0, b2 = 0;
    for (int k = 0; k < 120; ++k) {          // ~1.3 s of pink-ish noise with a tone, analyser fills
        for (int i = 0; i < 512; ++i) {
            const float wn = nd(rng) * 0.08f;
            b0 = 0.99765f * b0 + wn * 0.0990460f; b1 = 0.96300f * b1 + wn * 0.2965164f; b2 = 0.57000f * b2 + wn * 1.0526913f;
            const float v = b0 + b1 + b2 + wn * 0.1848f + 0.05f * std::sin(0.13f * (float) (k * 512 + i));
            buf.setSample(0, i, v); buf.setSample(1, i, v * 0.9f);
        }
        proc.processBlock(buf, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil(300);
    int rc = 0;
    if (auto* snap = std::getenv("EQ_SNAPSHOT")) {
        auto img = editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f);
        juce::File f(juce::String::fromUTF8(snap)); f.deleteFile();
        juce::FileOutputStream os(f); juce::PNGImageFormat png;
        rc = os.openedOk() && png.writeImageToStream(img, os) ? 0 : 1;
        std::printf("snapshot %s\n", rc == 0 ? "written" : "FAILED");
    }
    w.setVisible(false); w.clearContentComponent(); editor.reset();
    return rc;
}
