#pragma once
#include "RadianceWarmth.h"
#include "RadianceHarmonicResampler.h"

namespace radiancefx::harmonic
{
template<int Factor, std::size_t N> class WarmthPath
{
    ResidualResampler<Factor,N> resampler;
    std::array<Warmth::Shaper,2> shapers{};
    float peakDecay=0,dcStep=0;
public:
    void prepare(double sr) noexcept
    {
        const double rate=std::max(1.0,sr)*Factor;
        peakDecay=static_cast<float>(std::exp(-1.0/(rate*0.065)));
        dcStep=static_cast<float>(-std::expm1(-6.283185307179586*18.0/rate));
        reset();
    }
    void reset() noexcept { shapers={};resampler.reset(); }
    float generated(float input,int channel,const Warmth::Settings& c,
                    const Warmth::Weights& w,const std::array<float,N>& taps) noexcept
    {
        auto& shape=shapers[static_cast<std::size_t>(channel)];
        return resampler.generated(input,channel,taps,[&](float x)
        {
            return Warmth::nonlinearSum(shape.evaluate(x,peakDecay,dcStep,c,w),c,w);
        });
    }
};

class WarmthQuality
{
public:
    void prepare(double sr,int choice) noexcept
    {
        original.prepare(sr);two.prepare(sr);four.prepare(sr);
        step=1.0f/static_cast<float>(std::max(1.0,0.020*sr));
        target=std::clamp(choice,0,2);reset();
    }
    void reset() noexcept
    {
        original.reset();two.reset();four.reset();
        weights={};weights[static_cast<std::size_t>(target)]=1;
    }
    void setChoice(int choice,bool active) noexcept
    {
        choice=std::clamp(choice,0,2);
        if(choice==target)return;
        target=choice;
        if(!active)reset();
    }
    void generated(float inputL,float inputR,bool stereo,float g,const Warmth::Settings& c,
                   const Warmth::Weights& mode,float& l,float& r) noexcept
    {
        // Original filter, detectors, linear body/band lift, tape darkening
        // and final colour remain at host rate. Off follows the native path.
        if(target==0 && weights[0]==1 && weights[1]==0 && weights[2]==0)
        {
            l=original.generated(inputL,0,g,c,mode);
            r=stereo?original.generated(inputR,1,g,c,mode):0;
            return;
        }
        const auto before=weights;
        float moved=0;
        for(int i=0;i<3;++i)
        {
            if(i==target)continue;
            auto& weight=weights[static_cast<std::size_t>(i)];
            const float change=std::min(weight,step);
            weight-=change;moved+=change;
        }
        auto& selected=weights[static_cast<std::size_t>(target)];
        selected=std::min(1.0f,selected+moved);
        if(weights[0]==0 && weights[1]==0 && target==2)weights[2]=1;
        if(weights[0]==0 && weights[2]==0 && target==1)weights[1]=1;
        if(weights[1]==0 && weights[2]==0 && target==0)weights[0]=1;
        const auto process=[&](float input,int channel)
        {
            return original.generatedWithShaper(input,channel,g,c,mode,
                [&](float low,const Warmth::ShapeValues& shape)
                {
                    const float native=Warmth::nonlinearSum(shape,c,mode);
                    float correction=0;
                    if(weights[1]>0)correction+=weights[1]*(two.generated(low,channel,c,mode,coefficients2x)-native);
                    if(weights[2]>0)correction+=weights[2]*(four.generated(low,channel,c,mode,coefficients4x)-native);
                    return correction;
                });
        };
        l=process(inputL,0);
        r=stereo?process(inputR,1):0;
        if(weights[1]==0 && before[1]>0)two.reset();
        if(weights[2]==0 && before[2]>0)four.reset();
    }
private:
    Warmth original;
    WarmthPath<2,coefficients2x.size()> two;
    WarmthPath<4,coefficients4x.size()> four;
    std::array<float,3> weights{1,0,0};
    int target=0;
    float step=1.0f/960.0f;
};
}
