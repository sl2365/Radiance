#pragma once
#include <algorithm>
#include "RadianceHarmonicResampler.h"

namespace radiancefx::harmonic
{
// One independent stateless-curve quality bank per nonlinear stage.
// The causal FIR processes only the shaped wet branch; the outer blend,
// envelopes, tone filters and project latency stay at the host rate.
class KickQuality
{
public:
    void prepare(double sr, int choice) noexcept
    {
        step = 1.0f / static_cast<float>(std::max(1.0, 0.020 * sr));
        target = std::clamp(choice, 0, 2);
        reset();
    }
    void reset() noexcept
    {
        two.reset(); four.reset();
        weights = {}; weights[static_cast<std::size_t>(target)] = 1.0f;
        running = false;
    }
    void setChoice(int choice, bool active) noexcept
    {
        choice = std::clamp(choice, 0, 2);
        if (choice == target) return;
        target = choice;
        if (!active || !running) reset();
    }
    // Advance once per stereo frame. Never run either FIR at neutral.
    void beginFrame(bool active) noexcept
    {
        if (!active)
        {
            if (running) reset();
            return;
        }
        running = true;
        if (weights[static_cast<std::size_t>(target)] == 1.0f) return;
        float moved = 0.0f;
        for (int i = 0; i < 3; ++i)
        {
            if (i == target) continue;
            auto& weight = weights[static_cast<std::size_t>(i)];
            const float before = weight;
            const float change = std::min(weight, step);
            weight -= change;
            moved += change;
            if (before > 0.0f && weight == 0.0f)
            {
                if (i == 1) two.reset();
                if (i == 2) four.reset();
            }
        }
        auto& selected = weights[static_cast<std::size_t>(target)];
        selected = std::min(1.0f, selected + moved);
        if (weights[static_cast<std::size_t>((target + 1) % 3)] == 0.0f
            && weights[static_cast<std::size_t>((target + 2) % 3)] == 0.0f)
            selected = 1.0f;
    }
    template<class Curve>
    float shaped(float input, int channel, Curve&& curve) noexcept
    {
        if (weights[0] == 1.0f && weights[1] == 0.0f && weights[2] == 0.0f)
            return curve(input);
        float wet = weights[0] * curve(input);
        if (weights[1] > 0.0f)
            wet += weights[1] * two.generated(input, channel, coefficients2x, curve);
        if (weights[2] > 0.0f)
            wet += weights[2] * four.generated(input, channel, coefficients4x, curve);
        return wet;
    }
    bool native() const noexcept { return weights[0] == 1.0f && weights[1] == 0.0f && weights[2] == 0.0f; }
private:
    ResidualResampler<2, coefficients2x.size()> two;
    ResidualResampler<4, coefficients4x.size()> four;
    std::array<float, 3> weights {1, 0, 0};
    int target = 0;
    float step = 1.0f / 960.0f;
    bool running = false;
};
}
