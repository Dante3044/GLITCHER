#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <vector>

/*  Motor de glitch estructural. Todo se reserva en prepare(); process() no asigna memoria.

    Capas: (1) anomalias programadas sobre un buffer circular (stutter, reversa, saltos,
    cortes, sample&hold, colapso de peine), (2) retardo mutante estereo cuyos tiempos saltan
    en cada anomalia, (3) bloqueo de DC y recorte suave de salida.                          */
class GlitchEngine
{
public:
    enum class Event { none, stutter, reverse, jump, drops, crush, comb };

    struct Transport
    {
        double bpm = 120.0;
        double ppq = 0.0;
        bool hasPpq = false;
        bool playing = false;
    };

    void prepare (double sampleRate);
    void reset();
    void process (juce::AudioBuffer<float>&, float glitch, float random, const Transport&) noexcept;

    float getPulse() const noexcept         { return pulse; }        // 0..1: intensidad de la anomalia actual
    Event getEvent() const noexcept         { return event; }
    int getEventCount() const noexcept      { return eventCount; }

private:
    void schedule (float random) noexcept;
    void startEvent (float amount, float random, double samplesPerBeat) noexcept;
    float readRing (int channel, double position) const noexcept;
    float eventSample (int channel, float input) noexcept;
    void advanceEvent() noexcept;

    double fs = 48000.0;
    juce::Random rng;

    std::array<std::vector<float>, 2> ring, echo, comb;
    int ringSize = 1, echoSize = 1, combSize = 1;
    int writePos = 0, echoPos = 0, combPos = 0;

    // reloj
    double beats = 0.0, nextTrigger = 1.0, expectedPpq = 0.0;

    // anomalia en curso
    Event event = Event::none;
    int eventLength = 0, eventPos = 0, fade = 64, eventCount = 0;
    double anchor = 0.0, readOffset = 0.0, loopPos = 0.0, loopLength = 1000.0, pitch = 1.0;
    int repeat = 0, pitchPattern = 0, dropLeft = 0, holdCount = 0, holdLength = 8;
    bool dropMuted = false, ratchet = false;
    float dropGain = 1.0f, combDelay = 100.0f, combSweep = 0.0f, depth = 0.0f;
    std::array<float, 2> held {};

    // retardo mutante
    std::array<double, 2> echoTime { 600.0, 900.0 }, echoTarget { 600.0, 900.0 };
    float echoMix = 1.0f;
    std::array<float, 2> echoLow {};

    std::array<float, 2> dcIn {}, dcOut {};
    float dcCoeff = 0.995f, engage = 0.0f, fastEnv = 0.0f, slowEnv = 0.0f, pulse = 0.0f;
    juce::SmoothedValue<float> amountSmoothed;
};
