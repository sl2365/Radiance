#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace radiancefx
{
class Air
{
public:
    // Preserve all previous stored choice values.
    enum Mode { dynamicBrilliance, harmonicAir, spectralLift, focusedAir, sibilanceGuard, count };
    using Weights = std::array<float, count>;
    enum Coefficient { shelf, sourceHigh, sourceLow, generatedHigh, focus, coefficientCount };
    using Coefficients = std::array<float, coefficientCount>;
    struct Settings
    {
        float shape = 0.0f, tone = 0.0f, dynamics = 0.0f;
        float response = 0.0f, harmonic = 0.5f, guard = 0.0f;
    };

    void prepare(double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        const auto smooth = [sr](double seconds) noexcept
        {
            return static_cast<float>(-std::expm1(-1.0 / (seconds * sr)));
        };
        fast = smooth(0.004);
        slow = smooth(0.065);
        peakRelease = smooth(0.035);
        sibTuning = coefficient(7200.0, sr);
        const float g = coefficient(9000.0, sr);
        toneCoefficient = g / (1.0f + g);
        reset();
    }

    void reset() noexcept { states = {}; }

    static float responseCoefficient(float milliseconds, double sampleRate) noexcept
    {
        const double seconds = static_cast<double>(std::clamp(milliseconds, 10.0f, 250.0f)) / 1000.0;
        return static_cast<float>(-std::expm1(-1.0 / (seconds * std::max(1.0, sampleRate))));
    }
    static Coefficients tuning(float frequencyHz, double sampleRate) noexcept
    {
        const auto sr = std::max(1.0, sampleRate);
        const double hz = std::clamp(static_cast<double>(frequencyHz), 2000.0, 16000.0);
        // Retain the original anti-alias source shaping for Harmonic Air.
        const double sourceCeiling = std::min(sr * 0.19, std::max(1600.0, hz * 0.78));
        return { 1.6f * coefficient(hz, sr), coefficient(std::min(hz * 0.30, sourceCeiling * 0.7), sr),
                 coefficient(sourceCeiling, sr), coefficient(hz * 0.72, sr), coefficient(hz, sr) };
    }

    // Parallel added signal, scaled by the smoothed Amount in the processor.
    float generated(float input, int channel, const Coefficients& c,
                    const Settings& controls, const Weights& w) noexcept
    {
        return generatedWithHarmonic(input,channel,c,controls,w,
            [](float, float quadratic) noexcept { return quadratic; });
    }

    // The quality path substitutes only the quadratic stage. All original
    // source/output filtering, shelf, detectors and tone remain at host rate.
    template<class Harmonic>
    float generatedWithHarmonic(float input, int channel, const Coefficients& c,
                    const Settings& controls, const Weights& w, Harmonic&& harmonic) noexcept
    {
        auto& s = states[static_cast<std::size_t>(std::clamp(channel, 0, 1))];
        constexpr float defaultDamping = 1.41421356237f;
        const float damping = defaultDamping - controls.shape
            * (controls.shape >= 0.0f ? 0.80f : 0.90f);
        const auto band = s.shelfFilter.process(input, c[shelf], damping);
        // Maintain the original high-shelf end gain while varying damping.
        // At SHAPE=0 this is the original shelf expression.
        const float shelfDelta = 5.4f * band.high + 2.163495f
            * (damping / defaultDamping) * band.band;

        const float highMagnitude = std::abs(band.high);
        s.highFast += fast * (highMagnitude - s.highFast);
        s.highSlow += controls.response * (highMagnitude - s.highSlow);
        const float magnitude = std::abs(input);
        s.fullSlow += controls.response * (magnitude - s.fullSlow);
        s.fullFast += fast * (magnitude - s.fullFast);
        float dynamicDelta = 0.0f;
        if (w[dynamicBrilliance] > 0.0f)
        {
            const float relativeAir = std::clamp(s.highSlow / (s.fullSlow + 0.00001f), 0.0f, 1.0f);
            const float attack = std::clamp((s.highFast - s.highSlow)
                / (s.highSlow + 0.00001f), 0.0f, 1.0f);
            dynamicDelta = shelfDelta * (0.50f + 1.35f * (1.0f - relativeAir) + 0.50f * attack);
        }

        float harmonicDelta = 0.0f;
        if (w[harmonicAir] > 0.0f)
        {
            const auto source = s.sourceHighFilter.process(input, c[sourceHigh]).high;
            const auto low1 = s.sourceLow1.process(source, c[sourceLow]).low;
            const auto sourceBand = s.sourceLow2.process(low1, c[sourceLow]).low;
            const auto limited = std::clamp(sourceBand, -4.0f, 4.0f);
            s.sourcePeak = std::max(std::abs(limited), s.sourcePeak * (1.0f - peakRelease));
            const float quadratic = limited * (limited / std::max(s.sourcePeak, 0.00001f));
            const float generated = s.generatedFilter.process(harmonic(sourceBand, quadratic), c[generatedHigh]).high;
            // 50% HARM reproduces original 0.36* shelf + 8* harmonic.
            harmonicDelta = (0.72f * (1.0f - controls.harmonic)) * shelfDelta
                          + (16.0f * controls.harmonic) * generated;
            s.harmonicRunning = true;
        }
        else if (s.harmonicRunning)
        {
            s.sourceHighFilter = {};
            s.sourceLow1 = {};
            s.sourceLow2 = {};
            s.generatedFilter = {};
            s.sourcePeak = 0.0f;
            s.harmonicRunning = false;
        }

        float focusedDelta = 0.0f;
        if (w[focusedAir] > 0.0f)
        {
            // Frequency-targeted peak, rather than a shelf extending to
            // Nyquist. SHAPE varies its width and FREQ its actual centre.
            const auto focused = s.focusFilter.process(input, c[focus], damping);
            focusedDelta = 5.0f * damping * focused.band;
            s.focusRunning = true;
        }
        else if (s.focusRunning) { s.focusFilter = {}; s.focusRunning = false; }

        float guardedDelta = 0.0f;
        const bool guardActive = w[sibilanceGuard] > 0.0f
            || (w[dynamicBrilliance] > 0.0f && controls.guard > 0.0f);
        if (guardActive)
        {
            // Separate broad sibilance-band detector, independent of the
            // selected enhancement FREQ. Compare to fast broadband energy
            // so the guard is useful on quiet tracks as well as loud ones.
            const auto sib = s.sibFilter.process(input, sibTuning).band;
            s.sibFast += fast * (std::abs(sib) - s.sibFast);
            const float relativeSib = std::clamp(s.sibFast / (s.fullFast + 0.00001f), 0.0f, 1.0f);
            const float target = std::clamp((relativeSib - 0.15f) / 0.48f, 0.0f, 1.0f);
            s.guardEnvelope += (target > s.guardEnvelope ? fast : controls.response)
                * (target - s.guardEnvelope);
            // Suppress the added high-frequency lift, never the dry voice.
            guardedDelta = 1.5f * shelfDelta
                * (1.0f - (0.72f + 0.26f * controls.guard) * s.guardEnvelope);
            dynamicDelta *= 1.0f - 0.93f * controls.guard * s.guardEnvelope;
            s.sibRunning = true;
        }
        else if (s.sibRunning)
        {
            s.sibFilter = {};
            s.sibFast = s.guardEnvelope = 0.0f;
            s.sibRunning = false;
        }

        float result = w[dynamicBrilliance] * dynamicDelta
            + w[harmonicAir] * harmonicDelta + w[spectralLift] * shelfDelta
            + w[focusedAir] * focusedDelta + w[sibilanceGuard] * guardedDelta;
        if (controls.dynamics != 0.0f)
        {
            const float contrast = std::clamp((s.highFast - s.highSlow)
                / (s.highFast + s.highSlow + 0.00001f), -1.0f, 1.0f);
            const float attack = std::max(0.0f, contrast), body = std::max(0.0f, -contrast);
            const float gain = controls.dynamics >= 0.0f
                ? 1.0f + controls.dynamics * (2.1f * attack - 0.8f * body)
                : 1.0f - controls.dynamics * (2.1f * body - 0.8f * attack);
            result *= gain;
        }
        // TONE filters only the generated/lifted component. The low-pass is
        // warm at neutral so sequenced tone changes never start cold.
        const float v = toneCoefficient * (result - s.toneLow);
        const float lp = s.toneLow + v;
        s.toneLow = lp + v;
        if (controls.tone < 0.0f) result += -controls.tone * (lp - result);
        else if (controls.tone > 0.0f) result += 1.4f * controls.tone * (result - lp);
        return result;
    }

    // Original standalone test/API entry point, with neutral new controls.
    float generated(float input, int channel, const Coefficients& c,
                    const Weights& w) noexcept
    {
        Settings controls; controls.response = slow;
        return generated(input, channel, c, controls, w);
    }

private:
    static float coefficient(double frequency, double sr) noexcept
    {
        return static_cast<float>(std::tan(3.141592653589793
            * std::clamp(frequency, sr * 0.00001, sr * 0.45) / sr));
    }
    struct Filter
    {
        struct Bands { float low, band, high; };
        float ic1 = 0.0f, ic2 = 0.0f;

        Bands process(float input, float g, float k = 1.41421356237f) noexcept
        {
            const float a = 1.0f / (1.0f + g * (g + k));
            const float bp = a * (ic1 + g * (input - ic2));
            const float lp = ic2 + g * bp;
            ic1 = 2.0f * bp - ic1;
            ic2 = 2.0f * lp - ic2;
            return { lp, bp, input - k * bp - lp };
        }
    };
    struct State
    {
        Filter shelfFilter, sourceHighFilter, sourceLow1, sourceLow2, generatedFilter;
        Filter focusFilter, sibFilter;
        float highFast = 0.0f, highSlow = 0.0f, fullSlow = 0.0f, sourcePeak = 0.0f;
        float fullFast = 0.0f, sibFast = 0.0f, guardEnvelope = 0.0f, toneLow = 0.0f;
        bool harmonicRunning = false, focusRunning = false, sibRunning = false;
    };
    std::array<State, 2> states {};
    float fast = 0.0f, slow = 0.0f, peakRelease = 0.0f;
    float sibTuning = 0.0f, toneCoefficient = 0.0f;
};
}
