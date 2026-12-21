#include "../source/RadianceSpectral.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using S = radiancefx::Spectral;
constexpr double pi=3.141592653589793;
struct R { double early{}, late{}, dryEarly{}, dryLate{}; };
static R measure(double sr, int mode, S::Settings c, float amplitude, double hz, bool burst=false, float amount=1)
{
    S e; e.prepare(sr); S::Weights w{};w[mode]=1;
    const auto resp=S::responseCoefficient(70,sr); R r;
    for(int n=0;n<int(sr*2);++n)
    {
        const double t=n/sr, phase=std::fmod(t,.5);
        const double env=burst ? std::min(1.0, phase/.003)*std::exp(-4*phase) : 1.0;
        const float x=amplitude*static_cast<float>(env*std::sin(2*pi*hz*t));
        float l=x, rr=-x;
        e.process(l,rr,true,amount,resp,c,w);
        assert(std::isfinite(l)&&rr==-l);
        if(amount==0 || c.range==0)assert(l==x);
        if(n>sr)
        {
            if(phase<.04){r.early+=l*l;r.dryEarly+=x*x;}
            if(phase>.18&&phase<.42){r.late+=l*l;r.dryLate+=x*x;}
        }
    }
    return r;
}
double early(R r){return std::sqrt(r.early/r.dryEarly);}
double late(R r){return std::sqrt(r.late/r.dryLate);}
static void sweep(double sr)
{
    S e; e.prepare(sr); S::Settings c{}; S::Weights w{};
    for(int n=0;n<int(sr*2);++n)
    {
        const float p=static_cast<float>(n/(sr*2));
        c.tilt=2*p-1;c.focus=5*p;c.width=p;c.range=1-p;c.sensitivity=p;
        c.dynamicAttack=p*2-1;c.sustain=1-2*p;c.boostFloor=.03f*p;c.cut=p;
        w[S::dynamics]=p;w[S::resonance]=1-p;
        float l=.1f*std::sin(2*pi*700*n/sr),r=0;
        e.process(l,r,true,1,S::responseCoefficient(10+240*p,sr),c,w);
        assert(std::isfinite(l)&&std::abs(l)<2&&r==0);
    }
    e.reset();
    for(int n=0;n<1000;++n){float l=0,r=0;e.process(l,r,true,1,S::responseCoefficient(70,sr),c,w);assert(l==0&&r==0);}
}
int main()
{
    for(double sr : {32000.,44100.,48000.,96000.,192000.})
    {
        S::Settings c{};c.cut=1;c.sensitivity=1;
        const double full=late(measure(sr,S::resonance,c,.2f,1000));
        c.boostFloor=.063f;assert(late(measure(sr,S::resonance,c,.2f,1000))==full);
        c.boostFloor=0;
        c.cut=0;const double off=late(measure(sr,S::resonance,c,.2f,1000));
        c.cut=1;c.sensitivity=0;const double low=late(measure(sr,S::resonance,c,.2f,1000));
        printf("%.0f resonance sensitive %.3f insensitive %.3f zero cut %.3f\n",sr,full,low,off);
        assert(full < .90 && low>full+.02 && std::abs(off-1)<.000001);
        c={};c.dynamicAttack=1;c.sustain=0;
        const auto attack=measure(sr,S::dynamics,c,.2f,1000,true);
        c.dynamicAttack=0;c.sustain=1;
        const auto sustain=measure(sr,S::dynamics,c,.2f,1000,true);
        c.dynamicAttack=-1;c.sustain=0;
        const auto reduce=measure(sr,S::dynamics,c,.2f,1000,true);
        c.dynamicAttack=0;c.sustain=-1;
        const auto shorten=measure(sr,S::dynamics,c,.2f,1000,true);
        printf(" dynamics early/late attack %.3f/%.3f sustain %.3f/%.3f reduce %.3f/%.3f shorten %.3f/%.3f\n",early(attack),late(attack),early(sustain),late(sustain),early(reduce),late(reduce),early(shorten),late(shorten));
        assert(early(attack)>late(attack)+.3 && late(sustain)>early(sustain)+.2);
        assert(early(reduce)<late(reduce)-.1 && late(shorten)<early(shorten)-.1);
        c.dynamicAttack=c.sustain=0;assert(late(measure(sr,S::dynamics,c,.2f,1000))==1);
        c={};c.boostFloor=.01f;
        const auto quiet=late(measure(sr,S::reveal,c,.001f,1000));
        const auto audible=late(measure(sr,S::reveal,c,.2f,1000));
        c.boostFloor=0;
        const auto original=late(measure(sr,S::reveal,c,.001f,1000));
        printf(" floor quiet %.3f, quiet off %.3f, louder %.3f\n",quiet,original,audible);
        assert(quiet==1 && original>1.05 && audible>1.05);
        for(int mode=0;mode<S::count;++mode){
            c={};measure(sr,mode,c,.2f,1000,false,0);
            c.range=0;measure(sr,mode,c,.2f,1000);
        }
        sweep(sr);
    }
    puts("Spectral expansion tests passed.");
}
