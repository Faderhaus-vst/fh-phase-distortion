// Messprogramm für FH Phase Distortion - läuft im Release-CI, Release nur wenn alles grün ist.
#include "PhaseDistortionDsp.h"
#include "PbTest.h"

using namespace pbtest;

int main()
{
    Report r ("FH Phase Distortion");
    constexpr double sr = 48000.0;

    auto make = [&] { auto d = std::make_unique<PhaseDistortionDsp>(); d->prepare (sr, 512, 2); return d; };
    auto settings = [] (float drive, float bias = 0.0f)
    {
        PhaseDistortionDsp::Settings s;
        s.drive = drive;
        s.bias = bias;
        return s;
    };
    auto maxDiff = [] (const Buffer& a, const Buffer& b, int ch)
    {
        float d = 0.0f;
        for (int i = 0; i < a.getNumSamples(); ++i)
            d = juce::jmax (d, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
        return d;
    };
    // Summe der Obertöne 2..6 eines Sinus relativ zur Grundwelle (dB)
    auto harmonicsDb = [&] (const Buffer& b, double f0)
    {
        double sum = 0.0;
        for (int k = 2; k <= 6; ++k)
            sum += juce::square ((double) magnitudeAt (b, f0 * k, sr, 0, 12000, 36000));
        return toDb ((float) std::sqrt (sum)) - toDb (magnitudeAt (b, f0, sr, 0, 12000, 36000));
    };

    // Drive 0: Signal exakt unverändert, Latenz 0
    {
        auto x = noise (0.5, sr, 0.8f);
        const auto original = x;
        make()->process (x, settings (0.0f));
        r.check (maxDiff (x, original, 0) < 1.0e-7f, "Drive 0 %: Signal unverändert");
    }

    // Leiser Impuls bei vollem Drive und Bias: kommt sofort heraus (Latenz 0)
    {
        auto x = impulse (2048, 100);
        x.applyGain (0.001f);
        make()->process (x, settings (1.0f, 0.8f));
        r.check (indexOfPeak (x) == 100, "Latenz 0 Samples (auch bei Drive 100 %, Bias 80 %)");
    }

    // Drive 100 %: deutliche Obertöne, Pegel bleibt etwa gleich (Phasenverschiebung ändert die Amplitude nicht)
    {
        auto x = sine (500.0, 1.0, sr, 0.5f);
        make()->process (x, settings (1.0f));
        const float h = harmonicsDb (x, 500.0);
        const float level = rmsDb (x, 12000, 36000) - toDb (0.5f / std::sqrt (2.0f));
        r.check (h > -20.0f, "Drive 100 %: Obertöne " + fmt (h, 1) + " dB unter der Grundwelle (soll > -20)");
        r.check (std::abs (level) < 2.0f && peak (x, 12000) <= 0.5f + 1.0e-6f,
                 "Drive 100 %: Pegel " + fmt (level, 2) + " dB zum Eingang (soll +-2), Spitze nicht höher als der Eingang");

        auto y = sine (500.0, 1.0, sr, 0.5f);
        make()->process (y, settings (0.3f));
        r.check (harmonicsDb (y, 500.0) < h - 6.0f, "weniger Drive -> weniger Obertöne (" + fmt (harmonicsDb (y, 500.0), 1) + " dB bei 30 %)");
    }

    // Tone: Tiefpass auf der Steuerung bremst die Verzerrung hoher Töne
    {
        auto open = sine (3000.0, 1.0, sr, 0.5f), dark = open;
        auto s = settings (0.4f);
        make()->process (open, s);
        s.toneHz = 200.0f;
        make()->process (dark, s);
        const float hOpen = harmonicsDb (open, 3000.0), hDark = harmonicsDb (dark, 3000.0);
        r.check (hDark < hOpen - 10.0f, "Tone 200 Hz: 3-kHz-Ton verzerrt weniger (" + fmt (hDark, 1) + " statt " + fmt (hOpen, 1) + " dB)");
    }

    // Spread: Mono-Eingang wird bei 100 % stereo, bei 0 % bleibt er mono
    {
        auto a = sine (500.0, 0.5, sr, 0.5f), b = a;
        auto s = settings (0.8f);
        make()->process (a, s);
        s.spread = 1.0f;
        make()->process (b, s);
        float monoDiff = 0.0f, stereoDiff = 0.0f;
        for (int i = 0; i < a.getNumSamples(); ++i)
        {
            monoDiff = juce::jmax (monoDiff, std::abs (a.getSample (0, i) - a.getSample (1, i)));
            stereoDiff = juce::jmax (stereoDiff, std::abs (b.getSample (0, i) - b.getSample (1, i)));
        }
        r.check (monoDiff < 1.0e-7f && stereoDiff > 0.1f, "Spread 0 %: mono, 100 %: L/R verschieden (" + fmt (stereoDiff, 3) + ")");
    }

    // Drive 0 -> 100 % im laufenden Sinus: kein Sprung
    {
        auto dsp = make();
        auto x = sine (200.0, 0.4, sr, 0.5f);
        Buffer first (x.getArrayOfWritePointers(), 2, 0, 9600), second (x.getArrayOfWritePointers(), 2, 9600, 9600);
        dsp->process (first, settings (0.0f));
        dsp->process (second, settings (1.0f));
        const float natural = (float) (juce::MathConstants<double>::twoPi * 200.0 / sr * 0.5);
        r.check (maxStep (x) < 4.0f * natural, "Drive-Änderung ohne Sprung (größter Schritt " + fmt (maxStep (x), 4) + ")");
    }

    // Mix 0: unverändert; Stille bleibt still; lautes Rauschen ohne ungültige Werte
    {
        auto x = noise (0.5, sr, 0.5f);
        const auto original = x;
        auto s = settings (1.0f, 0.5f);
        s.mix = 0.0f;
        make()->process (x, s);
        r.check (maxDiff (x, original, 1) < 1.0e-7f, "Mix 0 %: Signal unverändert");

        auto dsp = make();
        auto loud = noise (0.5, sr, 1.0f);
        s = settings (1.0f, -1.0f);
        s.spread = 1.0f;
        dsp->process (loud, s);
        r.check (allFinite (loud) && peak (loud) <= 1.0f, "lautes Rauschen: keine ungültigen Werte, keine Überhöhung");

        auto q = silence (0.5, sr);
        dsp->process (q, s);
        r.check (peak (q, 480) < 1.0e-9f, "Stille bleibt still");
    }

    // Normalize 100 %: leiser (-30 dBFS) und lauter (-6 dBFS) Ton werden gleich stark verformt
    {
        auto distortionAt = [&] (float levelDb, float normalize)
        {
            auto x = sine (500.0, 1.0, sr, juce::Decibels::decibelsToGain (levelDb));
            auto s = settings (0.6f);
            s.normalize = normalize;
            make()->process (x, s);
            return harmonicsDb (x, 500.0);
        };
        const float quietOff = distortionAt (-30.0f, 0.0f), loudOff = distortionAt (-6.0f, 0.0f);
        const float quietOn = distortionAt (-30.0f, 1.0f), loudOn = distortionAt (-6.0f, 1.0f);
        r.check (loudOff - quietOff > 15.0f && std::abs (loudOn - quietOn) < 1.0f,
                 "Normalize: Obertöne -30/-6 dBFS ohne " + fmt (quietOff, 1) + "/" + fmt (loudOff, 1)
                     + " dB, mit " + fmt (quietOn, 1) + "/" + fmt (loudOn, 1) + " dB");

        auto q = silence (0.5, sr);
        auto s = settings (1.0f);
        s.normalize = 1.0f;
        make()->process (q, s);
        r.check (peak (q) < 1.0e-9f, "Normalize 100 %: Stille bleibt still");
    }

    // Standardwerte: 1 kHz bei -18 dBFS wird nicht lauter (Referenz -1,2 dB)
    {
        auto x = sine (1000.0, 1.0, sr, juce::Decibels::decibelsToGain (-18.0f));
        make()->process (x, PhaseDistortionDsp::Settings {});
        const float gain = rmsDb (x, 12000, 36000) - toDb (juce::Decibels::decibelsToGain (-18.0f) / std::sqrt (2.0f));
        r.check (gain < 0.5f && gain > -3.0f, "Standardwerte, -18 dBFS: " + fmt (gain, 2) + " dB (Effektivpegel, soll -3..+0,5)");
    }

    return r.finish();
}
