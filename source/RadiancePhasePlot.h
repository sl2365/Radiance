#pragma once
#include <algorithm>
#include <cmath>

namespace radiancefx::phaseplot
{
// Editor-only geometry for the wrapped frequency response. A wrap isn't a
// change of the audio response: it is the discontinuity of the +/-180 scale.
constexpr double pi = 3.14159265358979323846;
struct Wrap
{
    bool crosses = false;
    double fraction = 0.0;
    double boundary = 0.0;
};

inline Wrap crossing(double previous, double current) noexcept
{
    const double delta = current - previous;
    if (std::abs(delta) <= pi) return {};
    const double boundary = delta > 0.0 ? -pi : pi;
    const double unwrapped = current + (delta > 0.0 ? -2.0 * pi : 2.0 * pi);
    const double distance = unwrapped - previous;
    const double fraction = std::abs(distance) > 1.0e-12
        ? std::clamp((boundary - previous) / distance, 0.0, 1.0) : 0.5;
    return { true, fraction, boundary };
}

struct ColumnSampling
{
    int subdivisions = 3;
    bool dense = false;
};

inline ColumnSampling columnSampling(double frequencySpan, double delaySeconds) noexcept
{
    const double cycles = frequencySpan * std::abs(delaySeconds);
    // Resolve rapid comb/phase oscillations on the logarithmic axis. When
    // one period approaches a pixel, draw the column's range, not an aliased
    // false waveform. All calculation happens in the visible editor only.
    return { std::max(3, static_cast<int>(std::ceil(cycles * 32.0))), cycles >= 0.75 };
}
}
