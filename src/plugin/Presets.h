// LAABAL — factory presets, by category. Bands: 1 low cut, 2 low shelf, 3-6 bells, 7 high shelf, 8 high cut.
#pragma once
#include "Eq.h"
#include <vector>

struct EqBand { int band, type; float freq, gain, q, dyn, thr; int slope; };
struct EqPreset { const char* cat; const char* name; std::vector<EqBand> bands; };
inline const std::vector<EqPreset>& eqPresets() {
    using namespace deq;
    auto cut = [](float f, int s = 3) { return EqBand { 0, LowCut, f, 0, .71f, 0, -24, s }; };
    auto low = [](float f, float g) { return EqBand { 1, LowShelf, f, g, .71f, 0, -24, 3 }; };
    auto bell = [](int b, float f, float g, float q, float dyn = 0, float thr = -24) { return EqBand { b - 1, Bell, f, g, q, dyn, thr, 3 }; };
    auto air = [](float f, float g) { return EqBand { 6, HighShelf, f, g, .71f, 0, -24, 3 }; };
    auto top = [](float f, int s = 1) { return EqBand { 7, HighCut, f, 0, .71f, 0, -24, s }; };
    static const std::vector<EqPreset> list = {
        { "Départ", "Neutre", {} },
        { "Voix", "Voix claire", { cut(85), bell(3, 280, -2.5f, 1.2f), bell(5, 3200, 2, .9f), air(10500, 2.5f) } },
        { "Voix", "Voix masculine", { cut(75), bell(3, 220, -2.5f, 1.1f), bell(4, 450, -1.5f, 1.4f), bell(5, 3500, 2.5f, .8f), air(11000, 2) } },
        { "Voix", "Voix féminine", { cut(110), bell(3, 320, -2, 1.2f), bell(5, 4200, 1.5f, .8f), bell(6, 7200, 0, 2, -4, -34), air(12000, 2.5f) } },
        { "Voix", "Voix d'enfant ou très aiguë", { cut(130), low(220, 1.5f), bell(5, 3000, -1.5f, 1), bell(6, 6500, 0, 1.8f, -5, -36) } },
        { "Voix", "Voix étouffée à ouvrir", { cut(90), bell(3, 300, -4, 1), bell(5, 3500, 3, .7f), air(8500, 4) } },
        { "Voix", "Voix trop aiguë à calmer", { cut(80), low(200, 2), bell(5, 3400, -2.5f, .9f), bell(6, 7000, -1, 1.2f, -5, -36), air(10000, -2.5f) } },
        { "Voix", "Voix nasale à corriger", { cut(85), bell(4, 1000, -3.5f, 1.8f), bell(5, 3500, 1.5f, .8f) } },
        { "Voix", "Enlever l'effet « boîte »", { cut(95), bell(3, 420, -4.5f, 1.5f), bell(4, 750, -2, 1.6f) } },
        { "Rap", "Rap devant", { cut(90, 4), bell(3, 260, -3, 1.2f), bell(4, 1600, 1.5f, .9f), bell(5, 4000, 3, .8f), air(11000, 2) } },
        { "Rap", "Rap grosse voix", { cut(65), low(130, 2), bell(3, 350, -3, 1.3f), bell(5, 3000, 2.5f, .8f) } },
        { "Rap", "Ad-libs téléphone", { cut(400, 5), bell(4, 1500, 5, 1.2f), top(3800, 4) } },
        { "Chœurs", "Chœurs derrière", { cut(160), bell(3, 350, -2.5f, 1), bell(5, 3000, -2.5f, .8f), air(10000, 2) } },
        { "Chœurs", "Chœurs aériens", { cut(220), bell(3, 400, -3, .9f), air(9000, 4) } },
        { "Instrumental", "Faire la place à la voix", { bell(4, 350, -1.5f, .9f), bell(5, 2800, -3, .7f, -2, -30), air(12000, .5f) } },
        { "Instrumental", "Instrumental plus chaud", { low(110, 2), bell(5, 3200, -1.5f, .8f), air(10000, -1) } },
        { "Batterie", "Kick rond", { cut(28), low(62, 3), bell(3, 320, -4, 1.3f), bell(5, 3500, 2.5f, 1.1f) } },
        { "Batterie", "Snare qui claque", { cut(90), bell(3, 200, 2.5f, 1.3f), bell(4, 480, -3, 1.5f), bell(5, 4500, 3, .9f), air(10000, 2) } },
        { "Batterie", "Overhead propre", { cut(280, 2), bell(4, 600, -2, 1), air(11000, 1.5f) } },
        { "Basse", "Basse définie", { cut(30), low(75, 1.5f), bell(3, 240, -2.5f, 1.2f), bell(4, 900, 2.5f, 1) } },
        { "Basse", "808 lisible au téléphone", { cut(25), bell(3, 180, 2, 1), bell(4, 700, 3, .8f), top(9000) } },
        { "Instruments", "Guitare acoustique", { cut(85), bell(3, 200, -2.5f, 1.1f), bell(5, 5000, 1.5f, .8f), air(11000, 2) } },
        { "Instruments", "Kora, hoddu", { cut(70), bell(3, 260, -2, 1.1f), bell(4, 1200, 1, .9f), bell(5, 3800, 1.5f, .8f, -3, -34), air(12000, 1.5f) } },
        { "Instruments", "Piano clair", { cut(35), bell(3, 280, -2, 1), bell(5, 4500, 2, .7f), air(12000, 1.5f) } },
        { "Morceau", "Brillance légère", { cut(25), low(80, .8f), bell(3, 280, -.8f, .8f), air(11000, 1.5f) } },
        { "Morceau", "Nettoyer les graves", { cut(32, 4), bell(3, 230, -1.5f, .9f) } },
    };
    return list;
}
