#include "RadianceWarmthQuality.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>
using namespace radiancefx;
constexpr double pi=3.141592653589793;

static double amplitude(double sr,int mode,int choice,double inputRatio,double measureRatio)
{
    harmonic::WarmthQuality q;q.prepare(sr,choice);
    const auto g=Warmth::tuning(2400,sr);
    Warmth::Settings c;c.drive=1;c.bias=0;
    Warmth::Weights w{};w[mode]=1;
    double real=0,imag=0;
    for(int n=0;n<30000;++n)
    {
        const float x=.7f*static_cast<float>(std::sin(2*pi*inputRatio*n));
        float l=0,r=0;q.generated(x,0,true,g,c,w,l,r);
        assert(std::isfinite(l)&&r==0);
        if(n>=20000){real+=l*std::cos(2*pi*measureRatio*n);imag+=l*std::sin(2*pi*measureRatio*n);}
    }
    return 2*std::hypot(real,imag)/10000;
}
int main()
{
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> rand(-.8f,.8f);
        // Off remains exact through every mode and modulation, including
        // crossfaded mode weights, with independent channel state.
        harmonic::WarmthQuality q;q.prepare(sr,0);
        Warmth ref;ref.prepare(sr);
        Warmth::Settings c;
        for(int mode=0;mode<Warmth::count;++mode)
        {
            for(int n=0;n<4000;++n)
            {
                const auto g=Warmth::tuning(1200+1000*rand(rng),sr);
                c.drive=.5f+.4f*rand(rng);c.shape=rand(rng);c.tone=rand(rng);
                c.dynamics=rand(rng);c.comp=.5f+.4f*rand(rng);c.bias=rand(rng);c.body=.5f+.4f*rand(rng);
                const float mix=.5f+.4f*rand(rng);
                Warmth::Weights w{};w[mode]=mix;w[(mode+1)%Warmth::count]=1-mix;
                float x=rand(rng),y=rand(rng),l=0,r=0;
                q.generated(x,y,true,g,c,w,l,r);
                assert(l==ref.generated(x,0,g,c,w)&&r==ref.generated(y,1,g,c,w));
            }
        }
        // The folded second harmonic of the Tube shaper is measured near
        // 0.32 Fs for a source at 0.34 Fs, with the original source filter.
        const double off=amplitude(sr,Warmth::tube,0,.34,.32);
        const double two=amplitude(sr,Warmth::tube,1,.34,.32);
        const double four=amplitude(sr,Warmth::tube,2,.34,.32);
        std::cout<<sr<<" Hz Tube alias: "<<off<<" / "<<two<<" / "<<four
                 <<"; reduction "<<20*std::log10(off/two)<<" / "<<20*std::log10(off/four)<<" dB\n";
        assert(off>1e-5&&two<off*.2&&four<off*.2);
        // Every mode has a nonlinear branch. Check representative folded
        // products for each, using a third-order probe for Tape/Transformer.
        for(int mode=0;mode<Warmth::count;++mode)
        {
            const bool odd=mode==Warmth::tape||mode==Warmth::transformer;
            const double f=odd?.225:.34, folded=odd?.325:.32;
            const double native=amplitude(sr,mode,0,f,folded);
            for(int quality:{1,2})
            {
                const double os=amplitude(sr,mode,quality,f,folded);
                assert(native>1e-6&&os<native*.2);
            }
        }
        // Retain the dominant in-band generated harmonic in each mode.
        for(int mode=0;mode<Warmth::count;++mode)
        {
            const double harmonic=mode==Warmth::tape||mode==Warmth::transformer?.06:.04;
            const double base=amplitude(sr,mode,0,.02,harmonic);
            for(int quality:{1,2})
            {
                const double v=amplitude(sr,mode,quality,.02,harmonic);
                assert(base>1e-5&&v>base*.99&&v<base*1.01);
            }
        }
        // Repeated mode and quality changes; silence and stereo identity.
        q.prepare(sr,2);c={};Warmth::Weights w{};
        const float g=Warmth::tuning(1800,sr);
        for(int n=0;n<20000;++n)
        {
            if(n%131==0){w={};w[(n/131)%Warmth::count]=1;q.setChoice((n/131)%3,true);}
            const float x=.6f*static_cast<float>(std::sin(2*pi*.018*n)),y=0;
            float l=0,r=0;q.generated(x,y,true,g,c,w,l,r);
            assert(std::isfinite(l)&&std::abs(l)<20&&r==0);
        }
        q.reset();
        for(int n=0;n<1000;++n)
        {
            float l=0,r=0;q.generated(0,0,true,g,c,w,l,r);assert(l==0&&r==0);
        }
        // Equal-channel behaviour should remain exact in all quality modes.
        for(int choice:{0,1,2})
        {
            q.prepare(sr,choice);
            for(int n=0;n<3000;++n)
            {
                float x=rand(rng),l=0,r=0;q.generated(x,x,true,g,c,w,l,r);assert(l==r);
            }
        }
    }
}
