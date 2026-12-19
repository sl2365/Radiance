#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace radiancefx::loudness
{
// Stereo/mono K-weighted loudness using 100 ms hops, the 400 ms and 3 s
// windows, and absolute/relative gated integrated measurement. The compact
// integrated histogram quantises the relative gate to 0.05 LU, not the power.
// No heap allocation or unbounded history, no work while the meter is inactive.
constexpr float unavailable = -120.0f;
struct Reading { float momentary = unavailable, shortTerm = unavailable, integrated = unavailable; };
inline float fromPower(double power) noexcept
{
    return power > 1.0e-12 ? static_cast<float>(-0.691 + 10.0 * std::log10(power)) : unavailable;
}
class Meter
{
public:
    void prepare(double sampleRate) noexcept
    {
        const double sr = std::max(8000.0, sampleRate);
        hopSamples = std::max(1, static_cast<int>(std::round(sr * 0.1)));
        constexpr double pi = 3.14159265358979323846;
        const double k = std::tan(pi * 1681.974450955533 / sr);
        const double vh = std::pow(10.0, 3.999843853973347 / 20.0);
        const double vb = std::pow(vh, 0.4996667741545416);
        const double q = 0.7071752369554196;
        const double d = 1.0 + k / q + k * k;
        shelf = { (vh + vb * k / q + k * k) / d, 2.0 * (k*k-vh) / d,
                  (vh - vb*k/q + k*k)/d, 2.0*(k*k-1.0)/d, (1.0-k/q+k*k)/d };
        const double h = std::tan(pi * 38.13547087602444 / sr);
        const double hq = 0.5003270373238773;
        const double hd = 1.0 + h/hq + h*h;
        highpass = { 1.0, -2.0, 1.0, 2.0*(h*h-1.0)/hd, (1.0-h/hq+h*h)/hd };
        reset();
    }
    void reset() noexcept
    {
        channel = {}; hops = {}; hopPower = 0.0; position = hopPosition = filled = 0;
        resetIntegrated(); reading = {};
    }
    void resetIntegrated() noexcept
    {
        binPower.fill(0.0); binCount.fill(0); totalPower = 0.0; totalCount = 0;
        reading.integrated = unavailable;
        integratedWarmup = position == 0 ? 4 : 5;
    }
    // True only when a new 100 ms reading is available.
    bool push(float left, float right, bool stereo) noexcept
    {
        const double l = weighted(std::isfinite(left) ? left : 0.0f, 0);
        const double r = stereo ? weighted(std::isfinite(right) ? right : 0.0f, 1) : 0.0;
        hopPower += l*l+r*r;
        if (++position < hopSamples) return false;
        hops[static_cast<std::size_t>(hopPosition)] = hopPower / hopSamples;
        hopPosition = (hopPosition + 1) % 30;
        filled = std::min(30, filled + 1);
        position = 0; hopPower = 0.0;
        reading.momentary = filled >= 4 ? fromPower(window(4)) : unavailable;
        reading.shortTerm = filled >= 30 ? fromPower(window(30)) : unavailable;
        if (integratedWarmup > 0) --integratedWarmup;
        if (integratedWarmup == 0 && filled >= 4 && reading.momentary > -70.0f)
        {
            const double power = window(4);
            const int bin = std::clamp(static_cast<int>((reading.momentary + 70.0f) * 20.0f), 0, bins - 1);
            binPower[static_cast<std::size_t>(bin)] += power;
            ++binCount[static_cast<std::size_t>(bin)];
            totalPower += power; ++totalCount;
            const float gate = std::max(-70.0f, fromPower(totalPower / static_cast<double>(totalCount)) - 10.0f);
            const int first = std::clamp(static_cast<int>(std::ceil((gate + 70.0f) * 20.0f)), 0, bins - 1);
            double sum = 0.0; std::uint64_t count = 0;
            for (int i = first; i < bins; ++i)
            { sum += binPower[static_cast<std::size_t>(i)]; count += binCount[static_cast<std::size_t>(i)]; }
            reading.integrated = count ? fromPower(sum / static_cast<double>(count)) : unavailable;
        }
        return true;
    }
    Reading values() const noexcept { return reading; }
private:
    struct Coeff { double b0=1,b1=0,b2=0,a1=0,a2=0; };
    struct State
    {
        double s1=0,s2=0;
        double run(double x,const Coeff& c) noexcept
        {
            const double y=c.b0*x+s1; s1=c.b1*x-c.a1*y+s2; s2=c.b2*x-c.a2*y;
            return y;
        }
    };
    double weighted(float x,int i) noexcept
    { auto& c=channel[static_cast<std::size_t>(i)]; return c[1].run(c[0].run(x,shelf),highpass); }
    double window(int n) const noexcept
    {
        double sum=0;
        for(int i=1;i<=n;++i)sum+=hops[static_cast<std::size_t>((hopPosition+30-i)%30)];
        return sum/n;
    }
    static constexpr int bins=2001; // -70 to +30 LUFS
    Coeff shelf,highpass;
    std::array<std::array<State,2>,2> channel {};
    std::array<double,30> hops {};
    std::array<double,bins> binPower {};
    std::array<std::uint64_t,bins> binCount {};
    double hopPower=0,totalPower=0;
    std::uint64_t totalCount=0;
    int hopSamples=4800,position=0,hopPosition=0,filled=0,integratedWarmup=4;
    Reading reading;
};
// Intentionally slow, bounded feedback. No gain chasing silence, no gain
// guarantees for programme that cannot reach the target under the ceiling.
class Target
{
public:
    void reset() noexcept { correctionDb=0.0f; }
    float update(float target, Reading reading) noexcept
    {
        if (target <= -31.0f) { reset(); return 1.0f; }
        if (reading.shortTerm > -55.0f && reading.momentary > -55.0f)
        {
            const float error=target-reading.shortTerm;
            if (std::abs(error)>0.25f)
                correctionDb=std::clamp(correctionDb+std::clamp(0.05f*error,-0.3f,0.3f),-12.0f,12.0f);
        }
        return std::pow(10.0f,correctionDb*0.05f);
    }
private: float correctionDb=0;
};
}
