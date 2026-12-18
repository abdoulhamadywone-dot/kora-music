// Koddé e Kossam — factory presets. Values are in real units (semitones, dB, %, Hz...).
// Unlisted parameters keep their default value.
#include "Presets.h"

const std::vector<FactoryPreset>& factoryPresets() {
    static const std::vector<FactoryPreset> list = {
        { "Init", "Défaut", {} },

        // ------------------------------------------------------------ Voix
        { "Voix", "Voix grave (monstre)", { { "pitch", -7 }, { "formant", -5 } } },
        { "Voix", "Voix aiguë (chipmunk)", { { "pitch", 7 }, { "formant", 6 } } },
        { "Voix", "Enfant", { { "pitch", 5 }, { "formant", 4 } } },
        { "Voix", "Géant", { { "pitch", -5 }, { "formant", -7 } } },
        { "Voix", "Plus féminine", { { "pitch", 4 }, { "formant", 3 } } },
        { "Voix", "Plus masculine", { { "pitch", -4 }, { "formant", -3 } } },
        { "Voix", "Démon (octave dessous)", { { "pitch", -12 }, { "formant", -4 }, { "mix", 0.8f } } },
        { "Voix", "Doublure à l'octave", { { "pitch", -12 }, { "mix", 0.45f } } },
        { "Voix", "Même note, autre bouche", { { "formant", 3 } } },

        // ------------------------------------------------------------ Robot
        { "Robot", "Robot Flatten (Ré3)", { { "flatten", 1 }, { "flatNote", 50 } } },
        { "Robot", "Robot aigu (La3)", { { "flatten", 1 }, { "flatNote", 57 }, { "formant", 2 } } },
        { "Robot", "Séquence robot (1/8)", { { "flatten", 1 }, { "flatNote", 50 },
            { "m1_on", 1 }, { "m1_shape", 6 }, { "m1_sync", 1 }, { "m1_div", 2 }, { "m1_steps", 8 }, { "m1_target", 1 }, { "m1_depth", 1 } } },

        // ------------------------------------------------------------ Mouvements
        { "Mouvement", "Vibrato artificiel", { { "m1_on", 1 }, { "m1_shape", 0 }, { "m1_sync", 0 }, { "m1_rate", 5.5f },
            { "m1_target", 1 }, { "m1_depth", 0.03f } } },
        { "Mouvement", "Wobble du formant (1/8)", { { "m1_on", 1 }, { "m1_shape", 0 }, { "m1_sync", 1 }, { "m1_div", 7 },
            { "m1_target", 2 }, { "m1_depth", 0.4f } } },
        { "Mouvement", "Hachoir (1/16)", { { "m1_on", 1 }, { "m1_shape", 2 }, { "m1_sync", 1 }, { "m1_div", 10 }, { "m1_smooth", 0.2f },
            { "m1_target", 3 }, { "m1_depth", -1 } } },
        { "Mouvement", "Plongeon (rampe 1 mesure)", { { "m1_on", 1 }, { "m1_shape", 4 }, { "m1_sync", 1 }, { "m1_div", 2 },
            { "m1_target", 1 }, { "m1_depth", 0.5f } } },
        { "Mouvement", "Bouche qui s'ouvre (AM)", { { "am_on", 1 }, { "am_target", 2 }, { "am_depth", 0.45f }, { "am_sens", 6 } } },
        { "Mouvement", "Formant suit la note (PT)", { { "pt_on", 1 }, { "pt_target", 2 }, { "pt_depth", 0.5f } } },

        // ------------------------------------------------------------ Vocodeur
        { "Vocodeur", "Talkbox California (clavier MIDI)", { { "voiceOn", 0 }, { "voc_on", 1 }, { "voc_type", 0 }, { "voc_source", 0 },
            { "voc_timbre", 0.15f }, { "voc_glide", 60 }, { "voc_detune", 6 } } },
        { "Vocodeur", "Talkbox suit la voix", { { "voiceOn", 0 }, { "voc_on", 1 }, { "voc_type", 0 }, { "voc_source", 1 },
            { "voc_timbre", 0.2f }, { "voc_glide", 50 } } },
        { "Vocodeur", "Talkbox en accords", { { "voiceOn", 0 }, { "voc_on", 1 }, { "voc_type", 0 }, { "voc_source", 2 }, { "voc_chord", 3 },
            { "voc_timbre", 0.25f } } },
        { "Vocodeur", "Vocodeur robot (accords)", { { "voiceOn", 0 }, { "voc_on", 1 }, { "voc_type", 1 }, { "voc_source", 2 }, { "voc_chord", 5 },
            { "voc_timbre", 0.5f }, { "voc_detune", 14 } } },
        { "Vocodeur", "Voix + talkbox", { { "voc_on", 1 }, { "voc_type", 0 }, { "voc_source", 1 }, { "voc_lvl", -4 }, { "voiceLvl", -3 } } },

        // ------------------------------------------------------------ Foule
        { "Foule", "Foule à l'unisson (stade)", { { "choir_on", 1 }, { "choir_singers", 32 }, { "choir_chord", 0 }, { "choir_dist", 0.6f },
            { "voiceLvl", -4 } } },
        { "Foule", "Chorale majeure", { { "choir_on", 1 }, { "choir_singers", 24 }, { "choir_chord", 3 }, { "choir_dist", 0.45f } } },
        { "Foule", "Chorale selon la gamme", { { "choir_on", 1 }, { "choir_singers", 24 }, { "choir_chord", 5 }, { "choir_dist", 0.45f } } },
        { "Foule", "Foule à l'octave", { { "choir_on", 1 }, { "choir_singers", 16 }, { "choir_chord", 1 }, { "choir_dist", 0.4f } } },
        { "Foule", "Petite chorale proche", { { "choir_on", 1 }, { "choir_singers", 8 }, { "choir_chord", 3 }, { "choir_dist", 0.15f },
            { "choir_width", 0.6f } } },
    };
    return list;
}
