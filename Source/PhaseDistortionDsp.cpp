#include "PhaseDistortionDsp.h"

void PhaseDistortionDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    for (auto* v : { &depth, &toneG, &bias, &spread, &mix, &normalize })
        v->reset (sr, 0.02);
    normRelease = (float) std::exp (-1.0 / (0.05 * sr));   // Hüllkurve: sofort hoch, 50 ms zurück

    const int needed = (int) std::ceil (maxDepthMs * 0.001 * sr) + 4;
    const int size = juce::nextPowerOfTwo (needed);
    mask = size - 1;
    for (auto& h : history)
        h.assign ((size_t) size, 0.0f);
    reset();
}

void PhaseDistortionDsp::reset()
{
    for (auto& h : history)
        std::fill (h.begin(), h.end(), 0.0f);
    writePos = 0;
    toneState = 0.0f;
    normEnv = 0.0f;
    firstBlock = true;
}

void PhaseDistortionDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const float drive = juce::jlimit (0.0f, 1.0f, s.drive);
    depth.setTargetValue (drive * drive * maxDepthMs * 0.001f * (float) sampleRate);
    // Einpol-Tiefpass (TPT) für das Steuersignal, Koeffizient G = g / (1 + g)
    const double fc = juce::jlimit (10.0, 0.45 * sampleRate, (double) s.toneHz);
    const double g = std::tan (juce::MathConstants<double>::pi * fc / sampleRate);
    toneG.setTargetValue ((float) (g / (1.0 + g)));
    bias.setTargetValue (juce::jlimit (-1.0f, 1.0f, s.bias));
    spread.setTargetValue (juce::jlimit (0.0f, 1.0f, s.spread));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, s.mix));
    normalize.setTargetValue (juce::jlimit (0.0f, 1.0f, s.normalize));

    if (firstBlock)   // beim Laden nicht von den Startwerten hergleiten
    {
        for (auto* v : { &depth, &toneG, &bias, &spread, &mix, &normalize })
            v->setCurrentAndTargetValue (v->getTargetValue());
        firstBlock = false;
    }

    const int numCh = juce::jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();

    for (int i = 0; i < n; ++i)
    {
        const float d = depth.getNextValue(), G = toneG.getNextValue(), b = bias.getNextValue();
        const float sp = spread.getNextValue(), m = mix.getNextValue();

        float in[2] {};
        for (int ch = 0; ch < numCh; ++ch)
        {
            in[ch] = buffer.getSample (ch, i);
            history[ch][(size_t) writePos] = in[ch];
        }

        // Steuersignal: Mitte beider Kanäle, tiefpassgefiltert
        const float mid = numCh == 2 ? 0.5f * (in[0] + in[1]) : in[0];
        const float v = G * (mid - toneState);
        const float filtered = v + toneState;
        toneState = filtered + v;

        // Normalize: Steuersignal auf eine feste Spitze (0,5) bringen -> Verformung unabhängig vom Pegel
        normEnv = juce::jmax (std::abs (filtered), normEnv * normRelease);
        const float nz = normalize.getNextValue();
        const float normGain = 0.5f / juce::jmax (normEnv, 0.001f);
        const float control = filtered * (1.0f + nz * (normGain - 1.0f));

        for (int ch = 0; ch < numCh; ++ch)
        {
            // Spread: rechts wird der Bias zur Gegenseite verschoben -> andere Verformung als links
            const float chBias = ch == 1 ? (b <= 0.0f ? b + sp : b - sp) : b;
            const float delay = juce::jmin (delayFor (control, d, chBias), (float) (mask - 2));
            const int whole = (int) delay;
            const float frac = delay - (float) whole;
            const auto& h = history[ch];
            const float a = h[(size_t) ((writePos - whole) & mask)];
            const float bb = h[(size_t) ((writePos - whole - 1) & mask)];
            const float wet = a + frac * (bb - a);   // linear; bei Verzögerung 0 exakt das Eingangssample
            buffer.setSample (ch, i, (1.0f - m) * in[ch] + m * wet);
        }

        writePos = (writePos + 1) & mask;
    }

    if (std::abs (toneState) < 1.0e-20f)
        toneState = 0.0f;
}
