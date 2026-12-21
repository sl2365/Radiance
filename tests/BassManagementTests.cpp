#include "../source/RadianceBass.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using radiancefx::Bass;
using radiancefx::BassManagement;
constexpr double pi=3.141592653589793;
struct Result { double l,r,mid,side; };
static Result measure(double sr, float hz, float amp, bool anti, BassManagement::Settings s)
{
    BassManagement m; m.prepare(sr);
    s.crossoverG=BassManagement::tuning(100,sr);
    s.response=Bass::responseCoefficient(90,sr);
    double l2=0,r2=0,mid2=0,side2=0; int n=0;
    for(int i=0;i<int(sr*2);++i)
    {
        float x=amp*float(std::sin(2*pi*hz*i/sr)),l=x,r=anti?-x:x;
        m.process(l,r,true,s);
        assert(std::isfinite(l)&&std::isfinite(r));
        if(i>=int(sr)) { ++n; l2+=l*l;r2+=r*r;mid2+=(l+r)*(l+r)*0.25;side2+=(l-r)*(l-r)*0.25; }
    }
    const double ref=amp/std::sqrt(2.0);
    return {std::sqrt(l2/n)/ref,std::sqrt(r2/n)/ref,std::sqrt(mid2/n)/ref,std::sqrt(side2/n)/ref};
}
static double cut(double sr,float hz)
{
    Bass b;b.prepare(sr);Bass::Weights w{};w[Bass::resonantCut]=1;
    Bass::Settings s;s.g=Bass::tuning(100,sr);s.response=Bass::responseCoefficient(90,sr);
    double u=0,v=0;
    for(int i=0;i<int(sr*2);++i) {
        float x=0.2f*float(std::sin(2*pi*hz*i/sr)),y=x+b.generated(x,0,s,w);
        if(i>=int(sr)){u+=x*x;v+=y*y;}
    }
    return std::sqrt(v/u);
}
int main()
{
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        BassManagement m;m.prepare(sr);BassManagement::Settings s{};
        s.crossoverG=BassManagement::tuning(100,sr);s.response=Bass::responseCoefficient(90,sr);
        for(int i=0;i<1000;++i) { float l=float(std::sin(i)),r=-0.5f*l, a=l,b=r;m.process(l,r,true,s);assert(l==a&&r==b); }
        assert(Bass::tuning(30,sr)==BassManagement::tuning(30,sr));
        assert(Bass::tuning(240,sr)==BassManagement::tuning(240,sr));
        const double cutLow=cut(sr,20),cutHigh=cut(sr,2000);
        s.compression=1;auto comp=measure(sr,40,0.8f,false,s);auto upper=measure(sr,2000,0.8f,false,s);
        s.compression=0;s.shelf=1;auto shelf=measure(sr,20,0.3f,false,s);
        s.shelf=0;s.clarity=1;auto clarity=measure(sr,180,0.3f,false,s);
        s.clarity=0;s.mono=1;auto mono=measure(sr,10,0.3f,true,s);auto side=measure(sr,2000,0.3f,true,s);auto mid=measure(sr,40,0.3f,false,s);
        s.mono=0;s.rumble=1;auto rumble=measure(sr,10,0.3f,false,s);
        s.rumble=0;s.solo=1;auto solo=measure(sr,2000,0.3f,false,s);
        std::printf("%.0f Hz cut %.3f/%.3f comp %.3f/%.3f shelf %.3f clarity %.3f mono %.3f/%.3f mid %.3f rumble %.3f solo %.3f\n",sr,cutLow,cutHigh,comp.l,upper.l,shelf.l,clarity.l,mono.side,side.side,mid.mid,rumble.l,solo.l);
        assert(cutLow<0.10 && std::abs(cutHigh-1)<0.02);
        assert(comp.l<0.8 && std::abs(upper.l-1)<0.02);
        assert(shelf.l>1.6 && clarity.l<0.85);
        assert(mono.side<0.15 && side.side>0.98 && std::abs(mid.mid-1)<0.00001);
        assert(rumble.l<0.15 && solo.l<0.01);
        s.solo=0;s.shelf=1;s.mid=1;
        for(int i=0;i<int(sr);++i){
            float l=0.4f*float(std::sin(i*2*pi*70/sr)),r=0.1f*float(std::sin(i*2*pi*100/sr)), old=l-r;
            m.process(l,r,true,s);assert(std::abs(l-r-old)<0.000001f);
        }
        // Return to exact neutral operation even after the filters ran.
        s={};float l=0.43f,r=-0.21f;m.process(l,r,true,s);assert(l==0.43f&&r==-0.21f);
        m.reset();
        for(int i=0;i<int(sr*2);++i){
            float t=float(i/sr),a=0.5f+0.5f*std::sin(7*t);
            s.crossoverG=BassManagement::tuning(10+390*a,sr);s.response=Bass::responseCoefficient(10+240*a,sr);
            s.compression=a;s.punch=2*a-1;s.shelf=3*a-0.7f;s.clarity=a;s.mono=a;s.mid=1-a;s.rumble=a;s.solo=1-a;
            l=0.4f*std::sin(2*pi*60*t)+0.15f*std::sin(2*pi*1000*t);r=-l*0.8f;
            m.process(l,r,true,s);assert(std::isfinite(l)&&std::isfinite(r)&&std::abs(l)<10&&std::abs(r)<10);
        }
    }
}
