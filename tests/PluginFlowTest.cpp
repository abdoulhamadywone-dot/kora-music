// Diagnostic Musique Tempo — interface test (developer / CI tool, not shipped).
//
// Opens the real window like a DAW and plays a programmed instrumental (rap, 92 BPM, Ré mineur) through
// the plug-in: the window must show 92 and Ré mineur, "Copier" must put "92" in the clipboard, x2 / ÷2
// must work; then a file (house, 124 BPM, Mi majeur) is opened without playing; "Recommencer" forgets;
// the answer comes back with the project.
//
//   tempo_flowtest [snapshot-folder]
#define main tempo_tests_main
#include "TempoTest.cpp"
#undef main
#include "../src/plugin/PluginEditor.h"
#include <cstdlib>
#if JUCE_LINUX
 #include <dlfcn.h>
#endif

using namespace tui;

#if JUCE_LINUX
static int ignoreXError(void*, void*) { return 0; }
static void installTolerantXErrorHandler() {
    if (auto* lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_GLOBAL))
        if (auto* setHandler = (void* (*)(int (*)(void*, void*))) dlsym(lib, "XSetErrorHandler"))
            setHandler(ignoreXError);
}
#endif

static int uiFailures = 0;
static void check(bool ok, const juce::String& what) {
    std::printf("  %s %s\n", ok ? "ok:  " : "FAIL:", what.toRawUTF8());
    if (!ok) {
        ++uiFailures;
        if (std::getenv("GITHUB_ACTIONS") != nullptr) std::printf("::error title=Interface test::%s\n", what.toRawUTF8());
    }
    std::fflush(stdout);
}
template <typename T>
static void collect(juce::Component& c, std::vector<T*>& out) {
    for (auto* ch : c.getChildren()) { if (auto* t = dynamic_cast<T*>(ch)) out.push_back(t); collect(*ch, out); }
}
static void pump(int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); }

static void snapshot(juce::Component& c, const juce::String& folder, const juce::String& name) {
    if (folder.isEmpty()) return;
    juce::Desktop::getInstance().getMainMouseSource().setScreenPosition({ 1590.0f, 990.0f });
    pump(200);
    std::vector<juce::TooltipWindow*> tips;
    collect(c, tips);
    for (auto* t : tips) t->setVisible(false);
    const float scale = juce::jlimit(0.5f, 4.0f, (float) juce::SystemStats::getEnvironmentVariable("TEMPO_SNAPSHOT_SCALE", "2").getDoubleValue());
    auto img = c.createComponentSnapshot(c.getLocalBounds(), true, scale);
    juce::File f = juce::File(folder).getChildFile(name);
    f.deleteFile();
    juce::FileOutputStream os(f);
    juce::PNGImageFormat png;
    check(os.openedOk() && png.writeImageToStream(img, os), "snapshot " + name);
}

