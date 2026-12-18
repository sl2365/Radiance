#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace radiancefx
{
// Zero-lookahead, stereo-linked loudness enhancement. Ceiling is a sample-
// peak bound on the settled, fully wet module signal (not a true-peak bound).
class Maximize
{
public:
    enum Mode { clean, density, softClip, adaptive, hardClip, count };
    using Weights = std::array<float, count>;
    struct Settings
    {
        float releaseCoefficient = 0.0f, holdSamples = -1.0f;
        float knee = 0.5f, densityAmount = 0.5f, responseTime = 100.0f;
        float adapt = 0.75f, clipMix = 1.0f;
    };

    static float releaseTuning(float milliseconds, double sampleRate) noexcept
    {
        const double ms = std::clamp(static_cast<double>(milliseconds), 10.0, 600.0);
        return static_cast<float>(1.0 - std::exp(-1.0 / (0.001 * ms * std::max(1.0, sampleRate))));
    }

    static float driveForAmount(float amount) noexcept
    {
        return std::pow(10.0f, 0.9f * std::clamp(amount, 0.0f, 1.0f));
    }

    static float ceilingGain(float decibels) noexcept
    {
        return std::pow(10.0f, std::clamp(decibels, -18.0f, 0.0f) * 0.05f);
    }

    void prepare(double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        const auto coefficient = [sr](double ms)
        { return static_cast<float>(1.0 - std::exp(-1.0 / (0.001 * ms * sr))); };
        peakRelease = releaseTuning(150.0f, sr);
        peakHold = std::max(1, static_cast<int>(std::round(sr * 0.030)));
        energyAttack = coefficient(12.0);
        energyRelease = coefficient(110.0);
        gainAttack = coefficient(20.0);
        gainRelease = coefficient(160.0);
        controlInterval = std::max(1, static_cast<int>(std::round(sr / 3000.0)));
        reset();
    }

    void reset() noexcept
    {
        cleanPeak = {};
        densityPeak = {};
        adaptivePeak = {};
        clipPeak = {};
        adaptiveEnergy = adaptiveHistory = 0.0f;
        adaptiveScale = 1.0f; adaptiveCounter = 0;
        energy = 0.0f;
        densityGain = densityTarget = 1.0f;
        controlCounter = 0;
    }

    // Return the actual applied gain for the optional measured GR display.
    float process(float& left, float& right, bool stereo, float drive,
                  float ceiling, float blend, const Settings& controls, const Weights& weights) noexcept
    {
        if (blend <= 0.0f)
            return 1.0f;

        const float release = controls.releaseCoefficient > 0.0f ? controls.releaseCoefficient : peakRelease;
        const int hold = controls.holdSamples < 0.0f ? peakHold : static_cast<int>(controls.holdSamples + 0.5f);
        const float responseScale = 100.0f / controls.responseTime;

        const float inputPeak = stereo ? std::max(std::abs(left), std::abs(right)) : std::abs(left);
        const float drivenPeak = inputPeak * drive;
        float gain = 0.0f;
        if (weights[clean] > 0.0f)
            gain += weights[clean] * cleanPeak.process(drivenPeak, ceiling, release, hold);
        else
            cleanPeak = {};

        if (weights[density] > 0.0f)
        {
            // RMS levelling precedes the safety peak limiter. The slow
            // gain state controls programme dynamics, not individual cycles.
            const float l = left * drive;
            const float r = stereo ? right * drive : l;
            const float power = 0.5f * (l * l + r * r);
            energy += (power > energy ? energyAttack : energyRelease) * responseScale * (power - energy);
            if (controlCounter <= 0)
            {
                const float rms = std::sqrt(std::max(0.0f, energy));
                // Limit only the added drive, not the original signal. This
                // makes quiet passages receive more gain, while increasing
                // AMOUNT still increases (or plateaus) steady programme gain.
                const float levelling = std::max(1.0f, rms / ((0.36f + 0.48f * (controls.densityAmount - 0.5f)) * ceiling));
                densityTarget = (1.0f + (drive - 1.0f) / levelling) / drive;
                controlCounter = controlInterval;
            }
            --controlCounter;
            densityGain += (densityTarget < densityGain ? gainAttack : gainRelease)
                * responseScale * (densityTarget - densityGain);
            gain += weights[density] * densityGain
                * densityPeak.process(drivenPeak * densityGain, ceiling, release, hold);
        }
        else
        {
            densityPeak = {};
            energy = 0.0f;
            densityGain = densityTarget = 1.0f;
            controlCounter = 0;
        }

        if (weights[adaptive] > 0.0f)
        {
            // Estimate recent peak-to-average ratio at the existing control
            // rate. Recover more quickly after isolated transients, and
            // more gradually on sustained dense material. Peak safety is
            // always instantaneous; the selected hold remains unchanged.
            const float l = left * drive, r = stereo ? right * drive : l;
            const float power = 0.5f * (l * l + r * r);
            adaptiveEnergy += (power > adaptiveEnergy ? energyAttack : energyRelease)
                * responseScale * (power - adaptiveEnergy);
            adaptiveHistory = std::max(drivenPeak,
                adaptiveHistory * (1.0f - energyRelease * responseScale));
            if (adaptiveCounter <= 0)
            {
                const float fullness = std::clamp(std::sqrt(std::max(0.0f, adaptiveEnergy))
                    / (adaptiveHistory + 0.00000001f), 0.0f, 1.0f);
                // Range approximately 0.5–3x the chosen release rate,
                // with unity for ADAPT 0%.
                const float speed = std::clamp(3.0f - 3.4f * fullness, 0.5f, 3.0f);
                adaptiveScale = 1.0f + controls.adapt * (speed - 1.0f);
                adaptiveCounter = controlInterval;
            }
            --adaptiveCounter;
            gain += weights[adaptive] * adaptivePeak.process(drivenPeak, ceiling,
                std::min(1.0f, release * adaptiveScale), hold);
        }
        else
        {
            adaptivePeak = {};
            adaptiveEnergy = adaptiveHistory = 0.0f;
            adaptiveScale = 1.0f;
            adaptiveCounter = 0;
        }

        const float clipWeight = weights[softClip] + weights[hardClip];
        if (clipWeight > 0.0f)
        {
            // Clip modes share the same hard safety knee. Their optional
            // held-limiter blend is also bounded and never blends dry audio.
            const float hardGain = drivenPeak > ceiling ? ceiling / drivenPeak : 1.0f;
            float softGain = hardGain;
            if (weights[softClip] > 0.0f && controls.knee > 0.000001f)
            {
                const float kneeHalf = 0.70f * controls.knee;
                const float start = 1.0f - kneeHalf;
                softGain = 1.0f;
                if (drivenPeak > start * ceiling)
                {
                    const float u = std::clamp((drivenPeak / ceiling - start) / (2.0f * kneeHalf), 0.0f, 1.0f);
                    const float roundedPeak = ceiling * (start + kneeHalf * (2.0f * u - u * u));
                    softGain = roundedPeak / drivenPeak;
                }
            }
            const float clipped = weights[softClip] * softGain + weights[hardClip] * hardGain;
            if (controls.clipMix >= 1.0f)
            {
                gain += clipped;
                clipPeak = {};
            }
            else
            {
                const float limited = clipPeak.process(drivenPeak, ceiling, release, hold);
                gain += controls.clipMix * clipped + (1.0f - controls.clipMix) * clipWeight * limited;
            }
        }
        else clipPeak = {};

        // Each wet mode is bounded already; this final inexpensive guard
        // also prevents float rounding in the crossfade exceeding ceiling.
        float wetGain = gain * drive;
        if (inputPeak * wetGain > ceiling)
            wetGain = ceiling / inputPeak;
        const float finalGain = blend >= 1.0f ? wetGain : 1.0f + blend * (wetGain - 1.0f);
        left *= finalGain;
        if (stereo)
            right *= finalGain;
        else
            right = left;
        return finalGain;
    }

    void process(float& left, float& right, bool stereo, float drive,
                 float ceiling, float blend, const Weights& weights) noexcept
    {
        process(left, right, stereo, drive, ceiling, blend, Settings {}, weights);
    }

private:
    struct PeakLimiter
    {
        float gain = 1.0f;
        int hold = 0;

        float process(float peak, float ceiling, float release, int holdSamples) noexcept
        {
            const float required = peak > ceiling ? ceiling / peak : 1.0f;
            if (required <= gain)
            {
                gain = required;
                if (gain < 1.0f)
                    hold = holdSamples;
            }
            // Renew the hold at nearly equal peaks too. A sampled sine can
            // have slightly different maxima in successive half-cycles;
            // requiring an exact equality would make the release ripple.
            else if (required < 1.0f && required <= gain * 1.001f)
                hold = holdSamples;
            else if (hold > 0)
                --hold;
            else
                gain = std::min(required, gain + release * (1.0f - gain));
            return gain;
        }
    };

    PeakLimiter cleanPeak, densityPeak, adaptivePeak, clipPeak;
    float adaptiveEnergy = 0.0f, adaptiveHistory = 0.0f, adaptiveScale = 1.0f;
    int adaptiveCounter = 0;
    float energy = 0.0f, densityGain = 1.0f, densityTarget = 1.0f;
    float peakRelease = 0.0f, energyAttack = 0.0f, energyRelease = 0.0f;
    float gainAttack = 0.0f, gainRelease = 0.0f;
    int peakHold = 1, controlInterval = 1, controlCounter = 0;
};
}
