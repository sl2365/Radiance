#pragma once
#include "RadianceExciter.h"
#include "RadianceHarmonicResampler.h"

namespace radiancefx::harmonic
{
template<int Factor, std::size_t N> class ExcitePath
{
    ResidualResampler<Factor,N> resampler;
    Exciter generator;
public:
    void reset() noexcept { resampler.reset();generator.reset(); }
    float generated(float input,int channel,const Exciter::Settings& c,const Exciter::Weights& w,
                    const std::array<float,N>& taps) noexcept
    {
        return resampler.generated(input,channel,taps,[&](float x)
        { return generator.generated(x,channel,c,w); });
    }
};

class ExciteQuality
{
public:
    void prepare(double sr,int choice) noexcept
    {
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

    // One advance per stereo frame; off at rest uses the exact original
    // generator and does not run resamplers. No shared dry-path latency.
    void generated(float inputL,float inputR,bool stereo,const Exciter::Settings& c,
                   const Exciter::Weights& mode,float& l,float& r) noexcept
    {
        if(target==0 && weights[0]==1 && weights[1]==0 && weights[2]==0)
        {
            l=original.generated(inputL,0,c,mode);
            r=stereo?original.generated(inputR,1,c,mode):0;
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
        l=r=0;
        if(weights[0]>0)
        {
            l=weights[0]*original.generated(inputL,0,c,mode);
            if(stereo)r=weights[0]*original.generated(inputR,1,c,mode);
        }
        else if(before[0]>0)original.reset();
        if(weights[1]>0 || weights[2]>0)
        {
            auto os=halfRate(c);
            if(weights[1]>0)
            {
                l+=weights[1]*two.generated(inputL,0,os,mode,coefficients2x);
                if(stereo)r+=weights[1]*two.generated(inputR,1,os,mode,coefficients2x);
            }
            if(weights[2]>0)
            {
                os=halfRate(os);
                l+=weights[2]*four.generated(inputL,0,os,mode,coefficients4x);
                if(stereo)r+=weights[2]*four.generated(inputR,1,os,mode,coefficients4x);
            }
        }
        if(weights[1]==0 && before[1]>0)two.reset();
        if(weights[2]==0 && before[2]>0)four.reset();
    }
private:
    static Exciter::Settings halfRate(Exciter::Settings c) noexcept
    {
        // Convert the smoothed base-rate poles and TPT tuning to twice Fs.
        // Preserve the original host-rate Nyquist guard in Selective mode.
        if(c.guardBandG<0)c.guardBandG=c.bandG;
        c.pole=std::sqrt(c.pole);c.dc=std::sqrt(c.dc);
        c.tonePole=std::sqrt(c.tonePole);
        c.bandG=c.bandG/(1.0f+std::sqrt(1.0f+c.bandG*c.bandG));
        return c;
    }
    Exciter original;
    ExcitePath<2,coefficients2x.size()> two;
    ExcitePath<4,coefficients4x.size()> four;
    std::array<float,3> weights{1,0,0};
    int target=0;
    float step=1.0f/960.0f;
};
}
