#pragma once
#include "RadianceMasteringDynamics.h"
#include <vector>
#include <cstdint>

namespace radiancefx
{
namespace quality
{
struct Stereo { float l = 0, r = 0; };
inline Stereo operator*(Stereo x, float g) noexcept { return { x.l*g, x.r*g }; }
inline float peak(Stereo x) noexcept { return std::max(std::abs(x.l), std::abs(x.r)); }

// Configured only at prepareToPlay. A zero delay is a bit-exact pass-through.
template<class T> class Delay
{
public:
    void prepare(int samples, T initial = {}) { data.assign(static_cast<std::size_t>(samples), initial); pos=0; }
    T push(T x) noexcept
    {
        if (data.empty()) return x;
        const T y=data[pos]; data[pos]=x;
        if (++pos==data.size()) pos=0;
        return y;
    }
private:
    std::vector<T> data;
    std::size_t pos=0;
};

// Sliding minimum followed by a moving average of the minima. Every term
// in the average includes the target for the currently delayed sample.
// Attenuation therefore anticipates peaks without an instantaneous attack.
class Anticipation
{
public:
    void prepare(int n)
    {
        length=n; values.assign(static_cast<std::size_t>(n+2), {});
        averages.assign(static_cast<std::size_t>(n+1), 1.0f);
        head=tail=cursor=0; index=0; sum=double(n+1);
    }
    float push(float required) noexcept
    {
        if (length==0) return required;
        if (head!=tail && values[head].index+static_cast<std::uint64_t>(length)<index) head=next(head);
        while (head!=tail)
        {
            const auto prior=tail==0 ? values.size()-1 : tail-1;
            if (values[prior].gain<required) break;
            tail=prior;
        }
        values[tail]={index++,required}; tail=next(tail);
        sum+=static_cast<double>(values[head].gain)-averages[cursor];
        averages[cursor]=values[head].gain;
        if (++cursor==averages.size()) cursor=0;
        return std::clamp(static_cast<float>(sum/static_cast<double>(length+1)),0.0f,1.0f);
    }
private:
    struct Entry { std::uint64_t index=0; float gain=1; };
    std::size_t next(std::size_t p) const noexcept { return ++p==values.size()?0:p; }
    std::vector<Entry> values;
    std::vector<float> averages;
    int length=0;
    std::size_t head=0,tail=0,cursor=0;
    std::uint64_t index=0;
    double sum=1;
};

// Windowed sinc polyphase interpolation; 12 base samples of group delay.
class Interpolator
{
public:
    static constexpr int half=12, taps=2*half+1;
    void prepare(int factor, double cutoff=0.95)
    {
        count=factor; history={}; position=0;
        for (int p=0;p<count;++p)
        {
            double sum=0;
            for (int k=0;k<taps;++k)
            {
                const double x=static_cast<double>(k-half)+static_cast<double>(p)/count;
                const double a=kernel(x,cutoff); coeff[p][k]=static_cast<float>(a); sum+=a;
            }
            for (auto& c:coeff[p]) c=static_cast<float>(c/sum);
        }
    }
    void clear() noexcept { history={}; position=0; }
    void push(Stereo x) noexcept { if (--position<0) position=taps-1; history[position]=x; }
    Stereo phase(int p) const noexcept
    {
        Stereo y; int j=position;
        for(int k=0;k<taps;++k)
        {
            const float c=coeff[p][k]; y.l+=c*history[j].l; y.r+=c*history[j].r;
            if(++j==taps) j=0;
        }
        return y;
    }
    static double kernel(double x, double cutoff) noexcept
    {
        constexpr double pi=3.14159265358979323846;
        if (std::abs(x)>half) return 0;
        const double window=0.42+0.5*std::cos(pi*x/half)+0.08*std::cos(2*pi*x/half);
        return window*(std::abs(x)<1e-12 ? cutoff : std::sin(pi*cutoff*x)/(pi*x));
    }
private:
    int count=1,position=0;
    std::array<Stereo,taps> history{};
    std::array<std::array<float,taps>,8> coeff{};
};

class Decimator
{
public:
    void prepare(int factor)
    {
        size=2*Interpolator::half*factor+1; position=0; history={}; double sum=0;
        for(int k=0;k<size;++k)
        {
            coeff[k]=static_cast<float>(Interpolator::kernel(static_cast<double>(k-Interpolator::half*factor)/factor,0.95));
            sum+=coeff[k];
        }
        for(int k=0;k<size;++k) coeff[k]=static_cast<float>(coeff[k]/sum);
    }
    void push(Stereo x) noexcept { if (--position<0) position=size-1; history[position]=x; }
    Stereo value() const noexcept
    {
        Stereo y; int j=position;
        for(int k=0;k<size;++k)
        {
            y.l+=coeff[k]*history[j].l; y.r+=coeff[k]*history[j].r;
            if(++j==size) j=0;
        }
        return y;
    }
private:
    static constexpr int capacity=2*Interpolator::half*8+1;
    int size=1,position=0;
    std::array<Stereo,capacity> history{};
    std::array<float,capacity> coeff{};
};

class Engine
{
public:
    void prepare(double sr,int lookMs,int factor,bool truePeak)
    {
        os=factor; tp=truePeak; look=static_cast<int>(std::round(sr*lookMs*0.001));
        guardLook=tp ? std::max(Interpolator::half+1,static_cast<int>(std::round(sr*0.003))) : 0;
        latency=look+(os>1?2*Interpolator::half:0)+(tp?Interpolator::half+guardLook:0);
        core.prepare(sr*os); lookDelay.prepare(look*os); predictor.prepare(look*os);
        up.prepare(os); down.prepare(os);
        tpInterpolator.prepare(4,1.0); tpDelay.prepare(tp?Interpolator::half+guardLook:0);
        tpPredictor.prepare(guardLook); dry.prepare(latency); blendDelay.prepare(latency,0.0f);
        guardGain=1; guardRelease=static_cast<float>(1-std::exp(-1/(0.050*sr)));
    }
    int delay() const noexcept { return latency; }
    void resetCore() noexcept { core.reset(); }
    // All quality paths remain time-aligned; the costly nonlinear core
    // is skipped when inactive. Local dry is never resampled.
    float process(Stereo& x,Stereo& alignedDry,bool stereo,float drive,float ceiling,float blend,
                  Maximize::Settings settings,const Maximize::Weights& weights,float linkage) noexcept
    {
        alignedDry=dry.push(x);
        const float delayedBlend=blendDelay.push(blend);
        if (os>1) { settings.releaseCoefficient/=static_cast<float>(os); if(settings.holdSamples>=0) settings.holdSamples*=os; up.push(x); }
        Stereo y=x;
        for(int p=0;p<os;++p)
        {
            Stereo sample=os>1?up.phase(p):x;
            if(look>0)
            {
                const float required=std::min(1.0f,ceiling/std::max(1e-12f,peak(sample)*drive));
                const float g=predictor.push(blend>0?required:1.0f);
                sample=lookDelay.push(sample)*g;
            }
            if(blend>0) core.process(sample.l,sample.r,stereo,drive,ceiling,1,settings,weights,linkage);
            if(os>1)
            {
                down.push(sample);
                // Output phase zero; interpolation + decimation delay is integral.
                if(p==0) y=down.value();
            }
            else y=sample;
        }
        if(tp)
        {
            tpInterpolator.push(y);
            float pk=0;
            for(int p=0;p<4;++p) pk=std::max(pk,peak(tpInterpolator.phase(p)));
            // 0.5 dB safety reserve for reconstruction and gain variation.
            const float req=std::min(1.0f,0.94406088f*ceiling/std::max(1e-12f,pk));
            const float target=tpPredictor.push(req);
            guardGain=std::min(target,guardGain+guardRelease*(1-guardGain));
            y=tpDelay.push(y)*guardGain;
        }
        if(delayedBlend>=1.0f)
        {
            x={std::clamp(y.l,-ceiling,ceiling),std::clamp(y.r,-ceiling,ceiling)};
        }
        else if(delayedBlend<=0) x=alignedDry;
        else x={alignedDry.l+delayedBlend*(y.l-alignedDry.l),alignedDry.r+delayedBlend*(y.r-alignedDry.r)};
        return peak(alignedDry)>1e-9f ? peak(x)/peak(alignedDry) : 1.0f;
    }
private:
    MasteringDynamics core;
    int os=1,look=0,guardLook=0,latency=0;
    bool tp=false;
    float guardGain=1,guardRelease=0;
    Delay<Stereo> lookDelay,tpDelay,dry;
    Delay<float> blendDelay;
    Anticipation predictor,tpPredictor;
    Interpolator up,tpInterpolator;
    Decimator down;
};
}
}
