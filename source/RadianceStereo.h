#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace radiancefx
{
// Mid/side width and frequency-selective spatial enhancement. All changes
// are applied with opposite polarity to L/R, preserving the original mono sum.
class Stereo
{
public:
    enum Mode { fullBand, highBand, lowBand, spatial, focus, dynamic, count };
    using Weights = std::array<float, count>;
    struct Settings
    {
        float lowCutCoefficient = 0.0f, guard = 0.0f, responseCoefficient = 0.0f;
        float focusQ = 0.71f, diffusion = 0.5f, spread = 0.5f, target = 0.5f;
    };
    static float lowCutTuning(float frequency, double sampleRate) noexcept
    {
        if (frequency <= 0.0f) return 0.0f;
        const double sr = std::max(1.0, sampleRate);
        const double g = std::tan(3.141592653589793 * std::min(static_cast<double>(std::clamp(frequency, 1.0f, 600.0f)), sr * 0.42) / sr);
        return static_cast<float>(g / (1.0 + g));
    }
    static float responseTuning(float milliseconds, double sampleRate) noexcept
    {
        return static_cast<float>(-std::expm1(-1000.0 / (std::max(1.0, sampleRate) * std::clamp(milliseconds, 10.0f, 250.0f))));
    }

    void prepare(double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        defaultResponse = responseTuning(65.0f, sr);
        diffuseA.prepare(sr, 0.0027);
        diffuseB.prepare(sr, 0.0053);
        reset();
    }

    void reset() noexcept
    {
        sideLow = midLow = deltaLow = focusIC1 = focusIC2 = midEnvelope = sideEnvelope = 0.0f;
        if (spatialRunning)
        {
            diffuseA.clear();
            diffuseB.clear();
            spatialRunning = false;
        }
    }

    static float tuning(float frequency, double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        const double hz = std::min(static_cast<double>(std::clamp(frequency, 40.0f, 4000.0f)), sr * 0.42);
        const double g = std::tan(3.141592653589793 * hz / sr);
        return static_cast<float>(g / (1.0 + g));
    }

    void process(float& left, float& right, float width, float coefficient,
                 const Settings& controls, const Weights& weights) noexcept
    {
        if (width == 0.0f)
            return;

        const float side = 0.5f * (left - right);
        const float amount = width > 0.0f ? 3.0f * width : width;
        const bool spatialPositive = weights[spatial] > 0.0f && width > 0.0f;
        float low = 0.0f, high = 0.0f;
        // A single complementary crossover is shared by the band modes.
        // Full Band needs no filter or delay.
        if (weights[highBand] > 0.0f || weights[lowBand] > 0.0f || spatialPositive)
        {
            low = lowpass(side, sideLow, coefficient);
            high = side - low;
        }
        else
        {
            sideLow = 0.0f;
        }

        float delta = amount * (weights[fullBand] * side
            + weights[highBand] * high + weights[lowBand] * low);

        // A normalized bandpass peaks at unity at FREQ for any Q.
        // Filter only the side signal; the dry and mid paths remain untouched.
        if (weights[focus] > 0.0f)
        {
            const float g = coefficient / std::max(0.000001f, 1.0f - coefficient);
            const float k = 1.0f / controls.focusQ;
            const float a = 1.0f / (1.0f + g * (g + k));
            const float v3 = side - focusIC2;
            const float band = a * (focusIC1 + g * v3);
            const float lp = focusIC2 + g * band;
            focusIC1 = 2.0f * band - focusIC1;
            focusIC2 = 2.0f * lp - focusIC2;
            delta += amount * weights[focus] * k * band;
        }
        else focusIC1 = focusIC2 = 0.0f;

        // Use relative envelopes rather than a fixed level threshold.
        // Adaptive narrowing follows existing stereo activity; widening
        // backs off on already-wide material without synthesizing stereo.
        float sideRatio = 0.0f;
        if (weights[dynamic] > 0.0f || (controls.guard > 0.0f && width > 0.0f))
        {
            const float response = controls.responseCoefficient > 0.0f ? controls.responseCoefficient : defaultResponse;
            const float mid = 0.5f * (left + right);
            midEnvelope += response * (std::abs(mid) - midEnvelope);
            sideEnvelope += response * (std::abs(side) - sideEnvelope);
            sideRatio = sideEnvelope / (midEnvelope + sideEnvelope + 0.000000001f);
        }
        else midEnvelope = sideEnvelope = 0.0f;
        if (weights[dynamic] > 0.0f)
        {
            const float target = 0.15f + 0.65f * controls.target;
            const float adaptation = width > 0.0f
                ? std::clamp(1.25f * (1.0f - sideRatio / target), 0.10f, 1.0f)
                : std::clamp(sideRatio / target, 0.15f, 1.0f);
            delta += weights[dynamic] * amount * adaptation * side;
        }

        if (spatialPositive)
        {
            const float mid = 0.5f * (left + right);
            const float midHigh = mid - lowpass(mid, midLow, coefficient);
            // A short pure delay followed by an allpass diffuses the side
            // without an immediate correlated feedthrough that biases the image.
            // The dry/mid path itself is never delayed.
            const float decorrelated = diffuseB.process(diffuseA.process(midHigh, 0.0f), -0.84f * controls.diffusion);
            delta += weights[spatial] * width * (1.8f * high + 1.60f * controls.spread * decorrelated);
            spatialRunning = true;
        }
        else
        {
            if (weights[spatial] > 0.0f)
                delta += weights[spatial] * width * side;
            if (spatialRunning)
            {
                diffuseA.clear();
                diffuseB.clear();
                midLow = 0.0f;
                spatialRunning = false;
            }
        }

        // Guard restrains the added widening only; it never changes the
        // original side or interferes with a negative width setting.
        if (width > 0.0f && controls.guard > 0.0f)
        {
            const float risk = std::clamp((sideRatio - 0.20f) / 0.45f, 0.0f, 1.0f);
            delta *= 1.0f - controls.guard * risk;
        }
        // Bass protection affects only the width modification. Zero is
        // precisely the original processing, including spatial mode.
        if (controls.lowCutCoefficient > 0.0f)
        {
            // Keep the filter memory independent of width so fading to
            // neutral cannot leave a low-frequency modification behind.
            const float normalized = delta / width;
            delta = width * (normalized - lowpass(normalized, deltaLow, controls.lowCutCoefficient));
        }
        else deltaLow = 0.0f;

        left += delta;
        right -= delta;
    }

    void process(float& left, float& right, float width, float coefficient,
                 const Weights& weights) noexcept
    {
        process(left, right, width, coefficient, Settings {}, weights);
    }

private:
    static float lowpass(float input, float& state, float coefficient) noexcept
    {
        // TPT one-pole split stable throughout smoothed cutoff sweeps.
        const float v = (input - state) * coefficient;
        const float low = state + v;
        state = low + v;
        return low;
    }

    struct Diffuser
    {
        static constexpr std::size_t capacity = 4096;
        std::array<float, capacity> buffer {};
        std::size_t length = 1, index = 0;

        void prepare(double sr, double seconds) noexcept
        {
            length = static_cast<std::size_t>(std::clamp(std::round(sr * seconds),
                1.0, static_cast<double>(capacity)));
            clear();
        }

        void clear() noexcept
        {
            std::fill_n(buffer.begin(), length, 0.0f);
            index = 0;
        }

        float process(float input, float feedback) noexcept
        {
            const float delayed = buffer[index];
            const float output = delayed - feedback * input;
            buffer[index] = input + feedback * output;
            if (++index == length) index = 0;
            return output;
        }
    };

    float sideLow = 0.0f, midLow = 0.0f, deltaLow = 0.0f;
    float focusIC1 = 0.0f, focusIC2 = 0.0f, midEnvelope = 0.0f, sideEnvelope = 0.0f;
    float defaultResponse = 0.0f;
    Diffuser diffuseA, diffuseB;
    bool spatialRunning = false;
};
}
