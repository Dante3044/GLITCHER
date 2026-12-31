#include "PluginProcessor.h"
#include "PluginEditor.h"

GlitcherProcessor::GlitcherProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GLITCHER", createLayout())
{
    glitchValue = apvts.getRawParameterValue (ids::glitch);
    randomValue = apvts.getRawParameterValue (ids::random);
}

juce::AudioProcessorValueTreeState::ParameterLayout GlitcherProcessor::createLayout()
{
    const auto percent = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })
        .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue() / 100.0f; });
    const juce::NormalisableRange<float> unit (0.0f, 1.0f);

    return { std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids::glitch, 1 }, "Glitch", unit, 0.0f, percent),
             std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids::random, 1 }, "Random", unit, 0.0f, percent) };
}

void GlitcherProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    samplesPerPoint = juce::jmax (1, (int) (sampleRate / 200.0));
    pointSamples = 0;
    pointPeak = 0.0f;
}

bool GlitcherProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
        && out == layouts.getMainInputChannelSet();
}

void GlitcherProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    GlitchEngine::Transport transport;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            transport.playing = position->getIsPlaying();

            if (const auto bpm = position->getBpm())
                transport.bpm = *bpm;

            if (const auto ppq = position->getPpqPosition())
            {
                transport.ppq = *ppq;
                transport.hasPpq = true;
            }
        }

    engine.process (buffer, glitchValue->load(), randomValue->load(), transport);

    pulse.store (engine.getPulse());
    eventCount.store (engine.getEventCount());

    if (buffer.getNumChannels() == 0)
        return;

    const float* data = buffer.getReadPointer (0);
    for (int n = 0; n < buffer.getNumSamples(); ++n)
    {
        pointPeak = juce::jmax (pointPeak, std::abs (data[n]));

        if (++pointSamples >= samplesPerPoint)
        {
            const auto scope = fifo.write (juce::jmin (1, fifo.getFreeSpace()));
            if (scope.blockSize1 > 0)
                fifoData[(size_t) scope.startIndex1] = pointPeak;

            pointSamples = 0;
            pointPeak = 0.0f;
        }
    }
}

int GlitcherProcessor::readWaveform (float* destination, int maximum) noexcept
{
    const auto scope = fifo.read (juce::jmin (maximum, fifo.getNumReady()));
    std::copy_n (fifoData.begin() + scope.startIndex1, scope.blockSize1, destination);
    std::copy_n (fifoData.begin() + scope.startIndex2, scope.blockSize2, destination + scope.blockSize1);
    return scope.blockSize1 + scope.blockSize2;
}

juce::AudioProcessorEditor* GlitcherProcessor::createEditor()
{
    return new GlitcherEditor (*this);
}

void GlitcherProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void GlitcherProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GlitcherProcessor();
}
