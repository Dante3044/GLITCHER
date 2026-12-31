#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

#include "PluginProcessor.h"

/** Solo dibuja la linea indicadora: la perilla y su luz estan en el chasis. */
class IndicatorKnob final : public juce::Slider
{
public:
    explicit IndicatorKnob (juce::Image);
    void paint (juce::Graphics&) override;

private:
    juce::Image indicator;
};

class GlitcherEditor final : public juce::AudioProcessorEditor,
                             private juce::Timer
{
public:
    static constexpr int artWidth = 1296, artHeight = 704;

    explicit GlitcherEditor (GlitcherProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

    void advanceFrame();   // un fotograma de animacion

private:
    void timerCallback() override       { advanceFrame(); }
    void paintScreen (juce::Graphics&);
    void renderStickerGlitch();
    float scale() const                 { return (float) getWidth() / (float) artWidth; }

    GlitcherProcessor& processor;
    juce::Image chassis, ledPink, ledCyan;
    juce::Image stickerSource, stickerGlitch;
    IndicatorKnob glitchKnob, randomKnob;
    juce::AudioProcessorValueTreeState::SliderAttachment glitchAttachment, randomAttachment;

    static constexpr int columns = 140;
    std::array<float, columns> history {};
    std::array<float, 64> incoming {};

    juce::Random rng;
    float visual = 0.0f, burst = 0.0f, sliceX = -1.0f;
    int lastEventCount = 0, pending = 0, holdFrames = 0;
    bool stickerActive = false;
    float pendingPeak = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlitcherEditor)
};
