#include "RadianceExciteQuality.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>
using namespace radiancefx;
constexpr double pi=3.141592653589793;
Exciter::Settings settings(double sr)
{
    Exciter::Settings c;
    c.pole=Exciter::highpassPole(2500,sr);c.dc=Exciter::dcPole(sr);
    c.tonePole=Exciter::colourPole(sr);c.bandG=Exciter::bandTuning(1000,sr);
    c.bandK=Exciter::bandDamping(1.5f);
    return c;
}
double amplitude(int mode,double sr,double inputFrequency,double measureFrequency,int choice)
{
    harmonic::ExciteQuality quality;quality.prepare(sr,choice);
    auto c=settings(sr);c.order=mode==Exciter::odd?.6f:0;
    Exciter::Weights w{};w[mode]=1;
    double real=0,imag=0;
    for(int n=0;n<20000;++n)
    {
        const float x=.3f*static_cast<float>(std::sin(2*pi*inputFrequency*n/sr));
        float l=0,r=0;quality.generated(x,0,true,c,w,l,r);
        assert(std::isfinite(l)&&r==0);
        if(n>=10000){real+=l*std::cos(2*pi*measureFrequency*n/sr);imag+=l*std::sin(2*pi*measureFrequency*n/sr);}
    }
    return 2*std::hypot(real,imag)/10000;
}
int main()
{
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        // Off must be identical to the original for all modes and automation.
        harmonic::ExciteQuality q;q.prepare(sr,0);
        Exciter old;
        std::mt19937 rng(123);
        std::uniform_real_distribution<float> random(-.8f,.8f);
        auto c=settings(sr);
        for(int mode=0;mode<Exciter::count;++mode)
        {
            Exciter::Weights w{};w[mode]=1;
            for(int n=0;n<2000;++n)
            {
                c.drive=.5f+.4f*random(rng);c.order=.5f+.4f*random(rng);
                c.tone=random(rng);c.dynamics=random(rng);
                c.third=.4f;c.fourth=.3f;
                float x=random(rng),y=random(rng),l=0,r=0;
                q.generated(x,y,true,c,w,l,r);
                assert(l==old.generated(x,0,c,w)&&r==old.generated(y,1,c,w));
            }
        }
        // At 0.225 Fs the third harmonic folds to 0.325 Fs if not oversampled.
        // Frequency ratios are coherent within the 10000-frame analysis.
        const auto a=amplitude(Exciter::odd,sr,.225*sr,.325*sr,0);
        const auto b=amplitude(Exciter::odd,sr,.225*sr,.325*sr,1);
        const auto d=amplitude(Exciter::odd,sr,.225*sr,.325*sr,2);
        std::cout<<sr<<" Hz alias: "<<a<<" / "<<b<<" / "<<d<<"; reduction "<<20*std::log10(b/a)<<" / "<<20*std::log10(d/a)<<" dB\n";
        assert(a>.01&&b<a*.15&&d<a*.15);
        // In-band third harmonic remains audible, rather than just filtering
        // away all generated content.
        auto base=amplitude(Exciter::odd,sr,.0625*sr,.1875*sr,0);
        for(int choice=1;choice<=2;++choice)
        {
            auto harm=amplitude(Exciter::odd,sr,.0625*sr,.1875*sr,choice);
            assert(harm>base*.65&&harm<base*1.6);
        }
        // Rapid mode/quality changes, independent channel state, neutral
        // selective output, and reset; no transient peaks beyond a broad limit.
        q.prepare(sr,0);c=settings(sr);
        Exciter::Weights w{};w[Exciter::balanced]=1;
        for(int n=0;n<20000;++n)
        {
            if(n%137==0)q.setChoice((n/137)%3,true);
            float l=0,r=0;
            q.generated(.35f*static_cast<float>(std::sin(n*.13)),0,true,c,w,l,r);
            assert(std::isfinite(l)&&std::abs(l)<8&&r==0);
        }
        for(int choice=0;choice<3;++choice)
        {
            q.prepare(sr,choice);w={};w[Exciter::selective]=1;
            c.second=c.third=c.fourth=0;
            for(int n=0;n<3000;++n)
            {
                float l=0,r=0;q.generated(random(rng),random(rng),true,c,w,l,r);
                assert(l==0&&r==0);
            }
            q.reset();float l=0,r=0;q.generated(0,0,true,c,w,l,r);
            assert(l==0&&r==0);
        }
    }
}
