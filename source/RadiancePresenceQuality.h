#pragma once
#include "RadiancePresence.h"
#include "RadianceHarmonicResampler.h"

namespace radiancefx::harmonic
{
template<int Factor, std::size_t N> class PresencePath
{
    ResidualResampler<Factor,N> resampler;
    std::array<float,2> peaks{};
    float peakDecay=0;
public:
    void prepare(double sr) noexcept
    {
        peakDecay=static_cast<float>(std::exp(-1.0/(0.045*std::max(1.0,sr)*Factor)));
        reset();
    }
    void reset() noexcept { peaks={};resampler.reset(); }
    float generated(float input,int channel,const std::array<float,N>& taps) noexcept
    {
        auto& peak=peaks[static_cast<std::size_t>(channel)];
        return resampler.generated(input,channel,taps,[&](float x)
        {
            const float limited=std::clamp(x,-4.0f,4.0f);
            peak=std::max(std::abs(limited),peak*peakDecay);
            return limited*(limited/std::max(peak,0.00001f));
        });
    }
};

class PresenceQuality
{
public:
    static constexpr bool supportsMode(int mode) noexcept { return mode==Presence::edge; }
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
    void generated(float inputL,float inputR,bool stereo,const Presence::Coefficients& c,
                   const Presence::Settings& controls,const Presence::Weights& mode,float& l,float& r) noexcept
    {
        if(target==0 && weights[0]==1 && weights[1]==0 && weights[2]==0)
        {
            l=original.generated(inputL,0,c,controls,mode);
            r=stereo?original.generated(inputR,1,c,controls,mode):0;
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
        // Only interpolate the filtered source and oversample the quadratic
        // shaper. The original quadratic peak tracker stays warm, and the
        // shared host-rate output filter sees the crossfaded harmonic signal.
        const auto process=[&](float input,int channel)
        {
            return original.generatedWithHarmonic(input,channel,c,controls,mode,
                [&](float source,float native)
                {
                    float y=weights[0]*native;
                    if(weights[1]>0)y+=weights[1]*two.generated(source,channel,coefficients2x);
                    if(weights[2]>0)y+=weights[2]*four.generated(source,channel,coefficients4x);
                    return y;
                });
        };
        l=process(inputL,0);
        r=stereo?process(inputR,1):0;
        if(weights[1]==0 && before[1]>0)two.reset();
        if(weights[2]==0 && before[2]>0)four.reset();
    }
private:
    Presence original;
    PresencePath<2,coefficients2x.size()> two;
    PresencePath<4,coefficients4x.size()> four;
    std::array<float,3> weights{1,0,0};
    int target=0;
    float step=1.0f/960.0f;
};
}
