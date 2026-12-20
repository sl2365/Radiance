#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace radiancefx
{
// Stereo-linked transient shaping. Positive/negative Attack and Sustain
// amounts independently increase or reduce the detected portions of a sound.
// Only the selected detector runs, except during a mode crossfade.
class Transient
{
public:
    enum Mode { classic, punch, tail, snap, body, adaptive, multiband, count };
    using Weights = std::array<float, count>;
    struct Settings
    {
        float sensitivity = 0.5f, attackTime = 22.0f, sustainTime = 45.0f, softness = 0.0f;
        float detectorCoefficient = 0.0f, decayTime = 180.0f, bodyWeight = 0.5f;
        float highAttack = 0.0f, highSustain = 0.0f;
        float auditionAttack = 0.0f, auditionSustain = 0.0f;
    };
    static float frequencyCoefficient(float hz, double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        return static_cast<float>(-std::expm1(-6.283185307179586
            * std::min(static_cast<double>(std::clamp(hz, 150.0f, 4000.0f)), sr * 0.25) / sr));
    }

    void prepare(double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        const auto step = [sr](double seconds) noexcept
        { return static_cast<float>(-std::expm1(-1.0 / (sr * seconds))); };
        const auto decay = [sr](double seconds) noexcept
        { return static_cast<float>(std::exp(-1.0 / (sr * seconds))); };
        const auto hold = [sr](double seconds) noexcept
        { return std::max(1, static_cast<int>(std::round(sr * seconds))); };
        // Peak hold rejects waveform-cycle ripple, particularly on bass.
        // The two-stage mask ramp softens sharp gain changes on attacks.
        tuning[classic] = { decay(0.016), step(0.022), step(0.045), step(0.0010), step(0.006), step(0.00085), hold(0.018) };
        tuning[punch] = { decay(0.026), step(0.048), step(0.085), step(0.0014), step(0.010), step(0.0010), hold(0.022) };
        tuning[tail] = { decay(0.018), step(0.029), step(0.055), step(0.0012), step(0.0075), step(0.0009), hold(0.020) };
        // Snap emphasises high-mid onsets; Body uses a longer body tracker
        // and a decay mask to favour sustained rather than falling material.
        tuning[snap] = { decay(0.015), step(0.016), step(0.040), step(0.0012), step(0.006), step(0.0010), hold(0.018) };
        tuning[body] = { decay(0.020), step(0.035), step(0.075), step(0.0014), step(0.009), step(0.0010), hold(0.020) };
        tuning[adaptive] = { decay(0.018), step(0.025), step(0.065), step(0.0012), step(0.008), step(0.0010), hold(0.018) };
        tuning[multiband] = { decay(0.024), step(0.035), step(0.075), step(0.0014), step(0.009), step(0.0010), hold(0.022) };
        highTuning = { decay(0.012), step(0.016), step(0.042), step(0.0011), step(0.006), step(0.0010), hold(0.012) };
        activityRise = step(0.140);
        activityFall = step(0.260);
        programmeHoldSamples = hold(0.350);
        programmeDecay = decay(0.600);
        reserveAttack = step(0.012);
        reserveRelease = step(0.100);
        reserveSmooth = step(0.012);
        tailMaskStep = step(0.006);
        tailDecay = decay(0.180);
        lowStep = frequencyCoefficient(650.0f, sr);
        reset();
    }

    void reset() noexcept
    {
        detectors = {};
        highDetector = {};
        multiLowL = multiLowR = activity = 0.0f;
        lowL = lowR = snapLowL = snapLowR = 0.0f;
        headroomPeak = 0.0f;
        reserve = smoothedReserve = 1.0f;
        programmeHoldRemaining = 0;
    }

    void process(float& left, float& right, bool stereo, float attack,
                 float sustain, const Settings& controls, const Weights& weights) noexcept
    {
        const float peak = stereo ? std::max(std::abs(left), std::abs(right)) : std::abs(left);
        // Scale existing, sample-rate-specific coefficients without any
        // per-sample transcendental calculations. The original minimum
        // rounded gain-envelope times and peak holds are never shortened.
        const float attackScale = 22.0f / controls.attackTime;
        const float sustainScale = 45.0f / controls.sustainTime;
        const float softnessScale = 1.0f / (1.0f + 2.5f * controls.softness);
        const float sens = controls.sensitivity - 0.5f;
        const float detectorStep = controls.detectorCoefficient > 0.0f ? controls.detectorCoefficient : lowStep;
        const float historyDecay = controls.decayTime == 180.0f ? tailDecay
            : 1.0f - (1.0f - tailDecay) * (180.0f / controls.decayTime);
        float delta = 0.0f;
        float maxBoost = 0.0f;
        const bool audition = controls.auditionAttack > 0.0f || controls.auditionSustain > 0.0f;
        float auditionMask = 0.0f;
        // Existing modes retain their original gain calculation. Accumulate
        // the complementary onset mask only when an audition is requested.

        // Long linked programme peak history is shared by all modes. Its
        // slow reserve never derives a gain correction from an audio sample.
        trackPeak(peak, headroomPeak, programmeHoldRemaining, programmeHoldSamples, programmeDecay);

        if (weights[classic] > 0.0f)
        {
            auto& d = detectors[classic];
            const float a = d.advance(peak, tuning[classic], attackScale, sustainScale, softnessScale, sens);
            if (audition) auditionMask += weights[classic] * a;
            const float attackGain = attackDepth(attack, 5.2f);
            const float sustainGain = sustainDepth(sustain, 4.0f);
            maxBoost += weights[classic] * std::max(0.0f, std::max(attackGain, sustainGain));
            delta += weights[classic] * (attackGain * a
                + sustainGain * (1.0f - a));
        }
        else
        {
            detectors[classic] = {};
        }

        if (weights[punch] > 0.0f)
        {
            // A low-mid-weighted detector favours kick, bass, and drum body.
            // A broadband contribution preserves sensitivity to brighter sounds.
            lowL += detectorStep * (left - lowL);
            float lowPeak = std::abs(lowL);
            if (stereo)
            {
                lowR += detectorStep * (right - lowR);
                lowPeak = std::max(lowPeak, std::abs(lowR));
            }
            auto& d = detectors[punch];
            const float a = d.advance(0.65f * lowPeak + 0.35f * peak, tuning[punch], attackScale, sustainScale, softnessScale, sens);
            if (audition) auditionMask += weights[punch] * a;
            const float attackGain = attackDepth(attack, 7.0f);
            const float sustainGain = sustainDepth(sustain, 3.6f);
            maxBoost += weights[punch] * std::max(0.0f, std::max(attackGain, sustainGain));
            delta += weights[punch] * (attackGain * a
                + sustainGain * (1.0f - a));
        }
        else
        {
            detectors[punch] = {};
            lowL = lowR = 0.0f;
        }

        if (weights[tail] > 0.0f)
        {
            auto& d = detectors[tail];
            const float a = d.advance(peak, tuning[tail], attackScale, sustainScale, softnessScale, sens);
            // A slower peak history identifies the decay of the sound, so
            // the sustain control favours actual tails instead of only body.
            d.history = std::max(d.peak, d.history * historyDecay);
            const float decay = std::clamp(2.0f * (d.history - d.peak)
                / (d.history + 0.0000001f), 0.0f, 1.0f);
            d.tailMask += tailMaskStep * (decay - d.tailMask);
            const float hold = (1.0f - a) * (0.30f + 0.70f * d.tailMask);
            if (audition) auditionMask += weights[tail] * a;
            const float attackGain = attackDepth(attack, 4.6f);
            const float sustainGain = sustainDepth(sustain, 5.6f);
            maxBoost += weights[tail] * std::max(0.0f, std::max(attackGain, sustainGain));
            delta += weights[tail] * (attackGain * a
                + sustainGain * hold);
        }
        else
        {
            detectors[tail] = {};
        }

        if (weights[snap] > 0.0f)
        {
            // High-mid detector with a small broadband contribution. The
            // gain envelope still shapes the linked broadband signal.
            snapLowL += detectorStep * (left - snapLowL);
            float highPeak = std::abs(left - snapLowL);
            if (stereo)
            {
                snapLowR += detectorStep * (right - snapLowR);
                highPeak = std::max(highPeak, std::abs(right - snapLowR));
            }
            auto& d = detectors[snap];
            const float a = d.advance(0.82f * highPeak + 0.18f * peak, tuning[snap],
                attackScale, sustainScale, softnessScale, sens);
            if (audition) auditionMask += weights[snap] * a;
            const float attackGain = attackDepth(attack, 7.5f);
            const float sustainGain = sustainDepth(sustain, 4.1f);
            maxBoost += weights[snap] * std::max(0.0f, std::max(attackGain, sustainGain));
            delta += weights[snap] * (attackGain * a + sustainGain * (1.0f - a));
        }
        else
        {
            detectors[snap] = {};
            snapLowL = snapLowR = 0.0f;
        }

        if (weights[body] > 0.0f)
        {
            auto& d = detectors[body];
            const float a = d.advance(peak, tuning[body], attackScale, sustainScale, softnessScale, sens);
            d.history = std::max(d.peak, d.history * tailDecay);
            const float falling = std::clamp(2.0f * (d.history - d.peak)
                / (d.history + 0.0000001f), 0.0f, 1.0f);
            d.tailMask += tailMaskStep * (falling - d.tailMask);
            const float reject = 0.95f * controls.bodyWeight;
            const float plateau = (1.0f - a) * (1.0f - reject * d.tailMask);
            if (audition) auditionMask += weights[body] * a;
            const float attackGain = attackDepth(attack, 5.5f);
            const float sustainGain = sustainDepth(sustain, 6.0f);
            maxBoost += weights[body] * std::max(0.0f, std::max(attackGain, sustainGain));
            delta += weights[body] * (attackGain * a + sustainGain * plateau);
        }
        else detectors[body] = {};

        if (weights[adaptive] > 0.0f)
        {
            // Slow programme activity relative to the linked instantaneous
            // detector peak lets isolated onsets stand out while shortening
            // recovery and reducing onset emphasis on sustained material.
            auto& d = detectors[adaptive];
            activity += (peak > activity ? activityRise : activityFall) * (peak - activity);
            const float density = std::clamp(activity / (d.peak + activity + 0.0000001f), 0.0f, 1.0f);
            const float a = d.advance(peak, tuning[adaptive],
                attackScale * (0.75f + 0.75f * density),
                sustainScale * (0.85f + 0.70f * density), softnessScale,
                std::clamp(sens + 0.35f - 0.70f * density, -0.5f, 0.5f));
            const float attackGain = attackDepth(attack, 6.5f);
            const float sustainGain = sustainDepth(sustain, 4.8f);
            maxBoost += weights[adaptive] * std::max(0.0f, std::max(attackGain, sustainGain));
            delta += weights[adaptive] * (attackGain * a + sustainGain * (1.0f - a));
            if (audition) auditionMask += weights[adaptive] * a;
        }
        else { detectors[adaptive] = {}; activity = 0.0f; }

        float lowDelta = 0.0f, highDelta = 0.0f, lowMask = 0.0f, highMask = 0.0f;
        float lowBoost = 0.0f, highBoost = 0.0f;
        const bool split = weights[multiband] > 0.0f;
        if (split)
        {
            // Complementary low/high split: no additional dry delay, separate
            // stereo-linked detectors and independently controlled gain masks.
            multiLowL += detectorStep * (left - multiLowL);
            if (stereo) multiLowR += detectorStep * (right - multiLowR);
            const float lowPeak = stereo ? std::max(std::abs(multiLowL), std::abs(multiLowR)) : std::abs(multiLowL);
            const float highPeak = stereo ? std::max(std::abs(left - multiLowL), std::abs(right - multiLowR)) : std::abs(left - multiLowL);
            const float aLow = detectors[multiband].advance(lowPeak, tuning[multiband],
                attackScale, sustainScale, softnessScale, sens);
            const float aHigh = highDetector.advance(highPeak, highTuning,
                attackScale, sustainScale, softnessScale, sens);
            const float al = attackDepth(attack, 6.5f), sl = sustainDepth(sustain, 4.6f);
            const float ah = attackDepth(controls.highAttack, 6.5f), sh = sustainDepth(controls.highSustain, 4.6f);
            lowDelta = weights[multiband] * (al * aLow + sl * (1.0f - aLow));
            highDelta = weights[multiband] * (ah * aHigh + sh * (1.0f - aHigh));
            lowBoost = weights[multiband] * std::max(0.0f, std::max(al, sl));
            highBoost = weights[multiband] * std::max(0.0f, std::max(ah, sh));
            if (audition) { lowMask = weights[multiband] * aLow; highMask = weights[multiband] * aHigh; }
        }
        else { detectors[multiband] = {}; highDetector = {}; multiLowL = multiLowR = 0.0f; }

        float gain = std::max(0.06f, 1.0f + delta);
        // A slow programme-level reserve protects headroom without applying a
        // waveshaping curve to the instantaneous audio peak. The reserve
        // scales the entire shaped signal, preserving the attack/tail contrast.
        // Normal programme levels keep most of the boost; near full scale
        // gradually increase the reserve, still using the long peak history.
        const float targetReserve = 0.40f * std::clamp((headroomPeak - 0.12f) / 0.58f, 0.0f, 1.0f)
            + 0.50f * std::clamp((headroomPeak - 0.62f) / 0.38f, 0.0f, 1.0f);
        reserve += (targetReserve > reserve ? reserveAttack : reserveRelease) * (targetReserve - reserve);
        smoothedReserve += reserveSmooth * (reserve - smoothedReserve);
        if (split)
        {
            float lowGain = std::max(0.06f, 1.0f + delta + lowDelta) / (1.0f + (maxBoost + lowBoost) * smoothedReserve);
            float highGain = std::max(0.06f, 1.0f + delta + highDelta) / (1.0f + (maxBoost + highBoost) * smoothedReserve);
            if (audition)
            {
                lowGain *= auditionGain(auditionMask + lowMask, controls);
                highGain *= auditionGain(auditionMask + highMask, controls);
            }
            // Difference form leaves a truly neutral band split transparent.
            left = left * highGain + multiLowL * (lowGain - highGain);
            if (stereo) right = right * highGain + multiLowR * (lowGain - highGain);
        }
        else
        {
            if (maxBoost > 0.0f)
                gain /= 1.0f + maxBoost * smoothedReserve;
            if (audition) gain *= auditionGain(auditionMask, controls);
            left *= gain;
            if (stereo)
                right *= gain;
        }
    }

    // Preserve the original standalone entry point at neutral defaults.
    void process(float& left, float& right, bool stereo, float attack,
                 float sustain, const Weights& weights) noexcept
    {
        process(left, right, stereo, attack, sustain, Settings {}, weights);
    }

private:
    struct Tuning
    {
        float peakDecay, bodyAttack, bodyRelease, maskAttack, maskRelease, finalSmooth;
        int peakHoldSamples;
    };

    static void trackPeak(float magnitude, float& peak, int& remaining,
                          int holdSamples, float decay) noexcept
    {
        if (magnitude >= peak)
        {
            peak = magnitude;
            remaining = holdSamples;
        }
        else if (remaining > 0)
        {
            --remaining;
        }
        else
        {
            peak = std::max(magnitude, peak * decay);
        }
    }

    struct Detector
    {
        float peak = 0.0f, body = 0.0f, mask = 0.0f, smoothMask = 0.0f;
        float history = 0.0f, tailMask = 0.0f;
        int peakHoldRemaining = 0;

        float advance(float magnitude, const Tuning& c, float attackScale, float sustainScale,
                      float softnessScale, float sensitivity) noexcept
        {
            trackPeak(magnitude, peak, peakHoldRemaining, c.peakHoldSamples, c.peakDecay);
            body += (peak > body ? c.bodyAttack * attackScale : c.bodyRelease * sustainScale) * (peak - body);
            // A relative, threshold-free detector works similarly on quiet
            // and loud material. The deadband rejects ordinary waveform ripple.
            const float onset = std::clamp((2.65f + 1.60f * sensitivity) * (peak - body)
                / (peak + 0.0000001f) - (0.14f - 0.08f * sensitivity), 0.0f, 1.0f);
            const float target = onset * onset * (3.0f - 2.0f * onset);
            mask += (target > mask ? c.maskAttack : c.maskRelease * std::min(1.0f, attackScale))
                * softnessScale * (target - mask);
            smoothMask += c.finalSmooth * softnessScale * (mask - smoothMask);
            // Expand intermediate onsets without sharpening the gain envelope.
            return smoothMask * (1.35f - 0.35f * smoothMask);
        }
    };

    static float auditionGain(float mask, const Settings& controls) noexcept
    {
        mask = std::clamp(mask, 0.0f, 1.0f);
        // Attack and sustain are complementary, including when crossfading.
        return std::clamp(1.0f - controls.auditionAttack * (1.0f - mask)
                    - controls.auditionSustain * mask, 0.0f, 1.0f);
    }
    static float attackDepth(float value, float boost) noexcept
    { return value * (value >= 0.0f ? boost : 0.94f); }

    static float sustainDepth(float value, float boost) noexcept
    { return value * (value >= 0.0f ? boost : 0.94f); }

    Tuning highTuning {};
    Detector highDetector {};
    float multiLowL = 0.0f, multiLowR = 0.0f, activity = 0.0f, activityRise = 0.0f, activityFall = 0.0f;
    std::array<Tuning, count> tuning {};
    std::array<Detector, count> detectors {};
    float lowStep = 0.0f, tailDecay = 0.0f, tailMaskStep = 0.0f;
    float lowL = 0.0f, lowR = 0.0f, snapLowL = 0.0f, snapLowR = 0.0f, headroomPeak = 0.0f, programmeDecay = 0.0f;
    float reserve = 1.0f, smoothedReserve = 1.0f;
    float reserveAttack = 0.0f, reserveRelease = 0.0f, reserveSmooth = 0.0f;
    int programmeHoldSamples = 1, programmeHoldRemaining = 0;
};
}
