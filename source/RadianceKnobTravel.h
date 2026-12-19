#pragma once
#include <algorithm>
#include <cmath>

namespace radiancefx::knobTravel
{
// Offset exponential travel: unlike a power skew it has a finite,
// non-zero slope at both ends, while preserving the requested midpoint.
inline double curvature(double lo, double hi, double midpoint) noexcept
{
    const double r = std::clamp((midpoint - lo) / (hi - lo), 0.0001, 0.9999);
    return 2.0 * std::log((1.0 - r) / r);
}
inline double fromUnit(double lo, double hi, double k, double t) noexcept
{
    t = std::clamp(t, 0.0, 1.0);
    return lo + (hi - lo) * (std::abs(k) < 1.0e-8 ? t : std::expm1(k * t) / std::expm1(k));
}
inline double toUnit(double lo, double hi, double k, double v) noexcept
{
    const double t = std::clamp((v - lo) / (hi - lo), 0.0, 1.0);
    return std::abs(k) < 1.0e-8 ? t : std::log1p(t * std::expm1(k)) / k;
}
}
