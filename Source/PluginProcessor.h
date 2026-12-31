#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

#include "Dsp/GlitchEngine.h"

namespace ids
{
inline constexpr auto glitch = "glitch";
inline constexpr auto random = "random";
}

class GlitcherProcessor final : public juce::AudioProcessor
{
public:
    GlitcherProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override                               { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }
    const juce::String getName() const override         { return "GLITCHER"; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 2.0; }
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Lectura desde la interfaz (unico consumidor). Devuelve cuantos puntos copio.
    int readWaveform (float* destination, int maximum) noexcept;
    float getPulse() const noexcept         { return pulse.load(); }
    int getEventCount() const noexcept      { return eventCount.load(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::atomic<float>* glitchValue = nullptr;
    std::atomic<float>* randomValue = nullptr;
    GlitchEngine engine;

    static constexpr int fifoSize = 2048;
    juce::AbstractFifo fifo { fifoSize };
    std::array<float, fifoSize> fifoData {};
    std::atomic<float> pulse { 0.0f };
    std::atomic<int> eventCount { 0 };
    int samplesPerPoint = 256, pointSamples = 0;
    float pointPeak = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlitcherProcessor)
};
