#pragma once
#include "RadianceBass.h"
#include "RadianceHarmonicResampler.h"

namespace radiancefx::harmonic
{
template<int Factor, std::size_t N> class BassPath
{
    ResidualResampler<Factor,N> resampler;
    Bass generator;
public:
    void prepare(double sr) noexcept { generator.prepare(sr*Factor);resampler.reset(); }
    void reset() noexcept { generator.reset();resampler.reset(); }
    float generated(float input,int channel,const Bass::Settings& c,const Bass::Weights& w,
                    const std::array<float,N>& taps) noexcept
    {
        return resampler.generated(input,channel,taps,[&](float x)
        {return generator.generated(x,channel,c,w);});
    }
};

class BassQuality
{
public:
    static constexpr bool supportsMode(int mode) noexcept
    {
        return mode==Bass::harmonics || mode==Bass::virtualBass || mode==Bass::saturation
            || mode==Bass::octaveUp || mode==Bass::wavefold;
    }
    void prepare(double sr,int choice,int mode) noexcept
    {
        original.prepare(sr);two.prepare(sr);four.prepare(sr);
        step=1.0f/static_cast<float>(std::max(1.0,0.020*sr));
        target=supportsMode(mode)?std::clamp(choice,0,2):0;
        reset();
    }
    void reset() noexcept
    {
        original.reset();two.reset();four.reset();
        weights={};weights[static_cast<std::size_t>(target)]=1;
    }
    void setChoice(int choice,int mode,bool active) noexcept
    {
        choice=supportsMode(mode)?std::clamp(choice,0,2):0;
        if(choice==target)return;
        target=choice;
        if(!active)reset();
    }
    void generated(float inputL,float inputR,bool stereo,const Bass::Settings& c,
                   const Bass::Weights& mode,float& l,float& r) noexcept
    {
        // Keep original low filters, oscillator and period tracking warm
        // while OS is selected. Non-harmonic modes can resume their base-rate
        // path without losing the pre-existing warm state.
        l=original.generated(inputL,0,c,mode);
        r=stereo?original.generated(inputR,1,c,mode):0;
        if(target==0 && weights[0]==1 && weights[1]==0 && weights[2]==0)return;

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

        l*=weights[0];r*=weights[0];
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
    // TPT coefficients transform via tan(theta/2), time coefficients via
    // 1-sqrt(1-c). Rationalized forms preserve resolution near zero.
    static float halfG(float g) noexcept { return g/(1.0f+std::sqrt(1.0f+g*g)); }
    static Bass::Settings halfRate(Bass::Settings c) noexcept
    {
        c.g=halfG(c.g);
        c.synthesisG=halfG(c.synthesisG);
        c.response=c.response/(1.0f+std::sqrt(std::max(0.0f,1.0f-c.response)));
        const float cutG=c.cutCoefficient/(1.0f-c.cutCoefficient);
        const float g=halfG(cutG);
        c.cutCoefficient=g/(1.0f+g);
        return c;
    }
    Bass original;
    BassPath<2,coefficients2x.size()> two;
    BassPath<4,coefficients4x.size()> four;
    std::array<float,3> weights{1,0,0};
    int target=0;
    float step=1.0f/960.0f;
};
}
