#include "PbPlugin.h"
#include "PhaseDistortionDsp.h"

using namespace juce;

/** FH Phase Distortion: Drive, Tone, Bias, Spread, Mix - ohne Latenz. */
class PhaseDistortionProcessor : public pb::Processor
{
public:
    PhaseDistortionProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::percentParam ("drive", "param.drive", 0.5f));
        layout.add (pb::hzParam ("tone", "param.tone", 100.0f, 20000.0f, 20000.0f));
        layout.add (pb::floatParam ("bias", "param.bias", -100.0f, 100.0f, 0.0f, "%", 0.0f, 0));
        layout.add (pb::percentParam ("spread", "param.spread", 0.0f));
        layout.add (pb::percentParam ("mix", "param.mix", 1.0f));
        // hinten angehängt, damit gespeicherte Zustände weiter laden
        layout.add (pb::percentParam ("normalize", "param.normalize", 0.0f));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "drive", "tone", "bias", "spread", "normalize", "mix" }; }
    Point<int> getEditorSize() const override { return { 660, 340 }; }
    std::unique_ptr<Component> createDisplay() override;
    Colour getPluginColour() const override { return Colour (0xFFE879F9); }
    // Tone ist hier eine Frequenz (Schema 6.7: Kerben bei 100 Hz, 1 kHz, 10 kHz statt Tone-Symbol)
    pb::ControlStyle getControlStyle (const String& id) const override
    {
        pb::ControlStyle s;
        if (id == "tone") s.function = pb::Function::freq;
        return s;
    }
    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (Drive 50 %, Tone 20 kHz, Bias 0, Spread 0, Normalize 0, Mix 100 %).
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Gesang", "Sanft angeraut",       { { "drive", 12 }, { "bias", 15 }, { "normalize", 90 } } },
            { "Gesang", "Glanz",                { { "drive", 10 }, { "tone", 4000 }, { "bias", -40 } } },

            { "Synth", "Synth anschärfen",  { { "drive", 30 } } },
            { "Synth", "Schief",                { { "drive", 15 }, { "bias", 45 }, { "normalize", 95 }, { "mix", 40 } } },
            { "Synth", "Stereo-Drive",          { { "drive", 25 }, { "spread", 100 }, { "normalize", 100 } } },

            { "Bass", "Bass mit Obertönen", { { "drive", 20 }, { "tone", 2000 }, { "mix", 70 } } },
            { "Bass", "Bass verbiegen",         { { "drive", 60 }, { "tone", 800 }, { "bias", 30 } } },

            { "Kreativ", "Phasenchaos",         { { "drive", 100 }, { "bias", -60 }, { "spread", 80 } } },
        };
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override { dsp.process (buffer, currentSettings()); }

    PhaseDistortionDsp::Settings currentSettings() const
    {
        PhaseDistortionDsp::Settings s;
        s.drive = param ("drive");
        s.toneHz = param ("tone");
        s.bias = param ("bias") / 100.0f;
        s.spread = param ("spread");
        s.mix = param ("mix");
        s.normalize = param ("normalize");
        return s;
    }

private:
    PhaseDistortionDsp dsp;
};

/** Anzeige: zwei Perioden eines 500-Hz-Sinus (blass) und was der Effekt daraus macht - echt gerechnet. */
class PhaseDistortionDisplay : public pb::Display, private Timer
{
public:
    explicit PhaseDistortionDisplay (PhaseDistortionProcessor& p) : processor (p) { startTimerHz (15); }

    void paintBackground (Graphics& g, Rectangle<float> area, const ds::AluTheme& t, Colour) override
    {
        const auto plot = plotFor (area);
        auto yFor = [&] (float v) { return plot.getCentreY() - v * plot.getHeight() * 0.5f; };
        g.setColour (t.grid);
        for (float v : { 0.4f, -0.4f, 0.8f, -0.8f })
            g.fillRect (Rectangle<float> (plot.getX(), yFor (v), plot.getWidth(), 1.0f));
        for (int i = 1; i < 4; ++i)
            g.fillRect (Rectangle<float> (plot.getX() + plot.getWidth() * (float) i / 4.0f, plot.getY(), 1.0f, plot.getHeight()));
        g.setColour (t.gridStrong);
        g.fillRect (Rectangle<float> (plot.getX(), yFor (0.0f), plot.getWidth(), 1.0f));
    }

    void paintContent (Graphics& g, Rectangle<float> area, const ds::AluTheme& t, Colour pc) override
    {
        const auto s = processor.currentSettings();
        const double sr = processor.getProcessingSampleRate();

        // Statuszeile oben rechts (Schema 7a, Kit)
        const float depthMs = s.drive * s.drive * PhaseDistortionDsp::maxDepthMs;
        drawStatus (g, area, pb::tr ("label.depth", String (depthMs, 2)));

        const auto plot = plotFor (area);
        auto yFor = [&] (float v) { return plot.getCentreY() - v * plot.getHeight() * 0.5f; };

        // Einschwingen (eine Periode) verwerfen, dann zwei Perioden zeigen
        constexpr double hz = 500.0;
        const int period = (int) std::round (sr / hz), shown = 2 * period;
        AudioBuffer<float> x (2, period + shown + 1);
        for (int i = 0; i < x.getNumSamples(); ++i)
        {
            const float v = 0.8f * (float) std::sin (MathConstants<double>::twoPi * hz * i / sr);
            x.setSample (0, i, v);
            x.setSample (1, i, v);
        }
        const auto original = x;
        preview.prepare (sr, x.getNumSamples(), 2);
        preview.process (x, s);

        for (int ch = (s.spread > 0.01f ? 1 : 0); ch >= 0; --ch)
        {
            Path wet;
            for (int i = 0; i <= shown; ++i)
            {
                const float px = plot.getX() + plot.getWidth() * (float) i / (float) shown;
                const float y = yFor (x.getSample (ch, period + i));
                i == 0 ? wet.startNewSubPath (px, y) : wet.lineTo (px, y);
            }
            if (ch == 1)
            {
                g.setColour (pc.withAlpha (0.35f));   // rechter Kanal (Spread) gedämpft
                g.strokePath (wet, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
            }
            else
            {
                ds::alu::strokeGlow (g, wet, pc, 2.0f, 2.2f);
            }
        }

        Path dry;
        for (int i = 0; i <= shown; ++i)
        {
            const float px = plot.getX() + plot.getWidth() * (float) i / (float) shown;
            const float y = yFor (original.getSample (0, period + i));
            i == 0 ? dry.startNewSubPath (px, y) : dry.lineTo (px, y);
        }
        g.setColour (t.reference);
        g.strokePath (dry, PathStrokeType (2.0f));
    }

private:
    static Rectangle<float> plotFor (Rectangle<float> area) { return area.reduced (0.0f, 12.0f); }   // Welle über die volle Breite (Soll-Bild)

    void timerCallback() override { repaint(); }

    PhaseDistortionProcessor& processor;
    PhaseDistortionDsp preview;
};

std::unique_ptr<Component> PhaseDistortionProcessor::createDisplay() { return std::make_unique<PhaseDistortionDisplay> (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PhaseDistortionProcessor(); }
