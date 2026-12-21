#include "../source/RadianceBass.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <array>
using radiancefx::Bass;
constexpr double pi=3.141592653589793;
static Bass::Settings settings(double sr, float drive=0.75f, float soft=0.0f)
{
    Bass::Settings c;
    c.g=Bass::tuning(80.0f,sr);
    c.response=Bass::responseCoefficient(90.0f,sr);
    c.drive=drive; c.soften=soft;
    return c;
}
static double toneEnergy(double real, double imag, int n) {return 2*std::hypot(real,imag)/n;}
int main()
{
    for (double sr : {32000.,44100.,48000.,96000.,192000.})
    {
        for (auto mode : {Bass::saturation,Bass::octaveUp,Bass::synthesis,Bass::wavefold})
        {
            Bass b, zero; b.prepare(sr); zero.prepare(sr);
            Bass::Weights w{}; w[mode]=1.0f;
            auto c=settings(sr), z=settings(sr,0.0f);
            double sum=0, r80=0,i80=0,r160=0,i160=0;
            int count=0;
            for(int i=0;i<static_cast<int>(sr*1.5);++i)
            {
                const float x=0.25f*static_cast<float>(std::sin(2*pi*80*i/sr));
                const float l=b.generated(x,0,c,w), r=b.generated(x,1,c,w);
                assert(std::isfinite(l) && std::abs(l)<10 && l==r);
                assert(zero.generated(x,0,z,w)==0.0f);
                if(i>=static_cast<int>(sr*0.5))
                {
                    ++count; sum+=l*l;
                    r80+=l*std::cos(2*pi*80*i/sr); i80+=l*std::sin(2*pi*80*i/sr);
                    r160+=l*std::cos(2*pi*160*i/sr); i160+=l*std::sin(2*pi*160*i/sr);
                }
            }
            const double rms=std::sqrt(sum/count);
            assert(rms>0.02);
            const double fundamental=toneEnergy(r80,i80,count), octave=toneEnergy(r160,i160,count);
            if(mode==Bass::octaveUp) assert(octave>0.05);
            if(mode==Bass::synthesis) assert(fundamental>0.05 && octave<0.01);
            float tail=0;
            for(int i=0;i<static_cast<int>(sr*4);++i)
                tail=b.generated(0,0,c,w);
            assert(std::abs(tail)<0.0001f);
            std::printf("%.0f Hz mode %d RMS %.4f fundamental %.4f octave %.4f PASS\n",
                        sr,mode,rms,fundamental,octave);
        }
        // Exercise mode crossfades and moving parameters on mixed material.
        Bass sweep; sweep.prepare(sr);
        for(int i=0;i<static_cast<int>(sr*2);++i)
        {
            const float t=static_cast<float>(i/sr);
            const int a=static_cast<int>(t*8)%Bass::count;
            const float blend=t*8-std::floor(t*8);
            Bass::Weights w{}; w[a]=1-blend; w[(a+1)%Bass::count]=blend;
            auto c=settings(sr,blend,1-blend);
            c.g=Bass::tuning(30+210*blend,sr);
            const float x=0.3f*std::sin(2*pi*55*t)+0.2f*std::sin(2*pi*1300*t);
            const float y=sweep.generated(x,0,c,w);
            assert(std::isfinite(y) && std::abs(y)<20);
        }
    }
}
