#pragma once
#include "RadianceMaximizeQuality.h"

namespace radiancefx::quality
{
// Own the entire latency-bearing branch, including the original zero-delay
// limiter, local dry, global dry and downstream control history.
struct PathInput
{
    Stereo wet{}, dry{};
    std::array<float,6> final {1,1,0,1,1,0};
    Maximize::Settings settings{};
    Maximize::Weights weights{};
    float drive=1,requestedDrive=1,ceiling=1,blend=0,linkage=1;
    bool stereo=true,measure=false;
};
struct PathOutput
{
    Stereo wet{},localDry{},globalDry{};
    std::array<float,6> final{};
    float ratio=1;
    Stereo render(float match=1) const noexcept
    {
        const float delta=final[5], gate=final[0], mix=final[2], gain=final[3], bypass=final[4];
        const float dl=delta>0?(wet.l-localDry.l)*gate:0;
        const float dr=delta>0?(wet.r-localDry.r)*gate:0;
        const float wl=(wet.l*match)*gate,wr=(wet.r*match)*gate;
        float l=gain*(globalDry.l*(1-mix)+wl*mix);
        float r=gain*(globalDry.r*(1-mix)+wr*mix);
        if(delta>0){l+=delta*(gain*dl-l);r+=delta*(gain*dr-r);}
        l*=final[1];r*=final[1];
        return {l+(globalDry.l-l)*bypass,r+(globalDry.r-r)*bypass};
    }
};
class Path
{
public:
    void prepare(double sr,int config)
    {
        constexpr std::array<int,6> lookMs{0,1,2,5,10,20};
        configuration=config;
        original.prepare(sr);
        quality.prepare(sr,lookMs[static_cast<std::size_t>(config&7)],1<<((config>>3)&3),(config&32)!=0);
        globalDry.prepare(delay());
        controls.prepare(delay(),{1,1,0,1,1,0});
    }
    int delay()const noexcept{return quality.delay();}
    int config()const noexcept{return configuration;}
    void resetCore() noexcept {original.reset();quality.resetCore();}
    PathOutput process(const PathInput& in) noexcept
    {
        PathOutput o;
        o.wet=in.wet; o.localDry=in.wet;
        o.globalDry=globalDry.push(in.dry);o.final=controls.push(in.final);
        float applied=1;
        if(delay()>0)
            applied=quality.process(o.wet,o.localDry,in.stereo,in.drive,in.ceiling,in.blend,in.settings,in.weights,in.linkage);
        else if(in.blend>0.000001f)
            applied=original.process(o.wet.l,o.wet.r,in.stereo,in.drive,in.ceiling,in.blend,in.settings,in.weights,in.linkage);
        if(in.measure&&in.blend>0.000001f) o.ratio=applied/(1+in.blend*(in.requestedDrive-1));
        return o;
    }
private:
    int configuration=0;
    MasteringDynamics original;
    Engine quality;
    Delay<Stereo> globalDry;
    Delay<std::array<float,6>> controls;
};

inline Stereo crossfade(Stereo a,Stereo b,float amount) noexcept
{
    if(amount<=0)return a;
    if(amount>=1)return b;
    return {a.l+(b.l-a.l)*amount,a.r+(b.r-a.r)*amount};
}

struct MixedOutput
{
    PathOutput a{},b{};
    float amount=0;
    Stereo localInput()const noexcept{return crossfade(a.localDry,b.localDry,amount);}
    Stereo localOutput()const noexcept{return crossfade(a.wet,b.wet,amount);}
    Stereo bypass()const noexcept{return crossfade(a.globalDry,b.globalDry,amount);}
    float gainRatio()const noexcept{return amount<=0?a.ratio:amount>=1?b.ratio:a.ratio+(b.ratio-a.ratio)*amount;}
    Stereo render(float match)const noexcept
    {
        if(amount<=0)return a.render(match);
        if(amount>=1)return b.render(match);
        return crossfade(a.render(match),b.render(match),amount);
    }
};

// Run both branches on real audio until the new delay and filters are filled,
// then use a short smoothstep crossfade. No silence or device restart is
// required. Different delay taps inherently change time alignment in the
// overlap, so a live change is not promised to be completely inaudible.
class Transition
{
public:
    void begin(double sr,int newLatency) noexcept
    {
        warm=std::max(newLatency,static_cast<int>(std::round(sr*.020)))+
            static_cast<int>(std::round(sr*.005));
        length=std::max(1,static_cast<int>(std::round(sr*.008)));
        position=0;
    }
    float next() noexcept
    {
        if(warm>0){--warm;return 0;}
        if(position>=length)return 1;
        const float t=static_cast<float>(++position)/static_cast<float>(length);
        return t*t*(3-2*t);
    }
    bool done()const noexcept{return warm==0&&position>=length;}
private:
    int warm=0,length=0,position=0;
};
}
