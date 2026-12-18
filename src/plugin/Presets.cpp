// Koddé e Kossam — factory presets. Values are in real units (semitones, dB, %, Hz...).
// Unlisted parameters keep their default value.
#include "Presets.h"

const std::vector<FactoryPreset>& factoryPresets() {
    static const std::vector<FactoryPreset> list = {
        { "Init", "Défaut", {} },

        // ------------------------------------------------------------ Voix
        // métamorphose: the melody stays in the key of the song (the same note, or the octave)
        { "Voix", "Voix grave (monstre)", { { "pitch", -12 }, { "formant", -4 } } },
        { "Voix", "Démon", { { "pitch", -12 }, { "formant", -8 } } },
        { "Voix", "Voix aiguë (chipmunk)", { { "pitch", 12 }, { "formant", 8 } } },
        { "Voix", "Enfant", { { "pitch", 12 }, { "formant", 5 } } },
        { "Voix", "Homme vers femme", { { "pitch", 12 }, { "formant", 3 } } },
        { "Voix", "Femme vers homme", { { "pitch", -12 }, { "formant", -3 } } },
        { "Voix", "Géant (même note)", { { "formant", -6 } } },
        { "Voix", "Timbre plus féminin (même note)", { { "formant", 3 } } },
        { "Voix", "Timbre plus masculin (même note)", { { "formant", -3 } } },
        { "Voix", "Doublure à l'octave", { { "pitch", -12 }, { "mix", 0.45f } } },

        // ------------------------------------------------------------ Doublage
        { "Doublage", "Doublage serré (2 voix)", { { "choir_on", 1 }, { "choir_singers", 2 }, { "choir_chord", 0 }, { "choir_human", 0.3f },
            { "choir_variety", 0.45f }, { "choir_dist", 0.0f }, { "choir_width", 0.9f }, { "choir_lvl", -3 } } },
        { "Doublage", "Doublage large (4 voix)", { { "choir_on", 1 }, { "choir_singers", 4 }, { "choir_chord", 0 }, { "choir_human", 0.45f },
            { "choir_variety", 0.6f }, { "choir_dist", 0.05f }, { "choir_width", 1.0f }, { "choir_lvl", -2 } } },
        { "Doublage", "Doublage + octave", { { "choir_on", 1 }, { "choir_singers", 4 }, { "choir_chord", 8 }, { "choir_human", 0.35f },
            { "choir_variety", 0.5f }, { "choir_dist", 0.05f }, { "choir_width", 1.0f }, { "choir_lvl", -3 } } },

        // ------------------------------------------------------------ Robot
        { "Robot", "Autotune (calé sur la tonalité)", { { "tune", 1 } } },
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
        { "Vocodeur", "Talkbox en accords", { { "voiceOn", 0 }, { "voc_on", 1 }, { "voc_type", 0 }, { "voc_source", 2 }, { "voc_chord", 5 },
            { "voc_timbre", 0.25f } } },
        { "Vocodeur", "Vocodeur robot (accords)", { { "voiceOn", 0 }, { "voc_on", 1 }, { "voc_type", 1 }, { "voc_source", 2 }, { "voc_chord", 5 },
            { "voc_timbre", 0.5f }, { "voc_detune", 14 } } },
        { "Vocodeur", "Voix + talkbox", { { "voc_on", 1 }, { "voc_type", 0 }, { "voc_source", 1 }, { "voc_lvl", -4 }, { "voiceLvl", -3 } } },

        // ------------------------------------------------------------ Foule
        // every singer its own voice; "selon la gamme" stays in the key of the song
        { "Foule", "Chorale (selon la gamme)", { { "choir_on", 1 }, { "choir_singers", 16 }, { "choir_chord", 5 }, { "choir_dist", 0.35f },
            { "choir_variety", 0.65f } } },
        { "Foule", "Grande chorale (selon la gamme)", { { "choir_on", 1 }, { "choir_singers", 32 }, { "choir_chord", 5 }, { "choir_dist", 0.5f },
            { "choir_variety", 0.7f } } },
        { "Foule", "Chorale hommes + femmes", { { "choir_on", 1 }, { "choir_singers", 24 }, { "choir_chord", 8 }, { "choir_dist", 0.35f },
            { "choir_variety", 0.7f } } },
        { "Foule", "Foule à l'unisson (stade)", { { "choir_on", 1 }, { "choir_singers", 32 }, { "choir_chord", 0 }, { "choir_dist", 0.7f },
            { "choir_human", 0.7f }, { "choir_variety", 0.8f }, { "voiceLvl", -4 } } },
        { "Foule", "Stade hommes + femmes", { { "choir_on", 1 }, { "choir_singers", 32 }, { "choir_chord", 8 }, { "choir_dist", 0.7f },
            { "choir_human", 0.7f }, { "choir_variety", 0.8f }, { "voiceLvl", -4 } } },
        { "Foule", "Petite chorale proche", { { "choir_on", 1 }, { "choir_singers", 8 }, { "choir_chord", 5 }, { "choir_dist", 0.12f },
            { "choir_width", 0.6f } } },
        { "Foule", "Chœur à l'octave", { { "choir_on", 1 }, { "choir_singers", 16 }, { "choir_chord", 1 }, { "choir_dist", 0.4f } } },
        { "Foule", "Accord majeur parallèle (effet)", { { "choir_on", 1 }, { "choir_singers", 24 }, { "choir_chord", 3 }, { "choir_dist", 0.45f } } },
    };
    return list;
}
