// FH Phase Distortion: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter
        { "param.drive",      "Drive",      "Drive" },
        { "param.tone",       "Tone",       "Tone" },
        { "param.bias",       "Bias",       "Bias" },
        { "param.spread",     "Spread",     "Spread" },
        { "param.mix",        "Mix",        "Mix" },
        { "param.normalize",  "Normalize",  "Normalize" },

        // Anzeige
        { "label.depth",      "Depth {0} ms",  "Tiefe {0} ms" },

        // Werks-Presets (Kategorien Gesang, Kreativ stehen im Kit)
        { "Sanft angeraut",      "Gently Roughened",    "Sanft angeraut" },
        { "Glanz",               "Sheen",               "Glanz" },
        { "Synth anschärfen",    "Sharpen Synth",       "Synth anschärfen" },
        { "Schief",              "Lopsided",            "Schief" },
        { "Stereo-Drive",        "Stereo Drive",        "Stereo-Drive" },
        { "Bass mit Obertönen",  "Bass Harmonics",      "Bass mit Obertönen" },
        { "Bass verbiegen",      "Bent Bass",           "Bass verbiegen" },
        { "Phasenchaos",         "Phase Chaos",         "Phasenchaos" },
    };
    return table;
}
