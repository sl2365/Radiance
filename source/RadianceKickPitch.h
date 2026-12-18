#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

namespace radiancefx::kickpitch
{
// Editor-only pitch estimate for a single kick. Decimate with averaged
// samples, then use normalized autocorrelation on the strongest channel.
// Prefer the first strong periodic maximum, not a lower octave.
inline std::optional<float> estimate(const float* input, std::size_t n, double sr) noexcept
{
    if (sr < 1000.0 || n < 32) return {};
    constexpr int capacity = 1024;
    std::array<float, capacity> x {};
    const int stride = std::max(1, static_cast<int>(std::round(sr / 2000.0)));
    const double fs = sr / stride;
    const int count = std::min(capacity, static_cast<int>(n / stride));
    const int minLag = std::max(2, static_cast<int>(std::floor(fs / 150.0)));
    const int maxLag = std::min(200, static_cast<int>(std::ceil(fs / 25.0)));
    if (count < 2 * maxLag + 4) return {};
    // Two gentle poles remove click/upper partials before correlation.
    const float lowCoeff = static_cast<float>(1.0 - std::exp(-6.283185307179586 * 190.0 / fs));
    const float dcCoeff = static_cast<float>(1.0 - std::exp(-6.283185307179586 * 12.0 / fs));
    float lp = 0, lp2 = 0, dc = 0;
    const std::size_t start = n - static_cast<std::size_t>(count * stride);
    double energy = 0;
    for (int i = 0; i < count; ++i)
    {
        float sum = 0;
        for (int j = 0; j < stride; ++j) sum += input[start + static_cast<std::size_t>(i * stride + j)];
        lp += lowCoeff * (sum / stride - lp);
        lp2 += lowCoeff * (lp - lp2); dc += dcCoeff * (lp2 - dc);
        x[i] = lp2 - dc;
        energy += x[i] * x[i];
    }
    if (energy / count < 1.0e-8) return {};
    // A kick commonly sweeps down sharply in its first milliseconds.
    // Prefer the more periodic decay after the strongest low-band peak.
    // If there is not yet enough decay, retry progressively earlier
    // regions or wait for the next rolling buffer. All analysis is bounded.
    const auto strongest = static_cast<int>(std::max_element(x.begin(), x.begin() + count,
        [](float a, float b) { return std::abs(a) < std::abs(b); }) - x.begin());
    const auto analyse = [&](int first) -> std::optional<float>
    {
        const int length = count - first;
        const int upperLag = std::min(maxLag, (length - 4) / 2);
        if (length < static_cast<int>(fs * 0.035) || upperLag < minLag) return {};
        double segmentEnergy = 0;
        for (int i = first; i < count; ++i) segmentEnergy += x[i] * x[i];
        if (segmentEnergy < energy * 0.035 || segmentEnergy / length < 1.0e-8) return {};
        std::array<double, 202> corr {};
        for (int lag = minLag - 1; lag <= upperLag + 1; ++lag)
        {
            double a = 0, b = 0, ab = 0;
            for (int i = first + lag; i < count; ++i)
            { const double u = x[i], v = x[i-lag]; a += u*u; b += v*v; ab += u*v; }
            corr[lag] = a > segmentEnergy * 0.08 && b > segmentEnergy * 0.08 ? ab / std::sqrt(a*b) : 0;
        }
        for (int lag = minLag; lag <= upperLag; ++lag)
        {
            if (corr[lag] < 0.72 || corr[lag] < corr[lag-1] || corr[lag] < corr[lag+1]) continue;
            const double denom = corr[lag-1] - 2 * corr[lag] + corr[lag+1];
            const double offset = std::abs(denom) > 1.0e-9
                ? std::clamp(0.5 * (corr[lag-1] - corr[lag+1]) / denom, -0.5, 0.5) : 0.0;
            const double f = fs / (lag + offset);
            if (f >= 24.5 && f <= 151.0) return static_cast<float>(std::clamp(f, 25.0, 150.0));
        }
        return {};
    };
    for (const double delay : { 0.045, 0.025, 0.010 })
    {
        const int first = strongest + static_cast<int>(fs * delay);
        if (first < count)
            if (const auto result = analyse(first)) return result;
    }
    if (const auto result = analyse(0)) return result;
    return {};
}
}