// play a buffer through the plug-in like the host, letting the window and the analysis thread run
static void play(TempoProcessor& p, const std::vector<float>& x, double seconds) {
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    const size_t n = std::min(x.size(), (size_t) (seconds * 48000.0));
    for (size_t pos = 0; pos + 512 <= n; pos += 512) {
        for (int i = 0; i < 512; ++i) { buf.setSample(0, i, x[pos + (size_t) i]); buf.setSample(1, i, x[pos + (size_t) i]); }
        p.processBlock(buf, midi);
        if ((pos / 512) % 8 == 0) pump(1);           // the host plays faster than real time here
    }
    pump(300);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI gui;
#if JUCE_LINUX
    installTolerantXErrorHandler();
#endif
    juce::String folder = argc > 1 ? juce::String(argv[1]) : juce::String();
    if (folder.isNotEmpty()) juce::File(folder).createDirectory();
    const auto defFile = TempoProcessor::defaultLayoutFile();
    const juce::String keepDefault = defFile.existsAsFile() ? defFile.loadFileAsString() : juce::String();
    defFile.deleteFile();

    const Song rap { "rap", 92.0, 2, true, { { 62, 65, 69 }, { 58, 62, 65 }, { 55, 58, 62 }, { 57, 61, 64 } }, 1 };
    const Song house { "house", 124.0, 4, false, { { 64, 68, 71 }, { 57, 61, 64 }, { 59, 63, 66 }, { 64, 68, 71 } }, 2 };
    std::printf("[interface]\n");
    juce::MemoryBlock projectState;
    {
        TempoProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
        auto* te = dynamic_cast<TempoEditor*>(editor.get());
        check(te != nullptr, "the editor is Tempo's own window");
        if (te == nullptr) return 1;
        auto& content = te->getContent();
        juce::DocumentWindow window("Tempo flow test", juce::Colours::black, juce::DocumentWindow::closeButton);
        window.setUsingNativeTitleBar(true);
        window.setContentNonOwned(editor.get(), true);
        window.setVisible(true);
        pump(200);
        check(content.getWidth() == Content::W && content.getHeight() == Content::H, "a small window: 470 x 262");
        check(!content.copyBpm.isEnabled(), "nothing to copy before the music plays");
        {
            std::vector<juce::Component*> items;
            for (auto* c : content.getChildren()) if (c->isVisible()) items.push_back(c);
            bool ok = true; juce::String d;
            for (size_t i = 0; i < items.size(); ++i) {
                if (!content.getLocalBounds().contains(items[i]->getBounds())) { ok = false; d << " out:" << items[i]->getBounds().toString(); }
                for (size_t j = i + 1; j < items.size(); ++j)
                    if (items[i]->getBounds().intersects(items[j]->getBounds())) { ok = false; d << " " << items[i]->getBounds().toString() << "/" << items[j]->getBounds().toString(); }
            }
            check(ok, "everything inside the window, nothing overlaps" + d);
        }
        snapshot(content, folder, "tempo_attente.png");
        // play the instrumental
        const auto x = render(rap, 48000.0, 20.0, 3);
        play(proc, x, 20.0);
        auto s = proc.shown();
        check(s.r.hasTempo && std::fabs(s.r.bpm - 92.0f) < 0.1f, "playing a rap instrumental: " + juce::String(s.r.bpm, 2) + " BPM");
        check(s.r.hasKey && s.r.key == 2 && s.r.minor, "and the key: " + keyNameFr(s.r.key, s.r.minor));
        pump(200);
        check(content.copyBpm.isEnabled() && content.bpmText() == "92", "the tempo to copy is \"" + content.bpmText() + "\"");
        content.copyBpm.triggerClick(); pump(100);
        check(juce::SystemClipboard::getTextFromClipboard() == "92", "\"Copier\" puts it in the clipboard (" + juce::SystemClipboard::getTextFromClipboard() + ")");
        content.copyKey.triggerClick(); pump(100);
        check(juce::SystemClipboard::getTextFromClipboard() == juce::String::fromUTF8("Ré mineur (Dm)"), "the key too (" + juce::SystemClipboard::getTextFromClipboard() + ")");
        content.times2.triggerClick(); pump(60);
        check(content.bpmText() == "184", juce::String::fromUTF8("×2 gives ") + content.bpmText());
        content.half.triggerClick(); content.half.triggerClick(); pump(60);
        check(content.bpmText() == "46", juce::String::fromUTF8("÷2 twice gives ") + content.bpmText());
        content.times2.triggerClick(); pump(1700);       // "Copié !" goes back to "Copier"
        snapshot(content, folder, "tempo.png");
        // a file, without playing
        const auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("tempo_flowtest_house.wav");
        writeWav(f.getFullPathName().toStdString(), render(house, 44100.0, 30.0, 5), 44100.0);
        proc.analyseFile(f);
        for (int k = 0; k < 200 && (proc.shown().analysingFile || !proc.shown().fromFile); ++k) pump(50);
        s = proc.shown();
        check(s.fromFile && std::fabs(s.r.bpm - 124.0f) < 0.1f && s.r.key == 4 && !s.r.minor,
              "a file opened without playing: " + juce::String(s.r.bpm, 2) + " BPM, " + keyNameFr(s.r.key, s.r.minor));
        pump(200);
        snapshot(content, folder, "tempo_fichier.png");
        f.deleteFile();
        proc.getStateInformation(projectState);
        content.restart.triggerClick();
        pump(300);
        s = proc.shown();
        check(!s.r.hasTempo && !s.r.hasKey, "\"Recommencer\" forgets everything");
        editor->setSize(juce::roundToInt(Content::W * 1.6f), juce::roundToInt(Content::H * 1.6f));
        pump(200);
        check(std::abs(te->getScale() - 1.6f) < 0.01f, "resizing the window scales it");
        window.setVisible(false);
        window.clearContentComponent();
        editor.reset();
    }
    std::printf("[project reopened]\n");
    {
        TempoProcessor proc;
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        proc.setStateInformation(projectState.getData(), (int) projectState.getSize());
        pump(200);
        const auto s = proc.shown();
        check(s.r.hasTempo && std::fabs(s.r.bpm - 124.0f) < 0.1f, "the last answer comes back with the project (" + juce::String(s.r.bpm, 1) + " BPM)");
    }
    if (keepDefault.isNotEmpty()) { defFile.getParentDirectory().createDirectory(); defFile.replaceWithText(keepDefault); }
    else defFile.deleteFile();
    std::printf(uiFailures == 0 ? "FLOW TEST PASSED\n" : "FLOW TEST FAILED (%d)\n", uiFailures);
    return uiFailures == 0 ? 0 : 1;
}
