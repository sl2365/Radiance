#include "../source/RadianceStereo.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using radiancefx::Stereo;
constexpr double pi=3.141592653589793;
static double sideRms(double sr,Stereo::Mode mode,float width,float lowWidth,float hz,bool mono,float cross=500.0f)
{
    Stereo fx;fx.prepare(sr);Stereo::Settings c;c.lowWidth=lowWidth;
    Stereo::Weights w{};w[mode]=1;
    const float g=Stereo::tuning(cross,sr);
    double energy=0;int n=0;
    for(int i=0;i<int(sr*1.5);++i)
    {
        const float x=0.2f*float(std::sin(2*pi*hz*i/sr));
        float l=x,r=mono?x:-x;const float m=l+r;
        fx.process(l,r,width,g,c,w);
        assert(std::isfinite(l)&&std::isfinite(r)&&std::abs(l+r-m)<0.000001f);
        if (width==0 && lowWidth==0) assert(l==x && r==(mono?x:-x));
        if(i>=int(sr*0.5)) {const float side=0.5f*(l-r);energy+=side*side;++n;}
    }
    return std::sqrt(energy/n);
}
int main()
{
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        for(auto mode:{Stereo::haas,Stereo::decorrelate})
        {
            const double hf=std::hypot(sideRms(sr,mode,1,0,1733,true),sideRms(sr,mode,1,0,2511,true));
            const double lf=sideRms(sr,mode,1,0,35,true);
            assert(hf>0.025&&lf<hf*0.3);
            assert(sideRms(sr,mode,0,0,1733,true)==0);
            assert(sideRms(sr,mode,-1,0,800,false)<0.000001);
            std::printf("%.0f mode %d: mono-derived side HF %.5f LF %.5f\n",sr,mode,hf,lf);
        }
        const double reference=0.2/std::sqrt(2.);
        assert(sideRms(sr,Stereo::dualBand,0,-1,30,false)<reference*0.1);
        assert(sideRms(sr,Stereo::dualBand,0,-1,6000,false)>reference*0.95);
        assert(sideRms(sr,Stereo::dualBand,-1,0,30,false)>reference*0.95);
        assert(sideRms(sr,Stereo::dualBand,-1,0,6000,false)<reference*0.1);
        assert(sideRms(sr,Stereo::dualBand,-1,-1,700,false)<0.000001);
        assert(sideRms(sr,Stereo::dualBand,1,1,700,true)==0);
        Stereo fx;fx.prepare(sr);
        for(int i=0;i<int(sr*2);++i)
        {
            const float t=float(i/sr),f=0.5f+0.5f*std::sin(8*t);
            Stereo::Settings c;c.lowWidth=2*f-1;c.delayMs=0.2f+19.8f*f;c.diffusion=f;c.spread=1-f;c.guard=f;
            c.lowCutCoefficient=Stereo::lowCutTuning(300*f,sr);
            Stereo::Weights w{};const int a=int(t*10)%Stereo::count;const float z=t*10-std::floor(t*10);
            w[a]=1-z;w[(a+1)%Stereo::count]=z;
            float l=0.4f*std::sin(2*pi*81*t)+0.16f*std::sin(2*pi*1300*t),r=l*0.3f;const float sum=l+r;
            fx.process(l,r,2*f-1,Stereo::tuning(40+3960*f,sr),c,w);
            assert(std::isfinite(l)&&std::isfinite(r)&&std::abs(l+r-sum)<0.000002f&&std::abs(l)<10&&std::abs(r)<10);
        }
    }
}
