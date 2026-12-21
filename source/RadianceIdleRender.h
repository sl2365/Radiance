#pragma once
#include <algorithm>
#include <cmath>

namespace radiancefx::idle
{
// Only eligible after the processor has checked every stage, capture,
// latency transition, monitor, gate and output-control ramp at block start.
// Match the ordinary zero-latency PathOutput render at neutral wet input.
inline float sanitise(float x) noexcept
{
    return std::isfinite(x) ? std::clamp(x, -64.0f, 64.0f) : 0.0f;
}
inline float render(float x, float mix, float gain, float bypass) noexcept
{
    const float wet = x * 1.0f;
    float y = gain * (x * (1.0f - mix) + wet * mix);
    return sanitise(y + (x - y) * bypass);
}
inline void renderBlock(float* samples, int count, float mix, float gain, float bypass) noexcept
{
    if (mix == 1.0f && gain == 1.0f && bypass == 0.0f)
    {
        // The full path produces positive zero from signed zero. The add
        // preserves that behaviour and the host's denormal handling, while
        // retaining the same non-finite/overrange sample sanitation.
        for (int n = 0; n < count; ++n)
            samples[n] = sanitise(samples[n] + 0.0f);
    }
    else
    {
        for (int n = 0; n < count; ++n)
            samples[n] = render(samples[n], mix, gain, bypass);
    }
}
}
