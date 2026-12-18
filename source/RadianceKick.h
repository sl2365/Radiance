#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace radiancefx
{
// Input-driven kick shaping. All resonators are driven by the actual
// channel signal; no retrigger oscillator, clipping or side crossfeed.
class Kick
{
public:
    struct Settings { float frequency = 55, sub = 0, tail = 0, deboom = 0, thump = 0, click = 0; };
    void prepare(double sr) noexcept
    {
        rate = std::max(1000.0, sr);
        fastAttack = coeff(0.0015); fastRelease = coeff(0.034);
        slowAttack = coeff(0.035); slowRelease = coeff(0.095);
        maskCoeff = coeff(0.005); clickMaskCoeff = coeff(0.0008);
        holdSamples = std::max(1, static_cast<int>(rate * 0.012));
        clickCoeff = static_cast<float>(1.0 - std::exp(-6.283185307179586 * std::min(1800.0, rate * 0.22) / rate));
        reset();
    }
    void reset() noexcept
    {
        channels = {};
        fast = slow = peak = onset = clickOnset = 0;
        hold = 0; updateCountdown = 0; lastFrequency = -1;
    }
    void process(float& l, float& r, bool stereo, const Settings& s) noexcept
    {
        // Coefficients are refreshed at control rate during automation,
        // and are otherwise cached. TPT states remain continuous.
        if (updateCountdown-- <= 0)
        {
            updateCountdown = 15;
            const float f = std::clamp(s.frequency, 25.0f, 150.0f);
            if (f != lastFrequency)
            {
                lastFrequency = f;
                sub = tuning(f, 2.7f);
                ring = tuning(f, 12.0f);
                body = tuning(f * 1.30f, 0.68f);
                boom = tuning(std::clamp(f * 2.75f, 110.0f, 360.0f), 1.1f);
            }
        }
        const float p = stereo ? std::max(std::abs(l), std::abs(r)) : std::abs(l);
        if (p >= peak) { peak = p; hold = holdSamples; }
        else if (hold > 0) --hold;
        else peak += fastRelease * (p - peak);
        fast += (peak > fast ? fastAttack : fastRelease) * (peak - fast);
        slow += (fast > slow ? slowAttack : slowRelease) * (fast - slow);
        const float target = std::clamp((fast - slow) / (0.55f * fast + 0.00001f), 0.0f, 1.0f);
        onset += maskCoeff * (target - onset);
        const float clickTarget = std::clamp((peak - slow) / (0.55f * peak + 0.00001f), 0.0f, 1.0f);
        clickOnset += clickMaskCoeff * (clickTarget - clickOnset);
        const float decay = 1.0f - onset;
        l = shape(l, channels[0], s, decay);
        if (stereo) r = shape(r, channels[1], s, decay);
        else r = l;
    }
private:
    struct Tuning { float a1 = 1, a2 = 0, a3 = 0, k = 1; };
    struct Band
    {
        float z1 = 0, z2 = 0;
        float process(float x, const Tuning& t) noexcept
        {
            const float v3 = x - z2;
            const float v1 = t.a1 * z1 + t.a2 * v3;
            const float v2 = z2 + t.a2 * z1 + t.a3 * v3;
            z1 = 2.0f * v1 - z1; z2 = 2.0f * v2 - z2;
            return t.k * v1; // unity response at centre frequency
        }
    };
    struct Channel { Band sub, ring, body, boom; float clickLP = 0; };
    Tuning tuning(float f, float q) const noexcept
    {
        const float g = static_cast<float>(std::tan(3.141592653589793 * std::min<double>(f, rate * 0.40) / rate));
        const float k = 1.0f / q, a1 = 1.0f / (1.0f + g * (g + k));
        return { a1, g * a1, g * g * a1, k };
    }
    float coeff(double seconds) const noexcept
    { return static_cast<float>(1.0 - std::exp(-1.0 / (seconds * rate))); }
    float shape(float x, Channel& c, const Settings& s, float decay) noexcept
    {
        const float low = c.sub.process(x, sub);
        const float held = c.ring.process(x, ring);
        const float punch = c.body.process(x, body);
        const float mud = c.boom.process(x, boom);
        c.clickLP += clickCoeff * (x - c.clickLP);
        const float edge = x - c.clickLP;
        // TAIL negative reduces the original bass body during decay;
        // positive feeds a narrower, longer-decaying tuned resonance.
        const float tail = s.tail >= 0 ? 3.5f * s.tail * held
                                       : 0.92f * s.tail * (0.65f * low + 0.35f * punch);
        return x + 1.8f * s.sub * low + decay * tail
            - 0.92f * s.deboom * (0.25f + 0.75f * decay) * mud
            + 2.5f * s.thump * onset * punch
            + 3.5f * s.click * clickOnset * edge;
    }
    double rate = 48000;
    float fastAttack = 0, fastRelease = 0, slowAttack = 0, slowRelease = 0, maskCoeff = 0, clickMaskCoeff = 0, clickCoeff = 0;
    float fast = 0, slow = 0, peak = 0, onset = 0, clickOnset = 0, lastFrequency = -1;
    int hold = 0, holdSamples = 576, updateCountdown = 0;
    Tuning sub, ring, body, boom;
    std::array<Channel, 2> channels {};
};
}
