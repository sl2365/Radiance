#include "RadiancePresenceQuality.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>
using namespace radiancefx;
constexpr double pi=3.141592653589793;
static double amplitude(double sr,int choice,double inputRatio,double measureRatio)
{
    harmonic::PresenceQuality q;q.prepare(sr,choice,Presence::edge);
    auto c=Presence::tuning(6000,sr);Presence::Settings settings;
    settings.response=Presence::responseCoefficients(45,sr);settings.harmonic=1.0f;
    Presence::Weights mode{};mode[Presence::edge]=1;
    double real=0,imag=0;
    for(int n=0;n<20000;++n)
    {
        float x=.5f*static_cast<float>(std::sin(2*pi*inputRatio*n)),l=0,r=0;
        q.generated(x,0,true,c,settings,mode,l,r);
        assert(std::isfinite(l)&&r==0);
        if(n>=10000){real+=l*std::cos(2*pi*measureRatio*n);imag+=l*std::sin(2*pi*measureRatio*n);}
    }
    return 2*std::hypot(real,imag)/10000;
}
int main()
{
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        std::mt19937 rng(124);
        std::uniform_real_distribution<float> rand(-.8f,.8f);
        for(int mode=0;mode<Presence::count;++mode)
        {
            harmonic::PresenceQuality q; q.prepare(sr,mode==Presence::edge?0:2,mode);
            Presence ref;ref.prepare(sr);
            Presence::Settings s;s.response=Presence::responseCoefficients(45,sr);
            Presence::Weights w{};w[mode]=1;
            for(int n=0;n<4000;++n)
            {
                auto c=Presence::tuning(3400+3200*rand(rng),sr);
                s.shape=rand(rng);s.tone=rand(rng);s.dynamics=rand(rng);s.guard=.5f+.4f*rand(rng);s.harmonic=.5f+.4f*rand(rng);
                float x=rand(rng),y=rand(rng),l=0,r=0;
                q.generated(x,y,true,c,s,w,l,r);
                assert(l==ref.generated(x,0,c,s,w)&&r==ref.generated(y,1,c,s,w));
            }
        }
        // HARM=0: oversampling cannot change the direct presence lift, including tone
        // and dynamics, because those calculations remain at base rate.
        for(int choice:{1,2})
        {
            harmonic::PresenceQuality q;q.prepare(sr,choice,Presence::edge);
            Presence ref;ref.prepare(sr);
            auto c=Presence::tuning(3500,sr);Presence::Settings s;
            s.response=Presence::responseCoefficients(45,sr);s.harmonic=0;
            Presence::Weights w{};w[Presence::edge]=1;
            for(int n=0;n<4000;++n)
            {
                float x=rand(rng),y=rand(rng),l=0,r=0;
                s.dynamics=rand(rng);s.tone=rand(rng);
                q.generated(x,y,true,c,s,w,l,r);
                assert(l==ref.generated(x,0,c,s,w)&&r==ref.generated(y,1,c,s,w));
            }
        }
        auto off=amplitude(sr,0,.34,.32),two=amplitude(sr,1,.34,.32),four=amplitude(sr,2,.34,.32);
        std::cout<<sr<<" Hz folded second harmonic "<<off<<" / "<<two<<" / "<<four
                 <<"; reduction "<<20*std::log10(off/two)<<" / "<<20*std::log10(off/four)<<" dB\n";
        if(sr<=48000)assert(off>1e-8&&two<off*.15&&four<off*.15);
        const double base=amplitude(sr,0,.025,.05);
        for(int quality:{1,2})
        {
            const double harm=amplitude(sr,quality,.025,.05);
            assert(base>1e-5&&harm>base*.9&&harm<base*1.1);
        }
        // Stereo identity, independent channels, zero-state silence and reset.
        for(int choice:{0,1,2})
        {
            harmonic::PresenceQuality quality;quality.prepare(sr,choice,Presence::edge);
            auto c=Presence::tuning(4500,sr);Presence::Settings s;
            Presence::Weights w{};w[Presence::edge]=1;
            for(int n=0;n<4000;++n)
            {
                const float x=rand(rng);float l=0,r=0;
                quality.generated(x,x,true,c,s,w,l,r);
                assert(l==r && std::isfinite(l));
            }
            quality.reset();
            for(int n=0;n<100;++n)
            {
                float l=0,r=0;quality.generated(0,0,true,c,s,w,l,r);
                assert(l==0 && r==0);
            }
        }
        // Abrupt requests while ongoing mode weights evolve, finite output,
        // original path stays warm and returns exactly after quality fade.
        harmonic::PresenceQuality q;q.prepare(sr,2,Presence::edge);
        Presence ref;ref.prepare(sr);
        auto c=Presence::tuning(4500,sr);Presence::Settings s;
        s.response=Presence::responseCoefficients(45,sr);
        Presence::Weights w{};w[Presence::edge]=1;
        for(int n=0;n<static_cast<int>(.15*sr);++n)
        {
            if(n<static_cast<int>(.05*sr)&&n%113==0)q.setChoice((n/113)%3,Presence::edge,true);
            if(n==static_cast<int>(.06*sr)){w={};w[Presence::focus]=1;q.setChoice(2,Presence::focus,true);}
            const float x=rand(rng);float l=0,r=0;
            q.generated(x,0,true,c,s,w,l,r);
            const float reference=ref.generated(x,0,c,s,w);
            (void)ref.generated(0,1,c,s,w);
            assert(std::isfinite(l)&&std::abs(l)<30&&r==0);
            if(n>static_cast<int>(.09*sr))assert(l==reference);
        }
    }
}
