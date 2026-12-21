#include "../source/RadianceExciter.h"
#include "../source/RadianceExciteSpectrum.h"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <memory>
using E=radiancefx::Exciter;
constexpr double pi=3.141592653589793;
struct Result { std::array<double,5> line{}; double rms=0; };
Result measure(double sr, double source, float centre, float width, int order)
{
    E e; E::Settings c{};
    c.pole=E::highpassPole(3500,sr); c.dc=E::dcPole(sr); c.tonePole=E::colourPole(sr);
    c.bandG=E::bandTuning(centre,sr); c.bandK=E::bandDamping(width);
    c.second=order==2?1.f:0.f;c.third=order==3?1.f:0.f;c.fourth=order==4?1.f:0.f;
    E::Weights w{};w[E::selective]=1;
    Result v;
    std::array<double,5> re{},im{};
    for(int n=0;n<int(sr*2);++n)
    {
        const double phase=2*pi*source*n/sr;
        const float x=.20f*static_cast<float>(std::cos(phase));
        float y=e.generated(x,0,c,w);
        assert(std::isfinite(y));
        assert(e.generated(x,1,c,w)==y);
        if(n>=int(sr))
        {
            for(int k=0;k<=4;++k){re[k]+=y*std::cos(k*phase);im[k]+=y*std::sin(k*phase);}
            v.rms+=y*y;
        }
    }
    for(int k=0;k<=4;++k)v.line[k]=2*std::hypot(re[k],im[k])/sr;
    v.rms=std::sqrt(v.rms/sr);
    return v;
}
static void sweeps(double sr)
{
    E e;E::Settings c{};E::Weights w{};
    c.pole=E::highpassPole(3500,sr);c.dc=E::dcPole(sr);c.tonePole=E::colourPole(sr);
    for(int n=0;n<int(sr*2);++n)
    {
        const float p=static_cast<float>(n/(2*sr));
        c.bandG=E::bandTuning(80+3920*p,sr);c.bandK=E::bandDamping(.5f+2.5f*p);
        c.second=p;c.third=1-p;c.fourth=p;c.tone=2*p-1;c.drive=p;c.dynamics=1-2*p;
        w[E::selective]=p;w[E::balanced]=1-p;
        const float x=.8f*static_cast<float>(std::sin(2*pi*180*n/sr)+.2*std::cos(2*pi*2651*n/sr));
        const auto y=e.generated(x,0,c,w);
        assert(std::isfinite(y)&&std::abs(y)<20);
        assert(e.generated(0,1,c,w)==0);
    }
    e.reset();w={};w[E::selective]=1;c.second=c.third=c.fourth=1;
    for(int n=0;n<1000;++n)assert(e.generated(0,0,c,w)==0);
}
static void captureTest(double sr)
{
    using namespace radiancefx::excitedisplay;
    auto capture=std::make_unique<ExciteCapture>();
    auto frame=std::make_unique<ExciteFrame>();
    auto check=[&](std::size_t length)
    {
        for(std::size_t n=0;n<length;n+=128)
        {
            assert(capture->beginBlock(true,sr,false,length));
            for(std::size_t i=0;i<128;++i)assert(capture->push(.1f,0,.2f,0));
            const bool ready=capture->read(*frame);
            assert(ready==(n+128==length));
        }
        assert(frame->length==length&&frame->input[0][0]==.1f&&frame->added[0][length-1]==.2f);
    };
    check(size);
    check(bassWindowLength(sr));
    assert(!capture->beginBlock(false,sr,false));
    assert(!capture->read(*frame));
    check(size);
}
int main()
{
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        for(int k=2;k<=4;++k)
        {
            const auto r=measure(sr,500,500,1.5f,k);
            std::printf("%.0f order %d: %.4f fundamental %.4f, other %.4f %.4f %.4f\n",sr,k,r.line[k],r.line[1],r.line[2],r.line[3],r.line[4]);
            assert(r.line[k]>.12&&r.line[0]<.005);
            for(int j=1;j<=4;++j)if(j!=k)assert(r.line[j]<r.line[k]*.12);
        }
        const auto centre=measure(sr,500,500,1,2);
        const auto reject=measure(sr,500,2000,1,2);
        const auto wide=measure(sr,500,2000,3,2);
        assert(reject.rms<centre.rms*.08 && wide.rms>reject.rms*3);
        assert(measure(sr,500,500,1,0).rms==0);
        if(sr==32000.)assert(measure(sr,4000,4000,1,4).rms<.005);
        sweeps(sr);captureTest(sr);
    }
    puts("Selective harmonic generation and spectrum capture tests passed.");
}
