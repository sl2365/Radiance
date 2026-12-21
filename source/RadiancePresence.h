#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace radiancefx
{
// Parallel upper-mid enhancement: original mode IDs are
// retained, and the new Focus and Edge paths are evaluated only as needed.
class Presence
{
public:
    enum Mode { articulation, clarity, forward, focus, edge, count };
    using Weights = std::array<float, count>;
    enum Coefficient { presenceBand, maskingBand, edgeSource, edgeCeiling, coefficientCount };
    using Coefficients = std::array<float, coefficientCount>;
    enum Response { fastTime, slowTime, maskTime, responseCount };
    using ResponseCoefficients = std::array<float, responseCount>;
    struct Settings
    {
        float shape = 0.0f, tone = 0.0f, dynamics = 0.0f;
        float attack = 0.5f, mask = 0.5f, guard = 0.5f, harmonic = 0.5f;
        ResponseCoefficients response {};
    };

    static ResponseCoefficients responseCoefficients(float milliseconds, double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        // Exactly reproduce the original 1.5/45/30 ms coefficients at 45 ms.
        const double seconds = 0.045 * (static_cast<double>(std::clamp(milliseconds, 10.0f, 250.0f)) / 45.0);
        const auto smooth = [sr](double time) noexcept
        { return static_cast<float>(-std::expm1(-1.0 / (sr * time))); };
        return { smooth(seconds / 30.0), smooth(seconds), smooth(seconds * (2.0 / 3.0)) };
    }

    void prepare(double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        neutralResponse = responseCoefficients(45.0f, sr);
        peakDecay = static_cast<float>(std::exp(-1.0 / (sr * 0.045)));
        const float g = coefficient(3000.0, sr);
        toneCoefficient = g / (1.0f + g);
        reset();
    }
    void reset() noexcept { states = {}; }

    static Coefficients tuning(float frequency, double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        const double hz = static_cast<double>(std::clamp(frequency, 800.0f, 6000.0f));
        const double edgeHz = std::min(hz * 0.5, sr * 0.12);
        return { coefficient(hz, sr), coefficient(hz * 0.23, sr),
                 coefficient(edgeHz, sr), coefficient(std::min(edgeHz * 1.4, sr * 0.16), sr) };
    }

    float generated(float input, int channel, const Coefficients& c,
                    const Settings& controls, const Weights& w) noexcept
    {
        return generatedWithHarmonic(input, channel, c, controls, w,
            [](float, float native) noexcept { return native; });
    }

    template<class Harmonic>
    float generatedWithHarmonic(float input, int channel, const Coefficients& c,
                                const Settings& controls, const Weights& w,
                                Harmonic&& shapeHarmonic) noexcept
    {
        auto& s = states[static_cast<std::size_t>(std::clamp(channel, 0, 1))];
        const float damping = 0.75f - controls.shape * (controls.shape >= 0.0f ? 0.45f : 0.85f);
        const float band = s.presence.process(input, c[presenceBand], damping).band;
        const auto& response = controls.response[slowTime] > 0.0f ? controls.response : neutralResponse;
        const float fast = response[fastTime], slow = response[slowTime], maskStep = response[maskTime];
        float delta = 0.0f;

        // Preserve the original envelope and its reset behaviour at neutral
        // settings. Other modes can use the same detector for signed DYN.
        if (w[articulation] > 0.0f || controls.dynamics != 0.0f)
        {
            const float magnitude = std::abs(band);
            s.fast += fast * (magnitude - s.fast);
            s.slow += slow * (magnitude - s.slow);
        }
        else s.fast = s.slow = 0.0f;

        if (w[articulation] > 0.0f)
        {
            const float attack = std::clamp((s.fast - s.slow) / (s.slow + 0.00001f), 0.0f, 1.0f);
            delta += w[articulation] * band * (1.65f + (8.0f * controls.attack) * attack);
        }
        if (w[clarity] > 0.0f)
        {
            const float mud = s.mask.process(input, c[maskingBand]).band;
            s.maskEnergy += maskStep * (std::abs(mud) - s.maskEnergy);
            s.presenceEnergy += maskStep * (std::abs(band) - s.presenceEnergy);
            const float masking = s.maskEnergy / (s.maskEnergy + s.presenceEnergy + 0.00001f);
            // MASK=50% reproduces the original attenuation exactly; at 0%
            // retain adaptive presence but do not remove the masking band.
            delta += w[clarity] * (band * (1.4f + 2.8f * masking)
                - mud * (0.18f + 0.80f * masking) * (2.0f * controls.mask));
        }
        else
        {
            s.mask = {};
            s.maskEnergy = s.presenceEnergy = 0.0f;
        }
        if (w[forward] > 0.0f)
            delta += w[forward] * 4.0f * band;

        if (w[focus] > 0.0f)
        {
            // Tight, frequency-centred enhancement with an adaptive guard
            // against overemphasising already prominent upper-mid content.
            const float focused = s.focused.process(input, c[presenceBand], 0.53f * damping).band;
            s.focusEnergy += fast * (std::abs(focused) - s.focusEnergy);
            s.fullEnergy += fast * (std::abs(input) - s.fullEnergy);
            const float dominant = std::clamp((s.focusEnergy / (s.fullEnergy + 0.00001f) - 0.15f) / 0.70f, 0.0f, 1.0f);
            s.guardEnvelope += (dominant > s.guardEnvelope ? fast : slow) * (dominant - s.guardEnvelope);
            delta += w[focus] * 5.5f * focused * (1.0f - 0.85f * controls.guard * s.guardEnvelope);
            s.focusRunning = true;
        }
        else if (s.focusRunning)
        {
            s.focused = {};
            s.focusEnergy = s.fullEnergy = s.guardEnvelope = 0.0f;
            s.focusRunning = false;
        }

        if (w[edge] > 0.0f)
        {
            // Generate second harmonics from a band about one octave below
            // FREQ, with pre/post filtering to reduce out-of-band products.
            const float source = s.edgeBand.process(input, c[edgeSource], 1.2f).band;
            const float low1 = s.edgeLow1.process(source, c[edgeCeiling], 1.41421356f).low;
            const float low2 = s.edgeLow2.process(low1, c[edgeCeiling], 1.41421356f).low;
            const float limited = std::clamp(low2, -4.0f, 4.0f);
            s.edgePeak = std::max(std::abs(limited), s.edgePeak * peakDecay);
            const float harmonic = limited * (limited / std::max(s.edgePeak, 0.00001f));
            const float generated = s.edgeOutput.process(shapeHarmonic(low2, harmonic), c[presenceBand], damping).band;
            // Even at 0% HARM there is a useful, direct presence lift.
            delta += w[edge] * (band * (4.0f - 3.0f * controls.harmonic)
                + 16.0f * controls.harmonic * generated);
            s.edgeRunning = true;
        }
        else if (s.edgeRunning)
        {
            s.edgeBand = s.edgeLow1 = s.edgeLow2 = s.edgeOutput = {};
            s.edgePeak = 0.0f;
            s.edgeRunning = false;
        }

        if (controls.dynamics != 0.0f)
        {
            const float contrast = std::clamp((s.fast - s.slow) / (s.fast + s.slow + 0.00001f), -1.0f, 1.0f);
            const float onset = std::max(0.0f, contrast), body = std::max(0.0f, -contrast);
            const float gain = controls.dynamics >= 0.0f
                ? 1.0f + controls.dynamics * (2.0f * onset - 0.8f * body)
                : 1.0f - controls.dynamics * (2.0f * body - 0.8f * onset);
            delta *= gain;
        }
        const float v = toneCoefficient * (delta - s.toneLow);
        const float lp = s.toneLow + v;
        s.toneLow = lp + v;
        if (controls.tone < 0.0f) delta += -controls.tone * (lp - delta);
        else if (controls.tone > 0.0f) delta += 1.4f * controls.tone * (delta - lp);
        return delta;
    }

    float generated(float input, int channel, const Coefficients& c, const Weights& w) noexcept
    {
        Settings controls; controls.response = neutralResponse;
        return generated(input, channel, c, controls, w);
    }

private:
    static float coefficient(double hz, double sr) noexcept
    {
        return static_cast<float>(std::tan(3.141592653589793 * std::min(hz, sr * 0.30) / sr));
    }
    struct Filter
    {
        struct Bands { float band, low; };
        float ic1 = 0.0f, ic2 = 0.0f;
        Bands process(float input, float g, float k = 0.75f) noexcept
        {
            const float a = 1.0f / (1.0f + g * (g + k));
            const float band = a * (ic1 + g * (input - ic2));
            const float low = ic2 + g * band;
            ic1 = 2.0f * band - ic1;
            ic2 = 2.0f * low - ic2;
            return { k * band, low };
        }
    };
    struct State
    {
        Filter presence, mask, focused, edgeBand, edgeLow1, edgeLow2, edgeOutput;
        float fast = 0.0f, slow = 0.0f, maskEnergy = 0.0f, presenceEnergy = 0.0f;
        float focusEnergy = 0.0f, fullEnergy = 0.0f, guardEnvelope = 0.0f, edgePeak = 0.0f, toneLow = 0.0f;
        bool focusRunning = false, edgeRunning = false;
    };
    std::array<State, 2> states {};
    ResponseCoefficients neutralResponse {};
    float peakDecay = 0.0f, toneCoefficient = 0.0f;
};
}
