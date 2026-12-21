#include "../source/RadianceTransient.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using T = radiancefx::Transient;
constexpr double pi = 3.14159265358979323846;
static float programme(double t)
{
    const double phase = std::fmod(t, 0.5);
    const double env = std::min(1.0, phase / 0.003) * std::exp(-phase * 8.0);
    return static_cast<float>(0.22 * env * (0.65 * std::sin(2*pi*103*t)
        + 0.25 * std::sin(2*pi*827*t) + 0.1 * std::sin(2*pi*3203*t)));
}

static void audition(double sr, int mode)
{
    T all, onset, body, neutral, adaptiveCompare;
    for (auto* e : { &all, &onset, &body, &neutral, &adaptiveCompare }) e->prepare(sr);
    T::Weights w{}; w[mode] = 1.0f;
    T::Weights classic{}; classic[T::classic] = 1.0f;
    T::Settings settings{};
    settings.highAttack = 0.4f; settings.highSustain = -0.3f;
    T::Settings a = settings, b = settings, z{};
    a.auditionAttack = 1.0f; b.auditionSustain = 1.0f;
    double earlyA = 0, earlyB = 0, lateA = 0, lateB = 0, difference = 0;
    for (int n = 0; n < int(sr * 2); ++n)
    {
        const double t = n/sr, phase = std::fmod(t, 0.5);
        const float x = programme(t);
        float l = x, r = -x, la = x, ra = -x, lb = x, rb = -x, ln = x, rn = -x, lc=x, rc=-x;
        all.process(l,r,true,0.5f,-0.4f,settings,w);
        onset.process(la,ra,true,0.5f,-0.4f,a,w);
        body.process(lb,rb,true,0.5f,-0.4f,b,w);
        neutral.process(ln,rn,true,0,0,z,w);
        adaptiveCompare.process(lc,rc,true,0.5f,-0.4f,settings,classic);
        assert(std::isfinite(l) && r == -l && ra == -la && rb == -lb);
        assert(std::abs(l - (la+lb)) < 0.000002f);
        assert(ln == x && rn == -x);
        difference += std::abs(l-lc);
        if (t > 0.5)
        {
            if (phase < 0.025) { earlyA += la*la; earlyB += lb*lb; }
            if (phase > 0.15 && phase < 0.35) { lateA += la*la; lateB += lb*lb; }
        }
    }
    assert(earlyA > earlyB && lateB > lateA);
    if (mode == T::adaptive) assert(difference > 1.0);
}

static double bandRatio(double sr, double hz, bool low)
{
    T e; e.prepare(sr); T::Weights w{}; w[T::multiband] = 1.0f;
    T::Settings s{}; s.detectorCoefficient = T::frequencyCoefficient(1000, sr);
    s.highSustain = low ? 0.0f : -1.0f;
    double in = 0, out = 0;
    for (int n=0; n<int(sr*1.5); ++n)
    {
        float l = 0.1f * static_cast<float>(std::sin(2*pi*hz*n/sr)), r=l;
        if(n>sr) in += l*l;
        e.process(l,r,true,0,low?-1.0f:0.0f,s,w);
        assert(std::isfinite(l) && l==r);
        if(n>sr) out += l*l;
    }
    return std::sqrt(out/in);
}

static void sweep(double sr)
{
    T e; e.prepare(sr);
    T::Settings s{}; T::Weights w{};
    for (int n=0; n<int(sr*2); ++n)
    {
        float t = static_cast<float>(n/sr), p = t/2;
        s.attackTime=8+92*p; s.sustainTime=15+235*p; s.sensitivity=p; s.softness=1-p;
        s.highAttack=2*p-1; s.highSustain=1-2*p;
        s.detectorCoefficient = T::frequencyCoefficient(150+3850*p,sr);
        s.auditionAttack=p; s.auditionSustain=1-p;
        w[T::multiband]=p; w[T::adaptive]=1-p;
        float l=programme(t),r=l;
        e.process(l,r,true,1-2*p,2*p-1,s,w);
        assert(std::isfinite(l) && l==r && std::abs(l)<10);
    }
    e.reset(); s.highAttack=1; s.highSustain=1;
    for(int n=0;n<1024;++n){float l=0,r=0;e.process(l,r,true,1,1,s,w);assert(l==0 && r==0);}
}
int main()
{
    for(double sr : {32000.,44100.,48000.,96000.,192000.})
    {
        for(int mode=0;mode<T::count;++mode) audition(sr,mode);
        const double ll=bandRatio(sr,40,true), lh=bandRatio(sr,8000,true);
        const double hl=bandRatio(sr,40,false), hh=bandRatio(sr,8000,false);
        std::printf("%.0f Hz: low attenuation %.3f / %.3f, high attenuation %.3f / %.3f\n",sr,ll,lh,hl,hh);
        // First-order complementary split, not a brick-wall crossover.
        assert(ll<0.3 && lh>0.75 && hl>0.9 && hh<0.55);
        sweep(sr);
    }
    puts("Transient expansion tests passed.");
}
