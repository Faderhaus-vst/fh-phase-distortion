#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

/** DSP von FH Phase Distortion: das Signal verschiebt seine eigene Phase. Eine kurze Verzögerung wird vom
    (tiefpassgefilterten) Signal selbst gesteuert: d = Tiefe * max(0, |tanh(2m + Bias)| - |tanh(Bias)|).
    Bei Stille ist die Verzögerung immer 0 -> keine Latenz, Stille bleibt still. Alle Regler geglättet. */
class PhaseDistortionDsp
{
public:
    static constexpr float maxDepthMs = 2.0f;

    struct Settings
    {
        float drive = 0.5f;          // 0..1 -> Tiefe 0..2 ms (quadratisch)
        float toneHz = 20000.0f;     // Tiefpass auf dem steuernden Signal
        float bias = 0.0f;           // -1..1, macht die Steuerung unsymmetrisch
        float spread = 0.0f;         // 0..1, rechts wird der Bias um bis zu 100 % zur Gegenseite verschoben
        float mix = 1.0f;            // 0..1
        float normalize = 0.0f;      // 0..1: Steuersignal pegelunabhängig machen (leise wie laut gleich verformt)
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle. Einstellungen werden pro Block übernommen und geglättet. */
    void process (juce::AudioBuffer<float>&, const Settings&);

    /** Verzögerung in Samples für ein Steuersignal m (für die Anzeige und den DSP). */
    static float delayFor (float m, float depthSamples, float bias) noexcept
    {
        return depthSamples * juce::jmax (0.0f, std::abs (std::tanh (2.0f * m + bias)) - std::abs (std::tanh (bias)));
    }

private:
    double sampleRate = 44100.0;
    juce::SmoothedValue<float> depth { 0.0f }, toneG { 1.0f }, bias { 0.0f }, spread { 0.0f }, mix { 1.0f }, normalize { 0.0f };
    float normEnv = 0.0f, normRelease = 0.0f;
    std::vector<float> history[2];
    int mask = 0, writePos = 0;
    float toneState = 0.0f;
    bool firstBlock = true;
};
