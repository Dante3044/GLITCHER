#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
juce::Image load (const char* data, int size) { return juce::ImageCache::getFromMemory (data, size); }
#define GLITCH_IMAGE(name) load (BinaryData::name##_png, BinaryData::name##_pngSize)

// Coordenadas = referencia (1344 x 756) menos el origen del recorte (24, 26)
const juce::Rectangle<int> screenArea { 455 - 24, 273 - 26, 433, 214 };
const juce::Rectangle<int> stickerArea { 92 - 24, 128 - 26, 316, 340 };   // cabeza y hombros
const juce::Point<int> glitchCentre { 548 - 24, 622 - 26 }, randomCentre { 796 - 24, 622 - 26 };
const juce::Point<int> pinkLed { 447 - 24, 550 - 26 }, cyanLed { 897 - 24, 550 - 26 };

const juce::Colour cyan (0xff5ff2f0), magenta (0xffe86ae6);
}

IndicatorKnob::IndicatorKnob (juce::Image image) : indicator (std::move (image))
{
    setSliderStyle (juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    setMouseDragSensitivity (220);
    setVelocityModeParameters (0.6, 1, 0.05, true, juce::ModifierKeys::shiftModifier);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void IndicatorKnob::paint (juce::Graphics& g)
{
    const float angle = ((float) valueToProportionOfLength (getValue()) - 0.5f) * juce::degreesToRadians (290.0f);
    const float half = (float) indicator.getWidth() * 0.5f;

    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImageTransformed (indicator, juce::AffineTransform::rotation (angle, half, half)
                                           .scaled ((float) getWidth() / (float) indicator.getWidth()));
}

GlitcherEditor::GlitcherEditor (GlitcherProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      chassis (GLITCH_IMAGE (chassis)),
      ledPink (GLITCH_IMAGE (led_pink)),
      ledCyan (GLITCH_IMAGE (led_cyan)),
      glitchKnob (GLITCH_IMAGE (indicator)),
      randomKnob (GLITCH_IMAGE (indicator)),
      glitchAttachment (p.apvts, ids::glitch, glitchKnob),
      randomAttachment (p.apvts, ids::random, randomKnob)
{
    stickerSource = juce::Image (juce::Image::ARGB, stickerArea.getWidth(), stickerArea.getHeight(), true);
    juce::Graphics (stickerSource).drawImageAt (chassis, -stickerArea.getX(), -stickerArea.getY());
    stickerGlitch = stickerSource.createCopy();

    lastEventCount = processor.getEventCount();
    addAndMakeVisible (glitchKnob);
    addAndMakeVisible (randomKnob);

    setResizable (true, false);
    setResizeLimits (648, 352, artWidth, artHeight);
    getConstrainer()->setFixedAspectRatio ((double) artWidth / artHeight);
    setSize (810, 440);
    startTimerHz (30);
}

void GlitcherEditor::resized()
{
    const auto place = [this] (juce::Component& c, juce::Point<int> centre)
    {
        c.setBounds (juce::Rectangle<float> (96.0f, 96.0f).withCentre (centre.toFloat())
                         .transformedBy (juce::AffineTransform::scale (scale())).toNearestInt());
    };

    place (glitchKnob, glitchCentre);
    place (randomKnob, randomCentre);
}

void GlitcherEditor::advanceFrame()
{
    // ---- forma de onda: una columna por cada dos puntos recibidos ----
    for (;;)
    {
        const int count = processor.readWaveform (incoming.data(), (int) incoming.size());
        if (count == 0)
            break;

        for (int i = 0; i < count; ++i)
        {
            pendingPeak = juce::jmax (pendingPeak, incoming[(size_t) i]);

            if (++pending >= 2)
            {
                std::copy (history.begin() + 1, history.end(), history.begin());
                history.back() = pendingPeak;
                pending = 0;
                pendingPeak = 0.0f;
                sliceX -= 1.0f;
            }
        }
    }

    const float amount = std::pow ((float) glitchKnob.getValue(), 0.65f);
    const float pulse = processor.getPulse();
    const int events = processor.getEventCount();

    if (events != lastEventCount)   // nueva anomalia
    {
        lastEventCount = events;
        burst = amount;
        sliceX = (float) columns * (0.25f + 0.65f * rng.nextFloat());
    }

    burst *= 0.82f;
    visual = juce::jmax (pulse, burst);

    // ---- sticker: micro cortes ocasionales en reposo, desgarro fuerte en las anomalias ----
    const bool idleTick = amount > 0.0f && rng.nextFloat() < 0.04f + 0.55f * amount * amount;
    if (idleTick)
        holdFrames = 1 + rng.nextInt (3);

    const bool wasActive = stickerActive;
    stickerActive = amount > 0.0f && (visual > 0.02f || holdFrames > 0);
    holdFrames = juce::jmax (0, holdFrames - 1);

    if (stickerActive)
        renderStickerGlitch();

    const auto area = [this] (juce::Rectangle<int> r)
    {
        return r.toFloat().transformedBy (juce::AffineTransform::scale (scale())).getSmallestIntegerContainer();
    };

    repaint (area (screenArea));
    repaint (area (juce::Rectangle<int> (40, 40).withCentre (pinkLed)));
    repaint (area (juce::Rectangle<int> (40, 40).withCentre (cyanLed)));

    if (stickerActive || wasActive)
        repaint (area (stickerArea));
}

void GlitcherEditor::renderStickerGlitch()
{
    const float amount = std::pow ((float) glitchKnob.getValue(), 0.65f);
    const float intensity = juce::jlimit (0.0f, 1.0f, amount * (0.55f + 0.75f * visual));
    const int w = stickerSource.getWidth(), h = stickerSource.getHeight();

    const juce::Image::BitmapData source (stickerSource, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData target (stickerGlitch, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < h; ++y)
        std::memcpy (target.getLinePointer (y), source.getLinePointer (y), (size_t) (w * source.pixelStride));

    // cuanto mas fuerte, mas abajo llega (hombros)
    const int reach = juce::jmin (h, 215 + (int) (125.0f * juce::jmax (0.0f, intensity - 0.45f) / 0.55f));
    const int bands = 2 + (int) (intensity * 14.0f);
    const int split = (int) (1.0f + intensity * intensity * 13.0f);

    for (int b = 0; b < bands; ++b)
    {
        const int top = rng.nextInt (juce::jmax (1, reach - 4));
        const int height = 2 + rng.nextInt (3 + (int) (intensity * 18.0f));
        const int shift = juce::roundToInt ((rng.nextFloat() * 2.0f - 1.0f) * (3.0f + 42.0f * intensity * intensity));

        for (int y = top; y < juce::jmin (h, top + height); ++y)
        {
            for (int x = 12; x < w - 12; ++x)
            {
                const auto from = [&] (int offset)
                {
                    return *reinterpret_cast<const juce::PixelARGB*> (
                        source.getPixelPointer (juce::jlimit (0, w - 1, x - shift + offset), y));
                };

                const auto centre = from (0), left = from (-split), right = from (split);
                auto* out = reinterpret_cast<juce::PixelARGB*> (target.getPixelPointer (x, y));

                if (centre.getAlpha() == 255)   // separacion cromatica
                    out->setARGB (255, left.getRed(), centre.getGreen(), right.getBlue());
            }
        }
    }

    // bloques de datos corruptos
    juce::Graphics g (stickerGlitch);
    const std::array<juce::Colour, 5> colours { cyan, magenta, juce::Colour (0xff1a1a22), juce::Colours::white,
                                                juce::Colour (0xff6cf59a) };
    const int blocks = (int) (intensity * intensity * 34.0f);

    for (int i = 0; i < blocks; ++i)
    {
        g.setColour (colours[(size_t) rng.nextInt ((int) colours.size())].withAlpha (0.55f + 0.4f * rng.nextFloat()));
        g.fillRect (30 + rng.nextInt (w - 80), 10 + rng.nextInt (juce::jmax (1, reach - 20)),
                    4 + rng.nextInt (8 + (int) (40.0f * intensity)), 2 + rng.nextInt (6));
    }
}

void GlitcherEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff141416));
    g.addTransform (juce::AffineTransform::scale (scale()));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImageAt (chassis, 0, 0);

    if (stickerActive)
    {
        // temblor de la imagen completa a partir de intensidades medias
        const int jitter = visual > 0.35f ? rng.nextInt (1 + (int) (visual * 4.0f)) - (int) (visual * 2.0f) : 0;
        g.drawImageAt (stickerGlitch, stickerArea.getX() + jitter, stickerArea.getY());
    }

    paintScreen (g);

    const float amount = (float) glitchKnob.getValue();
    const auto lamp = [&g] (const juce::Image& image, juce::Point<int> at, float level)
    {
        if (level <= 0.0f)
            return;

        g.setOpacity (juce::jlimit (0.0f, 1.0f, level));
        g.drawImageAt (image, at.x - image.getWidth() / 2, at.y - image.getHeight() / 2);
        g.setOpacity (1.0f);
    };

    lamp (ledPink, pinkLed, amount > 0.0f ? 0.6f + 0.4f * visual : 0.0f);
    lamp (ledCyan, cyanLed, juce::jmin (1.0f, visual * 1.8f));
}

/** Solo forma de onda y, durante una anomalia, el corte vertical. Sin texto. */
void GlitcherEditor::paintScreen (juce::Graphics& g)
{
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (screenArea.reduced (4));

    const float left = (float) screenArea.getX() + 8.0f;
    const float step = ((float) screenArea.getWidth() - 16.0f) / (float) columns;
    const float middle = (float) screenArea.getCentreY();
    const float maxHeight = (float) screenArea.getHeight() * 0.42f;

    for (int i = 0; i < columns; ++i)
    {
        const float position = (float) i / (float) (columns - 1);
        const float half = juce::jmax (0.6f, std::sqrt (juce::jmin (1.0f, history[(size_t) i])) * maxHeight);
        const float x = left + (float) i * step;
        const auto colour = cyan.interpolatedWith (magenta, position);
        const float split = 1.0f + visual * 3.0f;

        g.setColour (cyan.withAlpha (0.45f));
        g.fillRect (x - split, middle - half, 1.6f, half * 2.0f);
        g.setColour (magenta.withAlpha (0.45f));
        g.fillRect (x + split, middle - half * 0.9f, 1.6f, half * 1.8f);
        g.setColour (colour.withAlpha (0.18f));
        g.fillRect (x - 1.5f, middle - half - 1.5f, 4.6f, half * 2.0f + 3.0f);
        g.setColour (colour.interpolatedWith (juce::Colours::white, 0.45f));
        g.fillRect (x, middle - half, 1.6f, half * 2.0f);
    }

    if (visual > 0.02f && sliceX >= 0.0f)
    {
        const float x = left + sliceX * step;
        const float alpha = juce::jlimit (0.0f, 1.0f, 0.35f + visual);

        g.setColour (cyan.withAlpha (alpha * 0.8f));
        g.fillRect (x - 2.0f, (float) screenArea.getY(), 2.0f, (float) screenArea.getHeight());
        g.setColour (magenta.withAlpha (alpha * 0.8f));
        g.fillRect (x + 2.0f, (float) screenArea.getY(), 2.0f, (float) screenArea.getHeight());
        g.setColour (juce::Colours::white.withAlpha (alpha));
        g.fillRect (x, (float) screenArea.getY(), 2.0f, (float) screenArea.getHeight());

        for (int i = 0; i < 6 + (int) (visual * 22.0f); ++i)
        {
            const float width = 6.0f + rng.nextFloat() * 55.0f * visual;
            const float y = (float) screenArea.getY() + rng.nextFloat() * (float) screenArea.getHeight();
            g.setColour ((rng.nextBool() ? cyan : magenta).withAlpha (alpha * (0.4f + 0.5f * rng.nextFloat())));
            g.fillRect (rng.nextBool() ? x - width : x + 3.0f, y, width, 1.5f + rng.nextFloat() * 2.5f);
        }
    }
}
