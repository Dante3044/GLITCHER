// Transparencia en 0, respuesta de GLITCH y RANDOM, techo de salida, memoria y estado.
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace { std::atomic<bool> counting { false }; std::atomic<int> allocations { 0 }; }

void* operator new (std::size_t size)
{
    if (counting.load())
        ++allocations;
    if (auto* p = std::malloc (size > 0 ? size : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept                 { std::free (p); }
void operator delete (void* p, std::size_t) noexcept    { std::free (p); }

namespace
{
int failures = 0;
constexpr int rate = 48000, block = 256;

void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "OK   " : "FALLO", what);
    failures += ok ? 0 : 1;
}

float music (int n)   // notas con ataque cada medio pulso
{
    const int step = rate / 4, t = n % step;
    const float f = 110.0f * std::pow (2.0f, (float) ((n / step * 5) % 12) / 12.0f);
    return 0.5f * std::exp (-(float) t / 5000.0f) * std::sin (juce::MathConstants<float>::twoPi * f * (float) n / (float) rate);
}

struct Result { float difference, peak, mean; int events, allocs; bool finite; };

Result run (float glitch, float random, float gain = 1.0f, double seconds = 20.0)
{
    GlitchEngine engine;
    engine.prepare (rate);
    juce::AudioBuffer<float> buffer (2, block);
    double diff = 0.0, reference = 0.0, sum = 0.0;
    float peak = 0.0f;
    bool finite = true;
    const int blocks = (int) (seconds * rate / block);
    allocations = 0;

    for (int b = 0; b < blocks; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < block; ++n)
                buffer.setSample (ch, n, gain * music (b * block + n));

        counting = true;
        engine.process (buffer, glitch, random, {});
        counting = false;

        for (int n = 0; n < block; ++n)
        {
            const float in = gain * music (b * block + n), out = buffer.getSample (0, n);
            finite = finite && std::isfinite (out);
            diff += (double) (out - in) * (out - in);
            reference += (double) in * in;
            sum += out;
            if (b * block + n > rate / 10)      // tras la rampa de entrada de GLITCH
                peak = juce::jmax (peak, std::abs (out));
        }
    }

    return { (float) std::sqrt (diff / reference), peak, (float) (sum / ((double) blocks * block)),
             engine.getEventCount(), allocations.load(), finite };
}

void snapshot (juce::Component& c, const char* name)
{
    const auto image = c.createComponentSnapshot (c.getLocalBounds());
    juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (name);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    juce::PNGImageFormat().writeImageToStream (image, stream);
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    const auto off = run (0.0f, 1.0f);
    check (off.difference < 1.0e-12f && off.events == 0, "GLITCH 0 %: salida identica a la entrada");

    const auto low = run (0.15f, 0.5f), half = run (0.5f, 0.5f), full = run (1.0f, 0.5f);
    std::printf ("      diferencia con el original: 15 %% %.2f | 50 %% %.2f | 100 %% %.2f\n",
                 (double) low.difference, (double) half.difference, (double) full.difference);
    check (low.difference > 0.02f && half.difference > 0.3f && full.difference > low.difference,
           "a 50 % el efecto ya es claro");

    const auto sparse = run (0.7f, 0.0f), medium = run (0.7f, 0.5f), chaos = run (0.7f, 1.0f);
    std::printf ("      anomalias en 20 s: Min %d | 50 %% %d | Max %d\n", sparse.events, medium.events, chaos.events);
    check (sparse.events >= 5 && medium.events > sparse.events * 3 / 2 && chaos.events > medium.events * 3 / 2,
           "RANDOM aumenta la frecuencia");

    const auto hot = run (1.0f, 1.0f, 3.0f, 60.0);
    std::printf ("      entrada al 150 %%: pico %.3f, continua %.4f\n", (double) hot.peak, (double) hot.mean);
    check (hot.finite && hot.peak <= 0.981f && std::abs (hot.mean) < 0.01f, "sin NaN, con techo y sin continua");
    check (hot.allocs == 0, "sin reservas de memoria en el audio");

    const auto start = juce::Time::getMillisecondCounterHiRes();
    run (1.0f, 1.0f);
    std::printf ("      CPU aprox.: %.2f %% de un nucleo\n", (juce::Time::getMillisecondCounterHiRes() - start) / 200.0);

    GlitcherProcessor p;
    p.setPlayConfigDetails (2, 2, rate, block);
    p.prepareToPlay (rate, block);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto& editor = dynamic_cast<GlitcherEditor&> (*base);
    snapshot (editor, "ui_reposo.png");

    p.apvts.getParameter (ids::glitch)->setValueNotifyingHost (0.9f);
    p.apvts.getParameter (ids::random)->setValueNotifyingHost (0.7f);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, block);
    bool captured = false;

    for (int b = 0; b < 3000 && ! captured; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < block; ++n)
                buffer.setSample (ch, n, music (b * block + n));

        p.processBlock (buffer, midi);

        if (b % 6 == 0)
        {
            editor.advanceFrame();

            if (b > 600 && p.getPulse() > 0.6f)
            {
                snapshot (editor, "ui_glitch.png");
                captured = true;
            }
        }
    }
    check (captured, "la interfaz refleja una anomalia");

    juce::MemoryBlock state;
    p.getStateInformation (state);
    GlitcherProcessor restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    check (std::abs (restored.apvts.getRawParameterValue (ids::glitch)->load() - 0.9f) < 0.001f
               && std::abs (restored.apvts.getRawParameterValue (ids::random)->load() - 0.7f) < 0.001f,
           "el estado se restaura");

    return failures == 0 ? 0 : 1;
}
