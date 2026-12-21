#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "RadianceKickQuality.h"

namespace radiancefx
{
// Original, zero-latency tone stage for isolated kick material.
// Independent of Shape so existing kick presets with Tone at zero are exact.
class KickTone
{
public:
    struct Settings
    {
        float frequency = 55.0f, lowCut = 0.0f;
        // Signed linear gain changes: 0 is neutral, -12 dB = -0.749,
        // +12 dB = +2.981. Convert once per block, ramp in the processor.
        float low = 0.0f, mid = 0.0f, air = 0.0f;
        float depth = 0.0f, heat = 0.0f;
    };
    static float gainDelta(float dB) noexcept
    {
        return dB == 0.0f ? 0.0f : std::pow(10.0f, std::clamp(dB, -12.0f, 12.0f) * 0.05f) - 1.0f;
    }
    void prepare(double sr, int qualityChoice = 0) noexcept
    {
        rate = std::max(1000.0, sr);
        quality.prepare(rate, qualityChoice);
        lowCoefficient = pole(110.0f);
        airCoefficient = pole(3500.0f);
        midTuning = tune(420.0f, 0.85f);
        depthAttack = timeCoefficient(0.0015);
        depthRelease = timeCoefficient(0.065);
        reset();
    }
    void reset() noexcept
    {
        quality.reset();
        channels = {};
        depthEnvelope = 0.0f;
        lastFrequency = lastCut = -1.0f;
        updateCountdown = 0;
        depthRunning = cutRunning = false;
    }
    void setQuality(int choice, bool active) noexcept { quality.setChoice(choice, active); }
    void process(float& l, float& r, bool stereo, const Settings& s) noexcept
    {
        const bool depthActive = s.depth > 0.0f;
        const bool cutActive = s.lowCut > 0.0f;
        // When a path becomes active, update immediately. During modulation,
        // cache all variable filter coefficients at a 16-sample control rate.
        if (updateCountdown-- <= 0 || depthActive != depthRunning || cutActive != cutRunning)
        {
            updateCountdown = 15;
            if (depthActive)
            {
                const float f = std::clamp(s.frequency, 25.0f, 150.0f);
                if (f != lastFrequency)
                {
                    lastFrequency = f;
                    depthFundamental = tune(f, 1.35f);
                    depthHarmonic = tune(2.0f * f, 1.1f);
                }
            }
            if (cutActive)
            {
                const float f = std::clamp(s.lowCut, 1.0f, 120.0f);
                if (f != lastCut)
                {
                    lastCut = f;
                    cutTuning = tune(f, 0.70710678f);
                }
            }
        }
        if (depthActive)
        {
            const float p = stereo ? std::max(std::abs(l), std::abs(r)) : std::abs(l);
            depthEnvelope += (p > depthEnvelope ? depthAttack : depthRelease) * (p - depthEnvelope);
        }
        else if (depthRunning)
        {
            depthEnvelope = 0.0f;
            for (auto& c : channels) { c.fundamental = {}; c.harmonic = {}; }
        }
        if (!cutActive && cutRunning)
            for (auto& c : channels) c.cut = {};
        depthRunning = depthActive;
        cutRunning = cutActive;
        quality.beginFrame(s.heat > 0.0f);
        l = shape(l, channels[0], s, 0);
        if (stereo) r = shape(r, channels[1], s, 1);
        else r = l;
    }
private:
    struct Tuning { float a1 = 1, a2 = 0, a3 = 0, k = 1; };
    struct State
    {
        float z1 = 0, z2 = 0;
        struct Output { float band, high; };
        Output process(float x, const Tuning& t) noexcept
        {
            const float v3 = x - z2;
            const float v1 = t.a1 * z1 + t.a2 * v3;
            const float v2 = z2 + t.a2 * z1 + t.a3 * v3;
            z1 = 2.0f * v1 - z1; z2 = 2.0f * v2 - z2;
            return { t.k * v1, x - t.k * v1 - v2 };
        }
    };
    struct Channel
    {
        State fundamental, harmonic, mid, cut;
        float lowState = 0.0f, airState = 0.0f;
    };
    Tuning tune(float f, float q) const noexcept
    {
        const float g = static_cast<float>(std::tan(3.141592653589793 * std::min<double>(f, rate * 0.40) / rate));
        const float k = 1.0f / q, a1 = 1.0f / (1.0f + g * (g + k));
        return { a1, g * a1, g * g * a1, k };
    }
    float pole(float frequency) const noexcept
    {
        const float g = static_cast<float>(std::tan(3.141592653589793
            * std::min<double>(frequency, rate * 0.4) / rate));
        return g / (1.0f + g);
    }
    float timeCoefficient(double seconds) const noexcept
    { return static_cast<float>(1.0 - std::exp(-1.0 / (seconds * rate))); }
    static float softCurve(float x) noexcept
    {
        // Continuous monotonic soft saturation with a rounded flat end.
        x = std::clamp(x, -3.0f, 3.0f);
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }
    float shape(float x, Channel& c, const Settings& s, int channel) noexcept
    {
        // DEPTH creates an audible upper harmonic of the tuned bass, rather
        // than duplicating Shape's SUB or THUMP. Filtering the rectified
        // signal rejects DC and high-frequency rectification artefacts.
        if (depthRunning)
        {
            const float fundamental = c.fundamental.process(x, depthFundamental).band;
            const float rectified = fundamental * fundamental
                / (0.015f + std::max(depthEnvelope, std::abs(fundamental)));
            const float harmonic = c.harmonic.process(rectified, depthHarmonic).band;
            x += 2.2f * s.depth * harmonic;
        }

        // Three broad, complementary tone bands; none implicitly clips.
        const float lowV = lowCoefficient * (x - c.lowState);
        const float low = c.lowState + lowV;
        c.lowState = low + lowV;
        x += s.low * low;
        x += s.mid * c.mid.process(x, midTuning).band;
        const float airV = airCoefficient * (x - c.airState);
        const float airLow = c.airState + airV;
        c.airState = airLow + airV;
        x += s.air * (x - airLow);

        if (s.heat > 0.0f)
        {
            const float drive = 1.0f + 2.5f * s.heat;
            const float warm = quality.shaped(x, channel, [&](float sample) noexcept
            { return softCurve(drive * sample) * ((1.0f + 0.6f * s.heat) / drive); });
            x += s.heat * (warm - x); // intentional level-compensated saturation
        }
        if (cutRunning)
        {
            // Smoothly leave true OFF at the bottom of the range, then use
            // the full second-order high-pass. No dead angular travel at OFF.
            const float high = c.cut.process(x, cutTuning).high;
            const float cutMix = std::min(s.lowCut * 0.2f, 1.0f);
            x += cutMix * (high - x);
        }
        return x;
    }
    harmonic::KickQuality quality;
    double rate = 48000.0;
    float lowCoefficient = 0, airCoefficient = 0, depthAttack = 0, depthRelease = 0;
    float depthEnvelope = 0, lastFrequency = -1, lastCut = -1;
    int updateCountdown = 0;
    bool depthRunning = false, cutRunning = false;
    Tuning midTuning, depthFundamental, depthHarmonic, cutTuning;
    std::array<Channel, 2> channels {};
};
}
