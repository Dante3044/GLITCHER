#include "GlitchEngine.h"

#include <algorithm>
#include <cmath>

namespace
{
inline float softClip (float x) noexcept
{
    constexpr float knee = 0.8f, ceiling = 0.98f;
    const float a = std::abs (x);
    return a <= knee ? x : std::copysign (knee + (ceiling - knee) * std::tanh ((a - knee) / (ceiling - knee)), x);
}

// escalones de semitonos por repeticion
constexpr std::array<std::array<int, 8>, 5> patterns
{{
    { 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 2, 4, 5, 7, 9, 11, 12 },
    { 0, -2, -4, -5, -7, -9, -10, -12 },
    { 0, 12, 0, 12, 7, 12, 0, -12 },
    { 0, 0, 7, 7, -5, -5, 12, 12 }
}};
}

void GlitchEngine::prepare (double sampleRate)
{
    fs = sampleRate;
    ringSize = (int) (fs * 8.0);
    echoSize = (int) (fs * 0.6);
    combSize = (int) (fs * 0.05);

    for (size_t ch = 0; ch < 2; ++ch)
    {
        ring[ch].assign ((size_t) ringSize, 0.0f);
        echo[ch].assign ((size_t) echoSize, 0.0f);
        comb[ch].assign ((size_t) combSize, 0.0f);
    }

    dcCoeff = (float) std::exp (-juce::MathConstants<double>::twoPi * 12.0 / fs);
    amountSmoothed.reset (fs, 0.04);
    reset();
}

void GlitchEngine::reset()
{
    for (size_t ch = 0; ch < 2; ++ch)
    {
        std::fill (ring[ch].begin(), ring[ch].end(), 0.0f);
        std::fill (echo[ch].begin(), echo[ch].end(), 0.0f);
        std::fill (comb[ch].begin(), comb[ch].end(), 0.0f);
    }

    writePos = echoPos = combPos = 0;
    event = Event::none;
    eventPos = eventLength = eventCount = 0;
    beats = expectedPpq = 0.0;
    nextTrigger = 0.5;
    echoLow = dcIn = dcOut = held = {};
    engage = fastEnv = slowEnv = pulse = 0.0f;
    amountSmoothed.setCurrentAndTargetValue (0.0f);
}

void GlitchEngine::schedule (float random) noexcept
{
    // Intervalo medio: 3 pulsos en Min, ~0.9 a la mitad, 0.25 en Max
    double interval = 3.0 * std::pow (1.0 / 12.0, (double) random);
    interval *= 1.0 + (rng.nextDouble() * 2.0 - 1.0) * (0.1 + 0.5 * random);

    if (rng.nextFloat() < 0.6f * random * random)     // encadenado caotico
        interval = 0.125;

    const double grid = random > 0.6f ? 0.125 : 0.25;
    nextTrigger = std::ceil ((beats + juce::jmax (grid, interval)) / grid) * grid;
}

float GlitchEngine::readRing (int channel, double position) const noexcept
{
    position -= std::floor (position / ringSize) * ringSize;
    const int i = juce::jmin ((int) position, ringSize - 1);
    const float frac = (float) (position - i);
    const auto& r = ring[(size_t) channel];
    return r[(size_t) i] + frac * (r[(size_t) ((i + 1) % ringSize)] - r[(size_t) i]);
}

