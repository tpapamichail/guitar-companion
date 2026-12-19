#pragma once

#include <optional>
#include <string>
#include <vector>

namespace gc::studio
{
struct DetectedPitch
{
    double frequency = 0;
    /** 0…1 periodicity (1 = perfectly periodic). */
    double clarity = 0;
};

/** YIN fundamental-frequency estimation (de Cheveigné & Kawahara, 2002),
    tuned for guitar: 60 Hz – 1.4 kHz. Robust to a weak fundamental, which is
    typical of the low strings. Allocates; run it off the audio thread. */
class PitchDetector
{
public:
    static constexpr double minFrequency = 60.0, maxFrequency = 1400.0;
    static constexpr float threshold = 0.12f;
    static constexpr float acceptance = 0.25f;

    static std::optional<DetectedPitch> detect (const float* samples, int count, double sampleRate);
};

/** A detected frequency expressed as the nearest note and the offset in cents. */
struct TunerReading
{
    /** The A4 reference the app offers. */
    static constexpr double minReference = 430, maxReference = 450, defaultReference = 440;
    static double clampReference (double reference);

    double frequency = 0;
    double reference = defaultReference;
    int midiNote = 0;
    double cents = 0;

    explicit TunerReading (double frequency, double reference = defaultReference);

    std::string noteName() const;
    int octave() const;
    /** Guitar string number (1 = high E … 6 = low E) closest in standard tuning. */
    int nearestStandardString() const;
};

/** Buffers live input and analyses the latest window every `hop` samples. */
class TunerStream
{
public:
    struct Update
    {
        std::optional<DetectedPitch> pitch;
        /** Peak level of the window (1 = full scale). */
        float peak = 0;
        bool isClipping() const { return peak >= 0.99f; }
    };

    explicit TunerStream (double sampleRate, int window = 4096, int hop = 2048);

    std::vector<Update> feed (const float* samples, int count);

    double sampleRate() const { return rate; }

private:
    double rate;
    int window;
    int hop;
    std::vector<float> ring;
    int filled = 0;
    int writeIndex = 0;
    int sinceLast = 0;
    std::vector<float> analysis;
};
} // namespace gc::studio
