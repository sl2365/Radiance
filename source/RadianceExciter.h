#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace radiancefx
{
// High-band, level-tracked harmonic generator. Only the added signal is
// returned; the dry path remains untouched. All control/state is preallocated.
class Exciter
{
public:
    enum Mode { even = 0, odd, balanced, adaptive, silk, selective, count };
    using Weights = std::array<float, count>;
    struct Settings
    {
        float pole = 0.0f, dc = 0.0f, tonePole = 0.0f;
        float drive = 0.5f, order = 0.0f, tone = 0.0f, dynamics = 0.0f;
        float bandG = 0.0f, bandK = 1.0f;
        float second = 0.5f, third = 0.0f, fourth = 0.0f;
        float guardBandG = -1.0f; // Optional base-rate Nyquist reference for oversampled paths.
    };
    static int modeFromChoice(int choice) noexcept
    {
        switch (choice)
        {
            case 1: return even;
            case 2: return odd;
            case 3: return adaptive;
            case 4: return silk;
            case 5: return selective;
            default: return balanced;
        }
    }
    void reset() noexcept { states = {}; }
    static float highpassPole(float focusHz, double sampleRate) noexcept
    {
        const auto hz = std::clamp(focusHz, 800.0f, 10000.0f);
        const auto sr = std::max(1.0, sampleRate);
        return static_cast<float>(std::exp(-6.283185307179586 * hz / sr));
    }
    static float dcPole(double sampleRate) noexcept
    {
        return static_cast<float>(std::exp(-6.283185307179586 * 30.0 / std::max(1.0, sampleRate)));
    }
    static float colourPole(double sampleRate) noexcept
    {
        return static_cast<float>(std::exp(-6.283185307179586 * 6000.0 / std::max(1.0, sampleRate)));
    }

    // Cache these at control rate; interpolate the stable TPT coefficients.
    static float bandTuning(float hz, double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        return static_cast<float>(std::tan(3.141592653589793
            * std::min(static_cast<double>(std::clamp(hz, 80.0f, 4000.0f)), 0.22 * sr) / sr));
    }
    static float bandDamping(float octaves) noexcept
    {
        return 2.0f * std::sinh(0.34657359027997265f * std::clamp(octaves, 0.5f, 3.0f));
    }

    float generated(float input, int channel, const Settings& c, const Weights& w) noexcept
    {
        auto& s = states[static_cast<std::size_t>(std::clamp(channel, 0, 1))];
        s.low1 = c.pole * s.low1 + (1.0f - c.pole) * input;
        s.low2 = c.pole * s.low2 + (1.0f - c.pole) * s.low1;
        const float high = std::clamp(input - s.low2, -2.0f, 2.0f);
        const float magnitude = std::abs(high);
        const float dcStep = 1.0f - c.dc;
        s.peak = std::max(magnitude, s.peak * (1.0f - 0.20f * dcStep));
        const float n = high / std::max(0.00001f, s.peak);
        const float absN = std::abs(n), n2 = n * n;
        const float drive = 2.0f * c.drive - 1.0f;
        // Neutral settings preserve the v0.1.15 formulas exactly. Drive
        // changes the excitation curve and its excitation gain, not the dry path.
        const float driveGain = 1.0f + 0.65f * drive;
        const float order = c.order;
        // Fast/slow rectified envelopes are cheap, always maintained while
        // active so dynamic modulation and mode transitions start smoothly.
        s.fast += dcStep * (magnitude - s.fast);
        s.slow += 0.055f * dcStep * (magnitude - s.slow);
        const bool dynamic = c.dynamics != 0.0f || w[adaptive] > 0.0f;
        const float contrast = dynamic
            ? std::clamp((s.fast - s.slow) / std::max(0.00001f, s.fast + s.slow), -1.0f, 1.0f)
            : 0.0f;
        const float attack = std::max(0.0f, contrast), body = std::max(0.0f, -contrast);

        const bool classicEven = w[even] > 0.0f || w[balanced] > 0.0f || w[adaptive] > 0.0f;
        const bool classicOdd = w[odd] > 0.0f || w[balanced] > 0.0f || w[adaptive] > 0.0f;
        // Maintain the shared rectifier DC estimate across mode changes,
        // including the unmodified Even/Odd modes.
        const float raw = magnitude * (1.0f + (1.8f * order - 0.6f * drive) * (1.0f - absN));
        s.evenDc = c.dc * s.evenDc + dcStep * raw;
        const float e = classicEven ? 4.0f * (raw - s.evenDc) : 0.0f;
        float o = 0.0f;
        if (classicOdd || w[silk] > 0.0f)
        {
            const float third = 5.0f * high * (n2 - 0.75f);
            // T5's fifth-order contribution, deliberately separate from the
            // third-order curve. Drive adds moderate higher-order character.
            const float higherMix = std::clamp(order + 0.35f * std::max(0.0f, drive), 0.0f, 1.0f);
            o = third;
            if (higherMix > 0.0f)
            {
                const float fifth = 12.0f * high * (n2 * (n2 - 1.25f) + 0.3125f);
                o += higherMix * (fifth - third);
            }
        }
        float result = 0.0f;
        if (w[even] > 0.0f) result += w[even] * e;
        if (w[odd] > 0.0f) result += w[odd] * o;
        if (w[balanced] > 0.0f) result += w[balanced] * (0.75f * e + 0.75f * o);
        if (w[adaptive] > 0.0f)
        {
            // Body/detail enhancement is predominantly even; attacks use
            // more odd content and restrained gain to avoid brittle peaks.
            const float character = (0.95f - 0.55f * attack) * e
                + (0.55f + 0.65f * attack) * o;
            result += w[adaptive] * (0.9f + 1.8f * body - 0.35f * attack) * character;
        }
        // Silk uses a smooth squared rectifier (dominant second harmonic)
        // and a lower-weight odd generator rather than the sharp abs curve.
        // Maintain its DC estimate only while selected or crossfading.
        if (w[silk] > 0.0f)
        {
            const float silkRaw = magnitude * absN * (1.0f - 0.4f * drive)
                + order * 0.6f * magnitude * (1.0f - absN);
            if (!s.silkActive) { s.silkDc = silkRaw; s.silkActive = true; }
            s.silkDc = c.dc * s.silkDc + dcStep * silkRaw;
            result += w[silk] * (3.8f * (silkRaw - s.silkDc) + 0.42f * o);
        }
        else s.silkActive = false;

        const float dynamicGain = c.dynamics >= 0.0f
            ? 1.0f + c.dynamics * (2.6f * attack - 0.80f * body)
            : 1.0f - c.dynamics * (2.6f * body - 0.80f * attack);
        result *= driveGain * dynamicGain;
        if (w[selective] > 0.0f)
            result += w[selective] * driveGain * selectiveSignal(input, s.selectiveBand, c);
        else if (s.selectiveBand.active)
            s.selectiveBand = {};
        // Bipolar tone affects the added content only. Negative settings
        // soften the top end; positive settings emphasise its upper band.
        s.toneLow = c.tonePole * s.toneLow + (1.0f - c.tonePole) * result;
        if (c.tone < 0.0f) result += -c.tone * (s.toneLow - result);
        else if (c.tone > 0.0f) result += 1.7f * c.tone * (result - s.toneLow);
        return result;
    }

    // Retain the original standalone/test entry point with neutral additions.
    float generated(float input, int channel, float pole, float dcCoefficient,
                    int oldMode, int newMode, float transition) noexcept
    {
        Weights w {};
        const float mix = std::clamp(transition, 0.0f, 1.0f);
        w[static_cast<std::size_t>(std::clamp(oldMode, 0, static_cast<int>(count)-1))] += 1.0f - mix;
        w[static_cast<std::size_t>(std::clamp(newMode, 0, static_cast<int>(count)-1))] += mix;
        return generated(input, channel, Settings { pole, dcCoefficient, 0.0f }, w);
    }
private:
    struct Bandpass
    {
        float i1 = 0.0f, i2 = 0.0f;
        float process(float input, float g, float k) noexcept
        {
            const float v1 = (i1 + g * (input - i2)) / (1.0f + g * (g + k));
            const float v2 = i2 + g * v1;
            i1 = 2.0f * v1 - i1;
            i2 = 2.0f * v2 - i2;
            return k * v1;
        }
    };
    struct SelectiveState
    {
        Bandpass first, second;
        float peak = 0.0f, dc2 = 0.0f, dc4 = 0.0f, fast = 0.0f, slow = 0.0f;
        bool active = false;
    };

    static float selectiveSignal(float input, SelectiveState& s, const Settings& c) noexcept
    {
        s.active = true;
        // Cascaded unity-centre-gain bandpasses select the source frequencies,
        // not the resulting harmonics. The original input is never filtered.
        const float x = std::clamp(s.second.process(s.first.process(input, c.bandG, c.bandK),
                                                    c.bandG, c.bandK), -2.0f, 2.0f);
        const float mag = std::abs(x), step = 1.0f - c.dc;
        s.peak = std::max(mag, s.peak * (1.0f - 0.02f * step));
        const float n = x / std::max(0.00001f, s.peak), n2 = n * n;
        // Chebyshev orders 2, 3 and 4. Omit even-order constant terms:
        // they are DC, and independent DC estimates remove the remaining
        // mean without introducing a level-dependent constant on silence.
        const float h2 = 2.0f * n2 * s.peak;
        const float h3 = n * (4.0f * n2 - 3.0f) * s.peak;
        const float h4 = 8.0f * n2 * (n2 - 1.0f) * s.peak;
        s.dc2 += step * (h2 - s.dc2);
        s.dc4 += step * (h4 - s.dc4);
        s.fast += step * (mag - s.fast);
        s.slow += 0.055f * step * (mag - s.slow);
        const float contrast = c.dynamics != 0.0f
            ? std::clamp((s.fast - s.slow) / std::max(0.00001f, s.fast + s.slow), -1.0f, 1.0f) : 0.0f;
        const float attack = std::max(0.0f, contrast), body = std::max(0.0f, -contrast);
        const float dyn = c.dynamics >= 0.0f
            ? 1.0f + c.dynamics * (2.6f * attack - 0.80f * body)
            : 1.0f - c.dynamics * (2.6f * body - 0.80f * attack);
        // Taper orders whose nominal centres approach Nyquist. This is
        // precautionary, not oversampling or complete alias rejection;
        // broad/multi-tone bands can still create out-of-band products.
        const auto guard = [g = c.guardBandG >= 0.0f ? c.guardBandG : c.bandG](float start, float end)
        { return std::clamp((end - g) / (end - start), 0.0f, 1.0f); };
        return 0.85f * dyn * (c.second * guard(0.7265425f, 0.9390625f) * (h2 - s.dc2)
                           + c.third * guard(0.4452287f, 0.5497547f) * h3
                           + c.fourth * guard(0.3249197f, 0.3959280f) * (h4 - s.dc4));
    }
    struct State
    {
        float low1 = 0.0f, low2 = 0.0f, evenDc = 0.0f, peak = 0.0f;
        float fast = 0.0f, slow = 0.0f, silkDc = 0.0f, toneLow = 0.0f;
        bool silkActive = false;
        SelectiveState selectiveBand;
    };
    std::array<State, 2> states {};
};
}
