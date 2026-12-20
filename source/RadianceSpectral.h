#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace radiancefx
{
// A stereo-linked six-band adaptive enhancer. Complementary one-pole
// splits reconstruct the original exactly when their gains are neutral.
// Band statistics are evaluated at ~3 kHz, not at the audio sample rate;
// the gain ramp between evaluations avoids stepped modulation.
class Spectral
{
public:
    enum Mode { balance, contrast, detail, reveal, smooth, resonance, dynamics, count };
    using Weights = std::array<float, count>;
    static constexpr std::size_t bandCount = 6;
    using Bands = std::array<float, bandCount>;
    struct Settings
    {
        float tilt = 0.0f, focus = 2.6f, width = 1.0f, range = 1.0f;
        float lift = 0.5f, cut = 0.5f, attack = 0.5f;
        float sensitivity = 0.5f, dynamicAttack = 0.5f, sustain = 0.0f, boostFloor = 0.0f;
    };
    // Convert the frequency to a position on the approximately logarithmic
    // six-band grid. The processor caches and smooths this coordinate.
    static float focusCoordinate(float hz) noexcept
    {
        return std::clamp(std::log(std::clamp(hz, 60.0f, 14580.0f) / 60.0f)
                          / std::log(3.0f), 0.0f, 5.0f);
    }

    void prepare(double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        interval = intervalForRate(sr);
        reciprocalInterval = 1.0f / static_cast<float>(interval);
        fastStep = static_cast<float>(-std::expm1(-static_cast<double>(interval) / (sr * 0.004)));
        constexpr std::array<double, bandCount - 1> crossover { 120.0, 360.0, 1080.0, 3240.0, 9720.0 };
        for (std::size_t i = 0; i < crossover.size(); ++i)
        {
            const double g = std::tan(3.141592653589793 * std::min(crossover[i], sr * 0.42) / sr);
            splitCoefficient[i] = static_cast<float>(g / (1.0 + g));
        }
        reset();
    }

    void reset() noexcept
    {
        channels = {};
        sums = fast = slow = gains = targets = gainSteps = {};
        samples = 0;
    }

    // Convert the user response time once per parameter change, rather than
    // evaluating an exponential in the real-time sample loop.
    static float responseCoefficient(float milliseconds, double sampleRate) noexcept
    {
        const auto sr = std::max(1.0, sampleRate);
        const double seconds = static_cast<double>(std::clamp(milliseconds, 10.0f, 250.0f)) * 0.001;
        return static_cast<float>(-std::expm1(-static_cast<double>(intervalForRate(sr)) / (sr * seconds)));
    }

    // Gains are common to both channels but the filter states are independent:
    // no signal crosses channels, and adaptive gain changes preserve stereo balance.
    void process(float& left, float& right, bool stereo, float amount,
                 float response, const Settings& controls, const Weights& w) noexcept
    {
        const float leftDelta = channelDelta(left, channels[0]);
        if (stereo)
        {
            const float rightDelta = channelDelta(right, channels[1]);
            right += amount * rightDelta;
        }
        left += amount * leftDelta;

        for (std::size_t i = 0; i < bandCount; ++i)
            gains[i] += gainSteps[i];
        if (++samples >= interval)
            updateControls(response, controls, w, stereo);
    }

    // Original API remains available for neutral-control regression tests.
    void process(float& left, float& right, bool stereo, float amount,
                 float response, const Weights& w) noexcept
    {
        process(left, right, stereo, amount, response, Settings {}, w);
    }

private:
    using Channel = std::array<float, bandCount - 1>;

    static int intervalForRate(double sr) noexcept
    {
        return static_cast<int>(std::clamp(std::round(sr / 3000.0), 1.0, 128.0));
    }

    float channelDelta(float input, Channel& state) noexcept
    {
        float residual = input, delta = 0.0f;
        for (std::size_t i = 0; i < state.size(); ++i)
        {
            // Trapezoidal low-pass split; the high branch is its complement.
            const float v = (residual - state[i]) * splitCoefficient[i];
            const float low = state[i] + v;
            state[i] = low + v;
            residual -= low;
            sums[i] += std::abs(low);
            delta += low * gains[i];
        }
        sums[bandCount - 1] += std::abs(residual);
        return delta + residual * gains[bandCount - 1];
    }

    void updateControls(float response, const Settings& controls, const Weights& w, bool stereo) noexcept
    {
        const float scale = reciprocalInterval * (stereo ? 0.5f : 1.0f);
        float mean = 0.0f;
        for (std::size_t i = 0; i < bandCount; ++i)
        {
            const float magnitude = sums[i] * scale;
            sums[i] = 0.0f;
            slow[i] += response * (magnitude - slow[i]);
            fast[i] += fastStep * (magnitude - fast[i]);
            mean += slow[i];
            // Snap the previous gain ramp to its target (remove accumulated
            // floating-point error by using the stored target below).
            gains[i] = targets[i];
        }
        mean *= 1.0f / static_cast<float>(bandCount);

        for (std::size_t i = 0; i < bandCount; ++i)
        {
            float delta = 0.0f;
            if (w[balance] > 0.0f || w[contrast] > 0.0f || w[reveal] > 0.0f || w[smooth] > 0.0f)
            {
                const float difference = (mean - slow[i]) / (mean + slow[i] + 0.0000001f);
                // Balance and Contrast retain their original coefficients.
                const float balanced = std::clamp(3.2f * difference, -0.76f, 2.6f);
                const float contrasted = std::clamp(-5.0f * difference, -0.72f, 3.8f);
                delta += w[balance] * (balanced > 0.0f ? balanced * (2.0f * controls.lift) : balanced);
                delta += w[contrast] * (contrasted < 0.0f ? contrasted * (2.0f * controls.cut) : contrasted);

                if (w[reveal] > 0.0f)
                {
                    // Upward-only enhancement: favour relatively weaker
                    // but active bands. A level-aware activity factor avoids
                    // a large boost of nearly silent, empty bands.
                    const float activity = slow[i] / (slow[i] + mean * 0.06f + 0.0000001f);
                    const float weak = std::max(0.0f, difference);
                    const float lift = activity * (0.45f + 4.8f * weak);
                    delta += w[reveal] * lift * (2.0f * controls.lift);
                }
                if (w[smooth] > 0.0f)
                {
                    // Downward-only dynamic restraint of dominant bands
                    // and abrupt per-band attacks, rather than rebalancing
                    // the remaining bands upwards.
                    const float dominant = std::max(0.0f, -difference);
                    const float onset = std::clamp((fast[i] - slow[i])
                        / (fast[i] + slow[i] + 0.0000001f), 0.0f, 1.0f);
                    const float cut = std::clamp(1.15f * dominant + 0.60f * onset, 0.0f, 0.90f);
                    delta -= w[smooth] * cut * (2.0f * controls.cut);
                }
            }
            if (w[detail] > 0.0f)
            {
                const float attack = std::clamp((fast[i] - slow[i]) / (slow[i] + 0.0000001f), 0.0f, 1.0f);
                const float body = 0.45f + 0.16f * static_cast<float>(i);
                delta += w[detail] * (body + (8.8f * controls.attack) * attack);
            }
            if (w[resonance] > 0.0f)
            {
                // Local prominence rather than global band balance: detect
                // broad peaks compared to their adjacent frequency bands.
                // Edge bands use the one available neighbour.
                const float neighbour = i == 0 ? slow[1]
                    : i + 1 == bandCount ? slow[i - 1]
                    : 0.5f * (slow[i - 1] + slow[i + 1]);
                const float prominence = (slow[i] - neighbour) / (slow[i] + neighbour + 0.0000001f);
                const float threshold = 0.48f - 0.43f * controls.sensitivity;
                const float excess = std::clamp((prominence - threshold) / (1.0f - threshold), 0.0f, 1.0f);
                const float activity = slow[i] / (slow[i] + mean * 0.04f + 0.0000001f);
                delta -= w[resonance] * std::min(0.95f, 1.35f * excess * activity * (2.0f * controls.cut));
            }
            if (w[dynamics] > 0.0f)
            {
                // Complementary attack/body masks for every band, with
                // independent bipolar shaping (unlike boost-only Detail).
                const float onset = std::clamp(3.0f * (fast[i] - slow[i])
                    / (fast[i] + slow[i] + 0.0000001f), 0.0f, 1.0f);
                const float activity = (fast[i] + slow[i])
                    / (fast[i] + slow[i] + mean * 0.04f + 0.0000001f);
                const float attackGain = controls.dynamicAttack * (controls.dynamicAttack < 0.0f ? 0.95f : 4.6f);
                const float sustainGain = controls.sustain * (controls.sustain < 0.0f ? 0.95f : 3.0f);
                delta += w[dynamics] * activity * (attackGain * onset + sustainGain * (1.0f - onset));
            }
            // TILT applies a broad signed tonal bias to the correction;
            // WIDTH=100% includes all six bands, otherwise FOCUS positions
            // the smoothly weighted region on the logarithmic band grid.
            if (controls.tilt != 0.0f)
            {
                const float position = 0.4f * static_cast<float>(i) - 1.0f;
                const float bias = position * controls.tilt;
                delta += bias >= 0.0f ? 1.2f * bias : 0.55f * bias;
            }
            if (controls.width < 1.0f)
            {
                const float span = 0.45f + 2.5f * controls.width;
                const float d = (static_cast<float>(i) - controls.focus) / span;
                delta *= controls.width + (1.0f - controls.width) / (1.0f + d * d);
            }
            // Optional per-band level floor restrains upward corrections
            // on very quiet material without gating or attenuating dry audio.
            // OFF (zero linear threshold) leaves the old calculation intact.
            if (controls.boostFloor > 0.0f && delta > 0.0f)
            {
                const float t = std::clamp((slow[i] - controls.boostFloor)
                    / controls.boostFloor, 0.0f, 1.0f);
                delta *= t * t * (3.0f - 2.0f * t);
            }
            // Bound the correction, not the signal itself. RANGE is a
            // maximum gain-change control rather than another wet mix.
            // At 100%, every original mode's possible target is unchanged.
            delta = std::clamp(delta, -0.95f * controls.range, 6.0f * controls.range);
            targets[i] = delta;
            gainSteps[i] = (delta - gains[i]) * reciprocalInterval;
        }
        samples = 0;
    }

    std::array<Channel, 2> channels {};
    std::array<float, bandCount - 1> splitCoefficient {};
    Bands sums {}, fast {}, slow {}, gains {}, targets {}, gainSteps {};
    int interval = 16, samples = 0;
    float reciprocalInterval = 1.0f / 16.0f, fastStep = 0.0f;
};
}
