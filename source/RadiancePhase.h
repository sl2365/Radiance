#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>

namespace radiancefx
{
// Frequency-selective allpass cascades, phase-derived tonal enhancement,
// side-only stereo processing, and manual differential channel alignment.
class Phase
{
public:
    // Preserve the first three choice indices from v0.1.12.
    enum Mode { rotation, contour, stereoPhase, dispersion, alignment, count };
    using Weights = std::array<float, count>;
    struct Settings
    {
        float amount = 0.0f, g = 0.1f, damping = 1.4f, stages = 2.0f;
        float colour = 0.8f, delaySamples = 0.0f, spread = 0.65f;
    };
    struct Response
    {
        std::complex<double> main { 1.0, 0.0 };
        std::complex<double> generatedSide {};
    };

    static float tuning(float frequency, double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        const double hz = std::min(static_cast<double>(std::clamp(frequency, 40.0f, 6000.0f)), sr * 0.42);
        return static_cast<float>(std::tan(pi * hz / sr));
    }

    static float dampingForQ(float q) noexcept { return 1.0f / std::clamp(q, 0.25f, 4.0f); }

    void reset() noexcept
    {
        centralL = {}; centralR = {}; dispersedL = {}; dispersedR = {};
        sideFilter = {}; midFilter = {};
        delay.reset();
    }

    void process(float& left, float& right, bool stereo, const Settings& s,
                 const Weights& w) noexcept
    {
        if (s.amount <= 0.0f) return;
        const float dryL = left, dryR = stereo ? right : left;
        const float rotateFactor = s.amount * rotationMix(s.colour);
        const float contourFactor = s.amount * contourMix(s.colour);

        if (w[rotation] > 0.0f || w[contour] > 0.0f)
        {
            const float n = w[rotation] > 0.0f ? s.stages : 1.0f;
            const auto l = centralL.process(dryL, s.g, s.damping, n, false);
            left += w[rotation] * rotateFactor * (l.last - dryL)
                  + w[contour] * contourFactor * (dryL - l.first);
            if (stereo)
            {
                const auto r = centralR.process(dryR, s.g, s.damping, n, false);
                right += w[rotation] * rotateFactor * (r.last - dryR)
                       + w[contour] * contourFactor * (dryR - r.first);
            }
            else centralR = {};
        }
        else if (centralL.running || centralR.running) { centralL = {}; centralR = {}; }

        if (w[dispersion] > 0.0f)
        {
            const float n = s.stages;
            const float gain = w[dispersion] * rotateFactor;
            left += gain * (dispersedL.process(dryL, s.g, s.damping, n, true).last - dryL);
            if (stereo) right += gain * (dispersedR.process(dryR, s.g, s.damping, n, true).last - dryR);
            else dispersedR = {};
        }
        else if (dispersedL.running || dispersedR.running) { dispersedL = {}; dispersedR = {}; }

        if (stereo && w[stereoPhase] > 0.0f)
        {
            const float side = 0.5f * (dryL - dryR);
            const float mid = 0.5f * (dryL + dryR);
            const float rotatedSide = sideFilter.process(side, s.g, s.damping);
            const float generated = s.spread > 0.0f
                ? spreadGain * s.spread * (mid - midFilter.process(mid, s.g, s.damping)) : 0.0f;
            if (s.spread <= 0.0f && midFilter.running) midFilter = {};
            const float delta = w[stereoPhase] * (rotateFactor * (rotatedSide - side)
                + s.amount * generated);
            // This path modifies side only, including when new side is
            // generated from mono material, so the mid signal is preserved.
            left += delta; right -= delta;
        }
        else if (sideFilter.running || midFilter.running) { sideFilter = {}; midFilter = {}; }

        if (stereo && w[alignment] > 0.0f)
        {
            float delayedL = dryL, delayedR = dryR;
            delay.process(delayedL, delayedR, s.delaySamples);
            const float mix = s.amount * w[alignment];
            left += mix * (delayedL - dryL); right += mix * (delayedR - dryR);
        }
        else if (delay.valid > 0) delay.reset();

        if (!stereo) right = left;
    }

