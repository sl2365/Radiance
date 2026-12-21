#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "RadianceKickQuality.h"

namespace radiancefx
{
// Zero-latency linked dynamics and peak shaping for kick material.
// The band split is complementary: unchanged gains reconstruct the input.
class KickEnhance
{
public:
    struct Settings
    {
        float pressure = 0.0f, comp = 0.0f, punch = 0.0f, clip = 0.0f, width = 0.0f;
    };

    void prepare(double sampleRate, int qualityChoice = 0) noexcept
    {
        rate = std::max(1000.0, sampleRate);
        quality.prepare(rate, qualityChoice);
        lowPole = pole(130.0f);
        highPole = pole(2200.0f);
        sidePole = pole(160.0f);
        bandAttack = time(3.0f);
        bandRelease = time(65.0f);
        compAttack = time(6.0f);
        compRelease = time(90.0f);
        punchFast = time(1.5f);
        punchSlow = time(28.0f);
        reset();
    }

    void reset() noexcept
    {
        quality.reset();
        low = {}; upper = {};
        bandEnv = {};
        overall = fast = slow = sideLow = 0.0f;
    }

    // A local unipolar blend; at the endpoints preserve exact dry/full wet.
    static float mix(float dry, float wet, float amount) noexcept
    {
        if (amount <= 0.0f) return dry;
        if (amount >= 1.0f) return wet;
        return dry + amount * (wet - dry);
    }

    void setQuality(int choice, bool active) noexcept { quality.setChoice(choice, active); }
    void process(float& l, float& r, bool stereo, const Settings& s) noexcept
    {
        // Track filters/envelopes while Enhance is active, even for controls
        // currently at zero, so automation can introduce them smoothly.
        std::array<float, 3> bandsL {}, bandsR {};
        split(l, 0, bandsL);
        if (stereo) split(r, 1, bandsR); else bandsR = bandsL;
        constexpr std::array<float, 3> thresholds { 0.12f, 0.045f, 0.025f };
        for (std::size_t i = 0; i < bandEnv.size(); ++i)
        {
            const float peak = std::max(std::abs(bandsL[i]), std::abs(bandsR[i]));
            follow(bandEnv[i], peak, bandAttack, bandRelease);
            if (s.pressure > 0.0f)
            {
                const float g = dynamicsGain(bandEnv[i], thresholds[i], 1.0f, 0.28f, s.pressure);
                l += (g - 1.0f) * bandsL[i];
                if (stereo) r += (g - 1.0f) * bandsR[i];
            }
        }
        if (!stereo) r = l;
        const float peak = std::max(std::abs(l), std::abs(r));
        follow(overall, peak, compAttack, compRelease);
        // Separate transient detector: fast and slower envelopes of the same
        // signal before broadband compression, linked between channels.
        follow(fast, peak, punchFast, bandRelease);
        follow(slow, peak, punchSlow, bandRelease);
        if (s.comp > 0.0f)
        {
            const float gain = dynamicsGain(overall, 0.12f, 0.85f, 0.42f, s.comp);
            l *= gain; r *= gain;
        }
        if (s.punch > 0.0f)
        {
            const float onset = std::clamp((fast - slow) / (fast + 0.008f), 0.0f, 1.0f);
            // No gain on sustained tones once the envelopes converge.
            const float gain = 1.0f + 1.65f * s.punch * onset * onset;
            l *= gain; r *= gain;
        }
        if (stereo)
        {
            const float side = 0.5f * (l - r);
            const float protectedSide = lowpass(sideLow, side, sidePole);
            if (s.width != 0.0f)
            {
                // Negative narrows all bands (full negative is mono).
                // Positive widens existing side above the bass region only.
                const float delta = s.width * (s.width < 0.0f ? side : side - protectedSide);
                l += delta; r -= delta;
            }
        }
        // Clip after all dynamics and width. No nonlinear processing at zero.
        quality.beginFrame(s.clip > 0.0f);
        if (s.clip > 0.0f)
        {
            const auto processClip = [&](float x, int channel)
            {
                if (quality.native()) return clipped(x, s.clip);
                const float wet = quality.shaped(x, channel, [&](float sample) noexcept
                    { return clipCurve(sample, s.clip); });
                return mix(x, wet, std::min(1.0f, 10.0f * s.clip));
            };
            l = processClip(l, 0);
            r = stereo ? processClip(r, 1) : l;
        }
        if (!stereo) r = l;
    }

private:
    harmonic::KickQuality quality;
    double rate = 48000.0;
    float lowPole = 0.0f, highPole = 0.0f, sidePole = 0.0f;
    float bandAttack = 0.0f, bandRelease = 0.0f, compAttack = 0.0f, compRelease = 0.0f;
    float punchFast = 0.0f, punchSlow = 0.0f;
    std::array<float, 2> low {}, upper {};
    std::array<float, 3> bandEnv {};
    float overall = 0.0f, fast = 0.0f, slow = 0.0f, sideLow = 0.0f;

    float pole(float hz) const noexcept
    {
        return static_cast<float>(1.0 - std::exp(-6.283185307179586 * std::min<double>(hz, rate * 0.45) / rate));
    }
    float time(float ms) const noexcept
    {
        return static_cast<float>(1.0 - std::exp(-1000.0 / (ms * rate)));
    }
    static float lowpass(float& state, float x, float coefficient) noexcept
    {
        state += coefficient * (x - state);
        if (std::abs(state) < 1.0e-20f) state = 0.0f;
        return state;
    }
    static void follow(float& env, float x, float attack, float release) noexcept
    {
        lowpass(env, x, x > env ? attack : release);
    }
    void split(float x, std::size_t channel, std::array<float, 3>& bands) noexcept
    {
        const float lo = lowpass(low[channel], x, lowPole);
        const float hiSplit = lowpass(upper[channel], x, highPole);
        bands = { lo, hiSplit - lo, x - hiSplit };
    }
    static float dynamicsGain(float env, float threshold, float ratio, float makeup, float amount) noexcept
    {
        // A smooth progressive compression curve, with bounded makeup.
        const float over = std::max(0.0f, env / threshold - 1.0f);
        const float target = (1.0f + makeup) / std::sqrt(1.0f + ratio * over);
        return 1.0f + amount * (target - 1.0f);
    }
    static float clipCurve(float x, float amount) noexcept
    {
        const float ceiling = 1.0f - 0.80f * amount;
        const float knee = 0.15f * ceiling;
        const float a = std::abs(x);
        if (a <= ceiling - knee) return x;
        float wet = ceiling;
        if (a < ceiling + knee)
        {
            const float t = (a - (ceiling - knee)) / (2.0f * knee);
            wet = ceiling - knee * (1.0f - t) * (1.0f - t);
        }
        return std::copysign(wet, x);
    }
    static float clipped(float x, float amount) noexcept
    {
        const float wet = clipCurve(x, amount);
        if (wet == x) return x;
        // Fade into clipping near OFF even if prior Shape/Tone has
        // already driven the signal above full scale.
        return mix(x, wet, std::min(1.0f, 10.0f * amount));
    }
};
}