void GlitchEngine::startEvent (float amount, float random, double samplesPerBeat) noexcept
{
    ++eventCount;

    // A poco RANDOM dominan stutter y cortes; al subir aparece toda la paleta
    const std::array<float, 6> weights { 1.0f, 0.25f + 0.55f * random, 0.15f + 0.7f * random,
                                         0.6f, 0.2f + 0.55f * random, 0.15f + 0.6f * random };
    float total = 0.0f;
    for (float w : weights)
        total += w;

    float pick = rng.nextFloat() * total;
    int index = 0;
    while (index < 5 && pick >= weights[(size_t) index])
        pick -= weights[(size_t) index++];

    event = static_cast<Event> (index + 1);

    constexpr std::array<double, 4> lengths { 0.5, 0.75, 1.0, 1.5 };
    const double length = lengths[(size_t) rng.nextInt (4)] * (0.4 + 0.6 * amount) * (1.0 - 0.45 * random);
    eventLength = juce::jlimit ((int) (0.05 * fs), (int) (2.5 * fs), (int) (length * samplesPerBeat));
    eventPos = 0;
    depth = juce::jlimit (0.0f, 1.0f, 0.3f + 0.85f * amount);

    // microfundido: muy corto si el material es percusivo
    fade = (int) (fs * (fastEnv > slowEnv * 1.8f ? 0.0012 : 0.005));

    anchor = (double) writePos;
    constexpr std::array<double, 4> divisions { 0.5, 0.25, 0.125, 0.0625 };
    loopLength = juce::jlimit (0.008 * fs, 1.5 * fs, samplesPerBeat * divisions[(size_t) rng.nextInt (random > 0.4f ? 4 : 3)]);
    loopPos = 0.0;
    repeat = 0;
    ratchet = rng.nextFloat() < 0.25f + 0.4f * random;
    pitchPattern = rng.nextFloat() < 0.35f + 0.5f * random ? 1 + rng.nextInt (4) : 0;
    pitch = 1.0;
    readOffset = samplesPerBeat * (double) (1 + rng.nextInt (4)) * 0.5;
    dropLeft = 0;
    dropMuted = false;
    dropGain = 1.0f;
    holdCount = 0;
    holdLength = 4 + (int) ((double) (rng.nextInt (30) + 6) * amount * fs / 48000.0);
    combDelay = (float) (fs * (0.0015 + 0.006 * rng.nextDouble()));
    combSweep = (float) ((rng.nextBool() ? 1.0 : -1.0) * fs * 0.004 / juce::jmax (1, eventLength));

    // los tiempos del retardo mutante saltan: desfase L/R
    for (size_t ch = 0; ch < 2; ++ch)
    {
        echoTime[ch] = echoTarget[ch];
        echoTarget[ch] = fs * (0.004 + 0.09 * rng.nextDouble() * (ch == 0 ? 1.0 : 1.7));
    }
    echoMix = 0.0f;
}

float GlitchEngine::eventSample (int channel, float input) noexcept
{
    const auto ch = (size_t) channel;

    switch (event)
    {
        case Event::stutter:
        {
            // ventana corta en cada repeticion para empalmar sin chasquidos
            const double edge = juce::jmin ((double) fade, loopLength * 0.2);
            const double readPos = std::fmod (loopPos * pitch, loopLength);
            const double remaining = juce::jmin (loopLength - loopPos, loopLength - readPos);
            const float window = (float) juce::jlimit (0.0, 1.0, juce::jmin (loopPos, readPos, remaining) / edge);
            return readRing (channel, anchor - loopLength + readPos) * window;
        }

        case Event::reverse:
            return readRing (channel, anchor - 1.0 - (double) eventPos * (ratchet ? 1.5 : 1.0));

        case Event::jump:   // lectura de un punto anterior, con un segundo salto a mitad
        {
            const double offset = eventPos > eventLength / 2 ? readOffset * 0.5 : readOffset;
            const int half = eventLength / 2;
            const float dip = juce::jlimit (0.0f, 1.0f, (float) std::abs (eventPos - half) / (float) fade);
            return readRing (channel, (double) writePos - offset) * dip;
        }

        case Event::drops:
            return input * dropGain;

        case Event::crush:  // sample & hold asimetrico: los semiciclos se tratan distinto
        {
            const int length = holdLength * (channel + 2) / 2;
            if (holdCount % length == 0 || (input > 0.0f && holdCount % juce::jmax (1, length / 3) == 0))
                held[ch] = std::round (input * 24.0f) / 24.0f;
            return held[ch];
        }

        case Event::comb:
        {
            const double delay = juce::jlimit (8.0, (double) combSize - 4.0,
                                               (double) combDelay * (1.0 + 0.13 * channel));
            double pos = (double) combPos - delay;
            if (pos < 0.0)
                pos += combSize;

            const int i = (int) pos;
            const float frac = (float) (pos - i);
            const float d = comb[ch][(size_t) i] + frac * (comb[ch][(size_t) ((i + 1) % combSize)] - comb[ch][(size_t) i]);
            const float y = input * 0.5f + d * 0.82f;
            comb[ch][(size_t) combPos] = std::tanh (y);
            return y * 0.8f;
        }

        case Event::none:
            break;
    }

    return input;
}

