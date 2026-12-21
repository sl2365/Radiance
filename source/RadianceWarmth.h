#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace radiancefx
{
// Frequency-selective, parallel analogue-inspired enhancement. The
// previous three algorithms remain exact at neutral advanced settings.
class Warmth
{
public:
    enum Mode { tape, transformer, tube, bloom, console, count };
    using Weights = std::array<float, count>;
    struct Settings
    {
        float drive = 0.5f, shape = 0.0f, tone = 0.0f, dynamics = 0.0f;
        float comp = 0.5f, bias = 0.0f, body = 0.5f;
    };

    struct ShapeValues
    {
        float soft=0.0f, odd=0.0f, even=0.0f, smooth=0.0f;
    };
    struct Shaper
    {
        float peak=0.0f, evenDc=0.0f;
        ShapeValues evaluate(float low, float peakDecay, float dcStep,
                             const Settings& controls, const Weights& weights) noexcept
        {
            const float body=std::clamp(low,-4.0f,4.0f);
            const float magnitude=std::abs(body);
            peak=std::max(magnitude,peak*peakDecay);
            const float n=body/std::max(peak,0.00001f);
            const float square=n*n;
            const float drive=2.0f*controls.drive-1.0f;
            ShapeValues v;
            if(weights[tape]>0.0f)
            {
                const float curve=(2.0f+1.2f*drive)*(0.5f+controls.comp);
                v.soft=body*((4.8f*(1.0f+0.5f*drive))/(1.0f+curve*square)-0.9f);
            }
            const bool needsOdd=weights[transformer]>0.0f || weights[console]>0.0f
                || weights[bloom]>0.0f || (weights[tube]>0.0f && controls.bias<0.0f);
            v.odd=needsOdd?body*(square-0.75f):0.0f;
            if(weights[tube]>0.0f || weights[console]>0.0f || weights[bloom]>0.0f)
            {
                const float rectified=body*n*(1.0f+0.45f*drive*(1.0f-std::abs(n)));
                evenDc+=dcStep*(rectified-evenDc);
                v.even=rectified-evenDc;
            }
            else evenDc=0.0f;
            if(weights[console]>0.0f)
                v.smooth=body*(2.8f/(1.0f+(1.2f+0.7f*drive)*square)-0.25f);
            return v;
        }
    };

    // The quality correction contains only the nonlinear curve outputs.
    // Linear body/band lift, detector dynamics and tape darkening stay local.
    static float nonlinearSum(const ShapeValues& v,const Settings& c,const Weights& w) noexcept
    {
        const float drive=2.0f*c.drive-1.0f;
        const float harmonicDrive=1.0f+0.9f*drive;
        float delta=0.0f;
        if(w[tape]>0.0f)delta+=w[tape]*v.soft;
        if(w[transformer]>0.0f)delta+=w[transformer]*(2.2f*harmonicDrive*v.odd);
        if(w[tube]>0.0f)
        {
            const float oddBias=2.4f*std::max(0.0f,-c.bias)*v.odd;
            delta+=w[tube]*(3.5f*harmonicDrive*(1.0f+c.bias)*v.even+harmonicDrive*oddBias);
        }
        if(w[console]>0.0f)
        {
            const float harmonics=harmonicDrive*(2.0f*(1.0f+c.bias)*v.even
                +2.4f*(1.0f-c.bias)*v.odd);
            delta+=w[console]*(v.smooth+harmonics);
        }
        if(w[bloom]>0.0f)delta+=w[bloom]*(harmonicDrive*(1.35f*v.even+1.1f*v.odd));
        return delta;
    }

    void prepare(double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        peakDecay = static_cast<float>(std::exp(-1.0 / (sr * 0.065)));
        dcStep = static_cast<float>(-std::expm1(-6.283185307179586 * 18.0 / sr));
        fastStep = static_cast<float>(-std::expm1(-1.0 / (sr * 0.006)));
        slowStep = static_cast<float>(-std::expm1(-1.0 / (sr * 0.080)));
        const float toneG = static_cast<float>(std::tan(3.141592653589793 * std::min(1800.0, sr * 0.2) / sr));
        toneCoefficient = toneG / (1.0f + toneG);
        reset();
    }
    void reset() noexcept { states = {}; }

    static float tuning(float frequency, double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        const double hz = std::min(static_cast<double>(std::clamp(frequency, 150.0f, 2400.0f)), sr * 0.09);
        return static_cast<float>(std::tan(3.141592653589793 * hz / sr));
    }

    float generated(float input, int channel, float g, const Settings& controls,
                    const Weights& weights) noexcept
    {
        return generatedWithShaper(input,channel,g,controls,weights,
            [](float,const ShapeValues&) noexcept { return 0.0f; });
    }
    template<class Quality>
    float generatedWithShaper(float input, int channel, float g, const Settings& controls,
                    const Weights& weights, Quality&& quality) noexcept
    {
        auto& s = states[static_cast<std::size_t>(std::clamp(channel, 0, 1))];
        // One shared TPT low/band filter. Positive SHAPE focuses the cutoff;
        // negative SHAPE broadens it. Zero reproduces original damping.
        constexpr float originalDamping = 1.41421356237f;
        const float damping = originalDamping - controls.shape
            * (controls.shape >= 0.0f ? 0.80f : 0.95f);
        const float a = 1.0f / (1.0f + g * (g + damping));
        const float band = a * (s.ic1 + g * (input - s.ic2));
        const float low = s.ic2 + g * band;
        s.ic1 = 2.0f * band - s.ic1;
        s.ic2 = 2.0f * low - s.ic2;
        const float body = std::clamp(low, -4.0f, 4.0f);
        const float magnitude = std::abs(body);
        const auto shape=s.shaper.evaluate(low,peakDecay,dcStep,controls,weights);
        const float drive = 2.0f * controls.drive - 1.0f;
        const float harmonicDrive = 1.0f + 0.9f * drive;
        s.fast += fastStep * (magnitude - s.fast);
        s.slow += slowStep * (magnitude - s.slow);
        const bool useDynamics = controls.dynamics != 0.0f || weights[bloom] > 0.0f;
        const float contrast = useDynamics
            ? std::clamp((s.fast - s.slow) / (s.fast + s.slow + 0.00001f), -1.0f, 1.0f)
            : 0.0f;
        const float attack = std::max(0.0f, contrast), sustain = std::max(0.0f, -contrast);
        float delta = 0.0f, tapeDarkening = 0.0f;

        if (weights[tape] > 0.0f)
        {
            // DRIVE changes curve and harmonic density; COMP scales the
            // rational compression knee, rather than applying a dry limiter.
            const float soft = shape.soft;
            const float darkness = 0.35f * (1.0f - controls.tone);
            tapeDarkening = -weights[tape] * darkness * (input - low);
            delta += weights[tape] * soft;
        }

        const float odd = shape.odd;
        if (weights[transformer] > 0.0f)
        {
            // BODY crossfades deep weight and tuned resonance. At 50%
            // the original 0.85 low + 2.7 band gains are exactly restored.
            const float deepGain = 1.7f * (1.0f - controls.body);
            const float focusedGain = 5.4f * controls.body;
            delta += weights[transformer] * (deepGain * body + focusedGain * band
                + 2.2f * harmonicDrive * odd);
        }

        const float even = shape.even;

        if (weights[tube] > 0.0f)
        {
            // Bias changes even/odd balance without adding static DC.
            const float oddBias = 2.4f * std::max(0.0f, -controls.bias) * odd;
            delta += weights[tube] * (1.35f * body
                + 3.5f * harmonicDrive * (1.0f + controls.bias) * even
                + harmonicDrive * oddBias);
        }
        if (weights[console] > 0.0f)
        {
            // Smooth symmetric compression with a controllable even/odd
            // component; no tape-style attenuation of the dry upper band.
            const float smooth = shape.smooth;
            const float harmonics = harmonicDrive * (2.0f * (1.0f + controls.bias) * even
                + 2.4f * (1.0f - controls.bias) * odd);
            delta += weights[console] * (smooth + harmonics);
        }
        if (weights[bloom] > 0.0f)
        {
            // Level-dependent low-mid weight, accentuating body and quiet
            // decays while restraining large attacks. COMP controls the
            // amount of programme-level compression of the added signal.
            const float lift = (2.8f + 2.6f * sustain - 1.55f * attack)
                / (1.0f + 3.5f * controls.comp * s.slow);
            delta += weights[bloom] * (lift * body + harmonicDrive * (1.35f * even + 1.1f * odd));
        }
        const float correction=quality(low,shape);
        if(correction!=0.0f)delta+=correction;
        if (controls.dynamics != 0.0f)
        {
            const float gain = controls.dynamics >= 0.0f
                ? 1.0f + controls.dynamics * (2.0f * attack - 0.78f * sustain)
                : 1.0f - controls.dynamics * (2.0f * sustain - 0.78f * attack);
            delta *= gain;
        }
        // Shape only the added body/harmonic content. Tape's existing
        // darkening has its own tone-dependent coefficient above.
        const float v = toneCoefficient * (delta - s.toneLow);
        const float lp = s.toneLow + v;
        s.toneLow = lp + v;
        if (controls.tone < 0.0f) delta += -controls.tone * (lp - delta);
        else if (controls.tone > 0.0f) delta += 1.6f * controls.tone * (delta - lp);
        return delta + tapeDarkening;
    }

    // Original standalone entry point.
    float generated(float input, int channel, float g, const Weights& weights) noexcept
    { return generated(input, channel, g, Settings {}, weights); }

private:
    struct State
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        Shaper shaper;
        float fast = 0.0f, slow = 0.0f, toneLow = 0.0f;
    };
    std::array<State, 2> states {};
    float peakDecay = 0.0f, dcStep = 0.0f, fastStep = 0.0f, slowStep = 0.0f, toneCoefficient = 0.0f;
};
}
