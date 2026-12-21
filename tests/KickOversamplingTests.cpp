#include "RadianceKickTone.h"
#include "RadianceKickEnhance.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>

using namespace radiancefx;
constexpr double pi=3.141592653589793;
template<class Stage>
double amplitude(double sr, int choice, typename Stage::Settings s, double source, double measure)
{
    Stage fx; fx.prepare(sr,choice);
    double re=0,im=0;
    for(int n=0;n<24000;++n)
    {
        float l=.8f*static_cast<float>(std::sin(2*pi*source*n)),r=0;
        fx.process(l,r,true,s);
        assert(std::isfinite(l)&&r==0);
        if(n>=12000){re+=l*std::cos(2*pi*measure*n);im+=l*std::sin(2*pi*measure*n);}
    }
    return 2*std::hypot(re,im)/12000;
}

template<class Stage>
void verify(double sr, typename Stage::Settings s, typename Stage::Settings neutral)
{
    std::mt19937 gen(43);
    std::uniform_real_distribution<float> u(-1.5f,1.5f);
    for(int choice:{0,1,2})
    {
        Stage fx, ref; fx.prepare(sr,choice); ref.prepare(sr,0);
        // Other controls still process identically with HEAT or CLIP zero.
        for(int n=0;n<4000;++n)
        {
            float l=u(gen),r=u(gen),a=l,b=r;
            fx.process(l,r,true,neutral);ref.process(a,b,true,neutral);
            assert(l==a&&r==b);
        }
        fx.reset();ref.reset();
        for(int n=0;n<4000;++n)
        {
            float l=u(gen),r=l,a=l,b=r;
            fx.process(l,r,true,s);ref.process(a,b,true,s);
            assert(l==r && std::isfinite(l) && std::abs(l)<20);
            if(choice==0)assert(l==a&&r==b);
        }
        for(int n=0;n<static_cast<int>(.13*sr);++n)
        {
            if(n<static_cast<int>(.04*sr)&&n%137==0)fx.setQuality((n/137)%3,true);
            if(n==static_cast<int>(.05*sr))fx.setQuality(0,true);
            float l=u(gen),r=u(gen),a=l,b=r;
            fx.process(l,r,true,s);ref.process(a,b,true,s);
            assert(std::isfinite(l)&&std::isfinite(r)&&std::abs(l)<20&&std::abs(r)<20);
            // Tone's post-HEAT filter may retain state, so allow settling.
            if(n>static_cast<int>(.10*sr))assert(std::abs(l-a)<.0001f&&std::abs(r-b)<.0001f);
        }
        fx.setQuality(choice,false);fx.reset();
        for(int n=0;n<1000;++n)
        {
            float l=0,r=0;fx.process(l,r,true,s);assert(l==0&&r==0);
        }
        for(int n=0;n<1000;++n)
        {
            float l=u(gen),r=0;fx.process(l,r,true,s);assert(r==0);
        }
        fx.reset();
        for(int n=0;n<1000;++n)
        {
            float l=u(gen),r=0;fx.process(l,r,false,s);assert(l==r);
        }
    }
}
int main()
{
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        KickTone::Settings heat;heat.heat=1;
        KickEnhance::Settings clip;clip.clip=1;
        for(int stage=0;stage<2;++stage)
        {
            const auto measure=[&](int choice,double src,double dst)
            {
                return stage==0?amplitude<KickTone>(sr,choice,heat,src,dst):amplitude<KickEnhance>(sr,choice,clip,src,dst);
            };
            // Third harmonic of 0.23 Fs folds into 0.31 Fs at the host rate.
            const double off=measure(0,.23,.31),two=measure(1,.23,.31),four=measure(2,.23,.31);
            std::cout<<sr<<" "<<(stage==0?"HEAT":"CLIP")<<" folded third: "<<off<<" / "<<two<<" / "<<four
                     <<" reduction "<<20*std::log10(off/two)<<" / "<<20*std::log10(off/four)<<" dB\n";
            assert(off>1e-4&&two<off*.25&&four<off*.25);
            // Low input-frequency harmonic strength and fundamental retained.
            for(double ratio:{.01,.03})
            {
                const double native=measure(0,.01,ratio);
                for(int choice:{1,2})assert(std::abs(measure(choice,.01,ratio)-native)<.10*native);
            }
        }
        // A representative low kick fundamental still approaches the
        // selected clip ceiling. FIR overshoot is allowed (not true peak).
        for(int choice:{0,1,2})
        {
            KickEnhance fx;fx.prepare(sr,choice);
            float peak=0;
            for(int n=0;n<static_cast<int>(.2*sr);++n)
            {
                float l=.8f*static_cast<float>(std::sin(2*pi*55*n/sr)),r=l;
                fx.process(l,r,true,clip);
                if(n>static_cast<int>(.03*sr))peak=std::max(peak,std::abs(l));
            }
            assert(peak>.19f&&peak<.22f);
        }
        KickTone::Settings tn;tn.frequency=70;tn.low=.3f;tn.mid=-.35f;tn.air=.2f;tn.depth=.3f;
        auto th=tn;th.heat=.85f;verify<KickTone>(sr,th,tn);
        KickEnhance::Settings en;en.pressure=.35f;en.comp=.4f;en.punch=.5f;en.width=0.0f;
        auto ec=en;ec.clip=.8f;verify<KickEnhance>(sr,ec,en);
    }
}