void GlitchEngine::advanceEvent() noexcept
{
    if (event == Event::stutter)
    {
        loopPos += 1.0;

        if (loopPos >= loopLength)
        {
            loopPos = 0.0;
            ++repeat;
            pitch = std::pow (2.0, patterns[(size_t) pitchPattern][(size_t) (repeat % 8)] / 12.0);

            if (ratchet && repeat % 2 == 0)
                loopLength = juce::jmax (0.008 * fs, loopLength * 0.5);
        }
    }
    else if (event == Event::drops)
    {
        if (--dropLeft <= 0)
        {
            dropMuted = ! dropMuted;
            dropLeft = (int) (fs * (0.008 + rng.nextDouble() * (dropMuted ? 0.06 : 0.035)));
        }

        const float step = 1.0f / (float) juce::jmax (1.0, fs * 0.0015);
        dropGain = juce::jlimit (0.0f, 1.0f, dropGain + (dropMuted ? -step : step));
    }
    else if (event == Event::crush)
    {
        ++holdCount;
    }
    else if (event == Event::comb)
    {
        combDelay += combSweep;
    }

    if (++eventPos >= eventLength)
        event = Event::none;
}

void GlitchEngine::process (juce::AudioBuffer<float>& buffer, float glitch, float random,
                            const Transport& transport) noexcept
{
    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0 || ringSize <= 1)
        return;

    const double bpm = juce::jlimit (40.0, 300.0, transport.bpm);
    const double samplesPerBeat = fs * 60.0 / bpm;

    if (transport.playing && transport.hasPpq)
    {
        if (std::abs (transport.ppq - expectedPpq) > 0.25)     // bucle o salto
            nextTrigger = std::ceil (transport.ppq * 4.0) / 4.0;

        beats = transport.ppq;
    }

    glitch = juce::jlimit (0.0f, 1.0f, glitch);
    random = juce::jlimit (0.0f, 1.0f, random);
    const bool wasOff = amountSmoothed.getTargetValue() <= 0.0f;
    amountSmoothed.setTargetValue (glitch > 0.0005f ? std::pow (glitch, 0.65f) : 0.0f);

    if (wasOff && glitch > 0.0005f)                             // respuesta inmediata al subir
        nextTrigger = std::ceil (beats * 4.0) / 4.0 + 0.25;

    for (int n = 0; n < buffer.getNumSamples(); ++n)
    {
        const float amount = amountSmoothed.getNextValue();
        std::array<float, 2> input {};

        for (int ch = 0; ch < channels; ++ch)
        {
            input[(size_t) ch] = buffer.getSample (ch, n);
            ring[(size_t) ch][(size_t) writePos] = input[(size_t) ch];
        }

        const float level = std::abs (input[0]);
        fastEnv += (level - fastEnv) * 0.02f;
        slowEnv += (level - slowEnv) * 0.0007f;

        if (amount > 0.0f && beats >= nextTrigger)
        {
            if (event == Event::none)
                startEvent (amount, random, samplesPerBeat);

            schedule (random);
        }

        // envolvente de la anomalia: entrada y regreso brusco pero sin chasquido
        float envelope = 0.0f;
        if (event != Event::none)
            envelope = juce::jlimit (0.0f, 1.0f, (float) juce::jmin (eventPos, eventLength - eventPos) / (float) fade);

        const float wetGain = juce::jmin (1.0f, amount * 8.0f);
        engage = wetGain;
        echoMix = juce::jmin (1.0f, echoMix + 1.0f / (float) (fs * 0.008));

        for (int ch = 0; ch < channels; ++ch)
        {
            const auto c = (size_t) ch;
            const float in = input[c];
            float y = in;

            if (event != Event::none)
                y += (eventSample (ch, in) - in) * envelope * depth;

            // retardo mutante con realimentacion filtrada
            const auto readEcho = [this, c] (double time)
            {
                int pos = echoPos - (int) time;
                if (pos < 0)
                    pos += echoSize;
                return echo[c][(size_t) juce::jlimit (0, echoSize - 1, pos)];
            };

            const float tail = readEcho (echoTime[c]) * (1.0f - echoMix) + readEcho (echoTarget[c]) * echoMix;
            echoLow[c] += 0.35f * (tail - echoLow[c]);
            const float send = y * (0.15f + 0.85f * envelope);
            echo[c][(size_t) echoPos] = std::tanh (send * amount + echoLow[c] * (0.35f + 0.3f * amount));
            y += echoLow[c] * amount * 0.45f;

            const float blocked = y - dcIn[c] + dcCoeff * dcOut[c];
            dcIn[c] = y;
            dcOut[c] = blocked;

            // con GLITCH en 0 la salida es identica a la entrada
            buffer.setSample (ch, n, engage <= 0.0f ? in : in + engage * (softClip (blocked) - in));
        }

        pulse = envelope * amount;

        if (event != Event::none)
            advanceEvent();

        writePos = (writePos + 1) % ringSize;
        echoPos = (echoPos + 1) % echoSize;
        combPos = (combPos + 1) % combSize;
        beats += 1.0 / samplesPerBeat;
    }

    expectedPpq = beats;
}