    // Exact complex response of the selected frozen settings. Used only by
    // the editor/tests, not by the audio loop. For Stereo Phase the main
    // curve represents side-to-side and generatedSide represents mid-to-side.
    static Response response(Mode mode, const Settings& s, double hz, double sampleRate) noexcept
    {
        const double sr = std::max(1.0, sampleRate);
        const double omega = 2.0 * pi * std::clamp(hz, 0.0, sr * 0.499) / sr;
        const double warped = std::tan(0.5 * omega);
        const std::complex<double> unity { 1.0, 0.0 };
        const auto ap = [&](float g)
        {
            const double g2 = static_cast<double>(g) * g;
            const double real = g2 - warped * warped;
            const double imag = static_cast<double>(s.damping) * g * warped;
            return std::complex<double>(real, -imag) / std::complex<double>(real, imag);
        };
        const auto cascade = [&](bool dispersed)
        {
            const double n = std::clamp(static_cast<double>(s.stages), 1.0, 4.0);
            const auto whole = static_cast<int>(n);
            const double fraction = n - whole;
            auto h = unity;
            for (int i = 0; i < whole; ++i) h *= ap(stageTuning(s.g, i, dispersed));
            if (fraction > 0.0 && whole < 4)
                h *= unity + fraction * (ap(stageTuning(s.g, whole, dispersed)) - unity);
            return h;
        };

        const double amount = s.amount;
        switch (mode)
        {
            case rotation: return { unity + amount * rotationMix(s.colour) * (cascade(false) - unity), {} };
            case contour: return { unity + amount * contourMix(s.colour) * (unity - ap(s.g)), {} };
            case stereoPhase:
                return { unity + amount * rotationMix(s.colour) * (ap(s.g) - unity),
                         amount * spreadGain * s.spread * (unity - ap(s.g)) };
            case dispersion: return { unity + amount * rotationMix(s.colour) * (cascade(true) - unity), {} };
            case alignment:
            {
                const double samples = std::min(std::abs(static_cast<double>(s.delaySamples)), static_cast<double>(delayCapacity - 2));
                const double whole = std::floor(samples), fraction = samples - whole;
                const auto h = std::polar(1.0, -omega * whole)
                    * (1.0 - fraction + fraction * std::polar(1.0, -omega));
                return { unity + amount * (h - unity), {} };
            }
            default: return {};
        }
    }

private:
    static constexpr double pi = 3.14159265358979323846;
    static constexpr float spreadGain = 0.65f;
    static constexpr std::size_t delayCapacity = 4096;
    static float rotationMix(float colour) noexcept { return 1.0f + 0.75f * colour; }
    static float contourMix(float colour) noexcept { return colour >= 0.0f ? 1.5f * colour : 0.5f * colour; }
    static float stageTuning(float g, int stage, bool dispersed) noexcept
    {
        constexpr std::array<float, 4> ratios { 0.55f, 1.7f, 0.25f, 3.0f };
        return dispersed ? std::min(g * ratios[static_cast<std::size_t>(stage)], 3.89f) : g;
    }

    struct Allpass
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        float lastG = -1.0f, lastK = -1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        bool running = false;

        float process(float input, float g, float k) noexcept
        {
            if (g != lastG || k != lastK)
            {
                a1 = 1.0f / (1.0f + g * (g + k));
                a2 = g * a1; a3 = g * a2;
                lastG = g; lastK = k;
            }
            const float v3 = input - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            running = true;
            return input - 2.0f * k * v1;
        }
    };
    struct Chain
    {
        struct Output { float first, last; };
        std::array<Allpass, 4> stages {};
        bool running = false;

        Output process(float input, float g, float k, float count, bool dispersed) noexcept
        {
            const float n = std::clamp(count, 1.0f, 4.0f);
            const int whole = static_cast<int>(n);
            const float fraction = n - static_cast<float>(whole);
            const int active = whole + (fraction > 0.0f && whole < 4 ? 1 : 0);
            const float first = stages[0].process(input, stageTuning(g, 0, dispersed), k);
            float x = first;
            for (int i = 1; i < active; ++i)
            {
                const float y = stages[static_cast<std::size_t>(i)].process(x, stageTuning(g, i, dispersed), k);
                x = i < whole ? y : x + fraction * (y - x);
            }
            for (int i = active; i < 4; ++i)
                if (stages[static_cast<std::size_t>(i)].running) stages[static_cast<std::size_t>(i)] = {};
            running = true;
            return { first, x };
        }
    };
    struct Delay
    {
        std::array<float, delayCapacity> l {}, r {};
        std::size_t pos = 0, valid = 0;
        void reset() noexcept { pos = valid = 0; } // stale samples cannot be read
        float read(const std::array<float, delayCapacity>& buffer, float samples) const noexcept
        {
            const float d = std::clamp(samples, 0.0f, static_cast<float>(delayCapacity - 2));
            const auto whole = static_cast<std::size_t>(d);
            const float frac = d - static_cast<float>(whole);
            const auto a = whole < valid ? buffer[(pos + delayCapacity - whole) % delayCapacity] : 0.0f;
            const auto b = whole + 1 < valid ? buffer[(pos + delayCapacity - whole - 1) % delayCapacity] : 0.0f;
            return a + frac * (b - a);
        }
        void process(float& left, float& right, float samples) noexcept
        {
            l[pos] = left; r[pos] = right;
            valid = std::min(valid + 1, delayCapacity);
            if (samples < 0.0f) left = read(l, -samples);
            else if (samples > 0.0f) right = read(r, samples);
            pos = (pos + 1) % delayCapacity;
        }
    };
    Chain centralL, centralR, dispersedL, dispersedR;
    Allpass sideFilter, midFilter;
    Delay delay;
};
}
