#include "../source/RadianceTransient.h"
#include <cassert>
#include <cstdio>
#include <cmath>
using T=radiancefx::Transient;
constexpr double pi=3.141592653589793;
struct Result {double early=0,late=0,dryEarly=0,dryLate=0,peak=0;};
template<class Engine> Result measure(double sr,int mode,float level,float attack,float sustain,bool gif=false)
{
    Engine e;e.prepare(sr);typename Engine::Weights w{};w[mode]=1;
    typename Engine::Settings c{};
    if(gif){c.attackTime=8;c.sustainTime=65;c.softness=.238f;c.detectorCoefficient=Engine::frequencyCoefficient(1721,sr);}
    Result m;
    for(int n=0;n<int(sr*3);++n)
    {
        const double t=n/sr, p=std::fmod(t,.5);
        const float x=level*float(std::min(1.,p/.002)*std::exp(-p*8.)*
            (.65*std::sin(2*pi*103*t)+.25*std::sin(2*pi*827*t)+.1*std::sin(2*pi*3203*t)));
        float l=x,r=-x;
        e.process(l,r,true,attack,sustain,c,w);
        assert(std::isfinite(l)&&r==-l);
        if(attack==0&&sustain==0)assert(l==x);
        if(t>1.5)
        {
            if(p<.025){m.early+=l*l;m.dryEarly+=x*x;}
            if(p>.13&&p<.3){m.late+=l*l;m.dryLate+=x*x;}
            m.peak=std::max(m.peak,double(std::abs(l)));
        }
    }
    return m;
}
double early(Result r){return 10*std::log10(r.early/r.dryEarly);}
double late(Result r){return 10*std::log10(r.late/r.dryLate);}
int main()
{
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
        for(int mode=0;mode<T::count;++mode)
            for(float level:{.08f,.65f})
            {
                auto a=measure<T>(sr,mode,level,1,0);
                auto s=measure<T>(sr,mode,level,0,1);
                auto an=measure<T>(sr,mode,level,-1,0);
                auto sn=measure<T>(sr,mode,level,0,-1);
                measure<T>(sr,mode,level,0,0);
                assert(early(a)-late(a)>3. && late(s)-early(s)>2.);
                assert(early(an)<late(an)-1. && late(sn)<early(sn)-1.);
                if(sr==48000.)printf("Mode %d level %.2f: attack early/late %.2f/%.2f dB; sustain %.2f/%.2f dB\n",
                    mode,level,early(a),late(a),early(s),late(s));
            }
    auto g=measure<T>(48000.,T::punch,.65f,.675f,.7f,true);
    printf("GIF settings early %.2f late %.2f dB, peak %.3f\n",early(g),late(g),g.peak);
}
