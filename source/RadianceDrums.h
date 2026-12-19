#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace radiancefx
{
// Original four-band drum-bus envelope shaper. Complementary residual
// splits and stereo-linked detectors, with no lookahead or synthetic drums.
class Drums
{
public:
    struct Settings
    {
        float punch = 0.0f, body = 0.0f, snap = 0.0f, sizzle = 0.0f, room = 0.0f;
        float mix = 1.0f;
        float attackScale = 1.0f, releaseScale = 1.0f, sensitivity = 1.0f;
    };

    void prepare(double sr) noexcept
    {
        rate = std::max(1000.0, sr);
        splitPole = { pole(140.0f), pole(650.0f), pole(3200.0f) };
        lastAttack = lastRelease = 0.0f;
        timingCounter = 0;
        updateTiming(1.0f, 1.0f);
        maskPole = time(2.0f);
        reset();
    }
    void reset() noexcept
    {
        filters = {};
        fast = {}; slow = {}; onset = {}; decay = {};
        timingCounter = 0;
    }
    void process(float& left, float& right, bool stereo, const Settings& s) noexcept
    {
        // The host smooths the scale controls. Cache exponential tuning at
        // control rate; never reset detectors on parameter changes.
        if (timingCounter == 0)
        {
            updateTiming(s.attackScale, s.releaseScale);
            timingCounter = 32;
        }
        --timingCounter;
        const float sensitivity = std::clamp(s.sensitivity, 0.25f, 2.0f);
        const float floor = 0.002f / sensitivity;
        const auto bandsL = split(left, 0);
        const auto bandsR = stereo ? split(right, 1) : bandsL;
        for (std::size_t i = 0; i < fast.size(); ++i)
        {
            const float level = std::max(std::abs(bandsL[i]), std::abs(bandsR[i]));
            follow(fast[i], level, fastAttack[i], fastRelease[i]);
            follow(slow[i], level, slowAttack[i], slowRelease[i]);
            // A small absolute floor suppresses detector noise without
            // requiring the drum bus to be close to full scale.
            // Only one contrast mask can be greater than zero per band.
            // Avoid the division for the other mask, retaining its exact value.
            const float difference = fast[i] - slow[i];
            const float attack = difference > 0.0f
                ? std::min(1.0f, (1.8f * sensitivity) * difference / (fast[i] + floor)) : 0.0f;
            const float tail = difference < 0.0f
                ? std::min(1.0f, (2.2f * sensitivity) * -difference / (slow[i] + floor)) : 0.0f;
            follow(onset[i], attack, maskPole, maskPole);
            follow(decay[i], tail, maskPole, maskPole);
        }
        // All controls are signed. Onset and decay masks are independent
        // for each band; BODY favours low-mid held energy and SIZZLE
        // targets high-band definition, not an all-band compressor.
        std::array<float, 4> changes {
            gain(s.punch, onset[0], 1.8f, 0.85f),
            gain(s.body, 0.35f + 0.65f * (1.0f - onset[1]), 1.5f, 0.85f),
            gain(s.snap, onset[2], 2.0f, 0.85f) + gain(s.room, decay[2], 1.8f, 0.85f),
            gain(s.sizzle, 0.45f + 0.55f * onset[3], 1.7f, 0.85f)
                + gain(s.room, decay[3], 1.8f, 0.85f)
        };
        // Timing scales also provide gentle independent broadband shaping.
        // Faster ATT sharpens onsets, slower ATT softens them; shorter REL
        // trims tails and longer REL extends their audible emphasis.
        // At the 100% detents both contributions are exactly zero.
        const float attackShape = -timingShape(s.attackScale);
        const float releaseShape = timingShape(s.releaseScale);
        if (attackShape != 0.0f || releaseShape != 0.0f)
            for (std::size_t i = 0; i < changes.size(); ++i)
                changes[i] += gain(attackShape, onset[i], 1.4f, 0.85f)
                            + gain(releaseShape, decay[i], 1.9f, 0.9f);
        // Add only the requested changes to dry. Exact neutral and dry
        // endpoints, no recombination error or dry-path latency.
        const float mix = std::clamp(s.mix, 0.0f, 1.0f);
        if (mix > 0.0f)
        {
            for (std::size_t i = 0; i < changes.size(); ++i)
            {
                const float delta = mix * std::clamp(changes[i], -0.95f, 3.0f);
                if (delta == 0.0f) continue;
                left += delta * bandsL[i];
                if (stereo) right += delta * bandsR[i];
            }
        }
        if (!stereo) right = left;
    }

private:
    double rate = 48000.0;
    std::array<float, 3> splitPole {};
    std::array<float, 4> fastAttack {}, fastRelease {}, slowAttack {}, slowRelease {};
    float maskPole = 0.0f;
    float lastAttack = 0.0f, lastRelease = 0.0f;
    int timingCounter = 0;

    void updateTiming(float attackScale, float releaseScale) noexcept
    {
        const float a = std::clamp(attackScale, 0.25f, 4.0f);
        const float r = std::clamp(releaseScale, 0.25f, 4.0f);
        if (a != lastAttack)
        {
            fastAttack = { time(3.0f * a), time(2.0f * a), time(1.2f * a), time(0.8f * a) };
            slowAttack = { time(42.0f * a), time(35.0f * a), time(28.0f * a), time(25.0f * a) };
            lastAttack = a;
        }
        if (r != lastRelease)
        {
            fastRelease = { time(18.0f * r), time(15.0f * r), time(12.0f * r), time(9.0f * r) };
            slowRelease = { time(125.0f * r), time(140.0f * r), time(150.0f * r), time(150.0f * r) };
            lastRelease = r;
        }
    }
    std::array<std::array<float, 3>, 2> filters {};
    std::array<float, 4> fast {}, slow {}, onset {}, decay {};

    float pole(float hz) const noexcept
    {
        return static_cast<float>(-std::expm1(-6.283185307179586 * std::min<double>(hz, rate * 0.45) / rate));
    }
    float time(float ms) const noexcept
    {
        return static_cast<float>(-std::expm1(-1000.0 / (ms * rate)));
    }
    static void follow(float& state, float target, float attack, float release) noexcept
    {
        state += (target > state ? attack : release) * (target - state);
        if (std::abs(state) < 1.0e-20f) state = 0.0f;
    }
    std::array<float, 4> split(float x, std::size_t channel) noexcept
    {
        std::array<float, 4> result {};
        for (std::size_t i = 0; i < splitPole.size(); ++i)
        {
            auto& state = filters[channel][i];
            follow(state, x, splitPole[i], splitPole[i]);
            result[i] = state;
            x -= state;
        }
        result[3] = x;
        return result;
    }
    static float timingShape(float scale) noexcept
    {
        return scale < 1.0f ? std::max(-1.0f, (scale - 1.0f) / 0.75f)
                           : std::min(1.0f, (scale - 1.0f) / 3.0f);
    }
    static float gain(float control, float mask, float boost, float cut) noexcept
    {
        return control * mask * (control >= 0.0f ? boost : cut);
    }
};
}
