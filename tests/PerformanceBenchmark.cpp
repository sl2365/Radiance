// Standalone engine timing, not a host CPU measurement. Compile with -O3
// (no fast-math). Stereo samples at 48/96 kHz, one representative mode each.
#include "RadianceIdleRender.h"
#include "RadianceMaximizeLive.h"
#include "RadianceExciter.h"
#include "RadianceExciteQuality.h"
#include "RadianceBass.h"
#include "RadianceBassQuality.h"
#include "RadianceAir.h"
#include "RadianceAirQuality.h"
#include "RadianceWarmth.h"
#include "RadianceWarmthQuality.h"
#include "RadiancePresenceQuality.h"
#include "RadianceSpectral.h"
#include "RadianceTransient.h"
#include "RadianceStereo.h"
#include "RadiancePhase.h"
#include "RadianceKick.h"
#include "RadianceKickTone.h"
#include "RadianceKickEnhance.h"
#include "RadianceDrums.h"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>
#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#endif
using namespace radiancefx;
namespace {
constexpr int count=512, blocks=1000;
using Block=std::array<float,count>;
volatile double sink=0;
Block inputL,inputR;
template<class F> double run(F fn)
{
    double best=1e9;
    for(int trial=0;trial<3;++trial)
    {
        const auto start=std::chrono::steady_clock::now();
        double sum=0;
        for(int b=0;b<blocks;++b)
        {
            auto l=inputL,r=inputR;
            fn(l,r);
            for(int i=0;i<count;++i) sum+=l[i]+r[i];
        }
        sink=sum;
        const double ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/(count*blocks);
        best=std::min(best,ns);
    }
    return best;
}
template<class F> void engine(const char* name,F fn)
{
    std::cout<<std::left<<std::setw(24)<<name<<std::right<<std::fixed<<std::setprecision(2)
             <<run([&](Block& l,Block& r){for(int n=0;n<count;++n)fn(l[n],r[n]);})<<" ns/frame\n";
}
template<class E> typename E::Weights weights(int mode){typename E::Weights w{};w[mode]=1;return w;}
}
int main()
{
#if defined(__SSE2__) || defined(_M_X64)
    // Match ScopedNoDenormals in the real audio callback on x86/x64.
    _mm_setcsr(_mm_getcsr() | 0x8040u);
#endif
    std::mt19937 rng(86);std::uniform_real_distribution<float> noise(-.04f,.04f);
    for(int n=0;n<count;++n){inputL[n]=.3f*std::sin(n*.023f)+noise(rng);inputR[n]=.24f*std::sin(n*.031f)+noise(rng);}
    for(double sr:{48000.,96000.})
    {
        std::cout<<"\n"<<sr<<" Hz; 512 stereo frames, best of three, includes copies/checksum\n";
        quality::Path path;path.prepare(sr,0);
        engine("Idle reference",[&](float& l,float& r){quality::PathInput in;in.wet=in.dry={l,r};in.final={1,1,1,1,0,0};auto o=path.process(in).render();l=idle::sanitise(o.l);r=idle::sanitise(o.r);});
        std::cout<<"Idle fast path          "<<run([](Block& l,Block& r){idle::renderBlock(l.data(),count,1,1,0);idle::renderBlock(r.data(),count,1,1,0);})<<" ns/frame\n";
        Exciter e;Exciter::Settings es;es.pole=Exciter::highpassPole(3500,sr);es.dc=Exciter::dcPole(sr);es.tonePole=Exciter::colourPole(sr);es.bandG=Exciter::bandTuning(800,sr);es.third=.5f;es.fourth=.5f;
        auto ew=weights<Exciter>(Exciter::selective);
        engine("Excite Selective",[&](float& l,float& r){l+=.5f*e.generated(l,0,es,ew);r+=.5f*e.generated(r,1,es,ew);});
        for(int choice=0;choice<3;++choice)
        {
            harmonic::ExciteQuality eq;eq.prepare(sr,choice);
            engine(choice==0?"Excite quality Off":choice==1?"Excite Selective 2x":"Excite Selective 4x",
                [&](float& l,float& r){float a=0,b=0;eq.generated(l,r,true,es,ew,a,b);l+=.5f*a;r+=.5f*b;});
        }
        Bass b;b.prepare(sr);Bass::Settings bs;bs.g=Bass::tuning(100,sr);auto bw=weights<Bass>(Bass::harmonics);
        engine("Bass Harmonics",[&](float& l,float& r){l+=.5f*b.generated(l,0,bs,bw);r+=.5f*b.generated(r,1,bs,bw);});
        Bass::Settings fold=bs;fold.g=Bass::tuning(240,sr);fold.drive=1;
        auto fw=weights<Bass>(Bass::wavefold);
        for(int choice=0;choice<3;++choice)
        {
            harmonic::BassQuality bq;bq.prepare(sr,choice,Bass::wavefold);
            engine(choice==0?"Bass Wavefold Off":choice==1?"Bass Wavefold 2x":"Bass Wavefold 4x",
                [&](float& l,float& r){float a=0,b=0;bq.generated(l,r,true,fold,fw,a,b);l+=.5f*a;r+=.5f*b;});
        }
        BassManagement bm;bm.prepare(sr);BassManagement::Settings bms;bms.crossoverG=BassManagement::tuning(100,sr);bms.compression=.5f;bms.punch=.3f;bms.mono=.5f;bms.response=.01f;
        engine("Bass Manage",[&](float& l,float& r){bm.process(l,r,true,bms);});
        Air a;a.prepare(sr);Air::Settings as;auto ac=Air::tuning(7000,sr);auto aw=weights<Air>(Air::harmonicAir);
        engine("Air Harmonic",[&](float& l,float& r){l+=.5f*a.generated(l,0,ac,as,aw);r+=.5f*a.generated(r,1,ac,as,aw);});
        for(int choice=0;choice<3;++choice)
        {
            harmonic::AirQuality aq;aq.prepare(sr,choice,Air::harmonicAir);
            engine(choice==0?"Air quality Off":choice==1?"Air Harmonic 2x":"Air Harmonic 4x",
                [&](float& l,float& r){float x=0,y=0;aq.generated(l,r,true,ac,as,aw,x,y);l+=.5f*x;r+=.5f*y;});
        }
        Warmth w;w.prepare(sr);Warmth::Settings ws;auto wg=Warmth::tuning(600,sr);auto ww=weights<Warmth>(Warmth::tube);
        engine("Warmth Tube",[&](float& l,float& r){l+=.5f*w.generated(l,0,wg,ws,ww);r+=.5f*w.generated(r,1,wg,ws,ww);});
        for(int choice=0;choice<3;++choice)
        {
            harmonic::WarmthQuality wq;wq.prepare(sr,choice);
            engine(choice==0?"Warmth quality Off":choice==1?"Warmth Tube 2x":"Warmth Tube 4x",
                [&](float& l,float& r){float x=0,y=0;wq.generated(l,r,true,wg,ws,ww,x,y);l+=.5f*x;r+=.5f*y;});
        }
        Presence p;p.prepare(sr);Presence::Settings ps;auto pc=Presence::tuning(3000,sr);auto pw=weights<Presence>(Presence::edge);
        engine("Presence Edge",[&](float& l,float& r){l+=.5f*p.generated(l,0,pc,ps,pw);r+=.5f*p.generated(r,1,pc,ps,pw);});
        for(int choice=0;choice<3;++choice)
        {
            harmonic::PresenceQuality pq;pq.prepare(sr,choice,Presence::edge);
            engine(choice==0?"Presence quality Off":choice==1?"Presence Edge 2x":"Presence Edge 4x",
                [&](float& l,float& r){float x=0,y=0;pq.generated(l,r,true,pc,ps,pw,x,y);l+=.5f*x;r+=.5f*y;});
        }
        Spectral sp;sp.prepare(sr);Spectral::Settings sps;auto spw=weights<Spectral>(Spectral::dynamics);
        engine("Spectral Dynamics",[&](float& l,float& r){sp.process(l,r,true,.5f,.01f,sps,spw);});
        Transient t;t.prepare(sr);Transient::Settings ts;ts.highAttack=.5f;auto tw=weights<Transient>(Transient::multiband);
        engine("Transient Multiband",[&](float& l,float& r){t.process(l,r,true,.5f,.2f,ts,tw);});
        Stereo st;st.prepare(sr);Stereo::Settings sts;auto stw=weights<Stereo>(Stereo::decorrelate);auto stg=Stereo::tuning(600,sr);
        engine("Stereo Decorrelate",[&](float& l,float& r){st.process(l,r,.5f,stg,sts,stw);});
        Phase ph;ph.reset();Phase::Settings phs;phs.amount=.5f;auto phw=weights<Phase>(Phase::rotation);
        engine("Phase Rotation",[&](float& l,float& r){ph.process(l,r,true,phs,phw);});
        Maximize::Settings ms;ms.releaseCoefficient=Maximize::releaseTuning(70,sr);auto mw=weights<Maximize>(Maximize::adaptive);
        for(int config:{0,2|(2<<3)|32})
        {
            quality::Path mp;mp.prepare(sr,config);
            engine(config?"Maximize 2ms/4x/TP":"Maximize Adaptive",[&](float& l,float& r){quality::PathInput in;in.wet=in.dry={l,r};in.drive=2;in.blend=1;in.ceiling=.9f;in.settings=ms;in.weights=mw;in.final={1,1,1,1,0,0};auto o=mp.process(in).render();l=o.l;r=o.r;});
        }
        Kick k;k.prepare(sr);Kick::Settings ks{55,.5f,.3f,.3f,.4f,.2f};
        engine("Kick Shape",[&](float& l,float& r){k.process(l,r,true,ks);});
        KickTone kt;kt.prepare(sr);KickTone::Settings kts{55,30,.3f,.2f,.2f,.5f,.5f};
        engine("Kick Tone",[&](float& l,float& r){kt.process(l,r,true,kts);});
        KickEnhance ke;ke.prepare(sr);KickEnhance::Settings kes{.5f,.5f,.5f,.5f,.5f};
        engine("Kick Enhance",[&](float& l,float& r){ke.process(l,r,true,kes);});
        for(int choice:{1,2})
        {
            KickTone kq;kq.prepare(sr,choice);
            engine(choice==1?"Kick Heat 2x":"Kick Heat 4x",
                [&](float& l,float& r){kq.process(l,r,true,kts);});
            KickEnhance eq;eq.prepare(sr,choice);
            engine(choice==1?"Kick Clip 2x":"Kick Clip 4x",
                [&](float& l,float& r){eq.process(l,r,true,kes);});
        }
        Drums d;d.prepare(sr);Drums::Settings ds{.5f,.5f,.5f,.5f,.5f,1};
        engine("Drums",[&](float& l,float& r){d.process(l,r,true,ds);});
    }
}
