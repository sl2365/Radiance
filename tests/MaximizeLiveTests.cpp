#include "RadianceMaximizeLive.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace radiancefx;
using namespace radiancefx::quality;
int main()
{
    // Check the refactored zero-latency path against the original core and
    // final mix, including DELTA and bypass. No audio change at defaults.
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> d(-.9f,.9f);
    for(int mode=0;mode<5;++mode)
    {
        Path path;path.prepare(48000,0);
        MasteringDynamics original;original.prepare(48000);
        for(int i=0;i<20000;++i)
        {
            PathInput input; input.wet={d(rng),d(rng)};input.dry={d(rng),d(rng)};
            input.final={.83f,.71f,.63f,1.1f,.12f,.23f};input.drive=4;input.requestedDrive=4;
            input.ceiling=.8f;input.blend=.91f;input.weights[mode]=1;input.linkage=.65f;input.measure=true;
            Stereo wet=input.wet;
            const float applied=original.process(wet.l,wet.r,true,input.drive,input.ceiling,input.blend,input.settings,input.weights,input.linkage);
            const auto out=path.process(input);
            assert(out.wet.l==wet.l&&out.wet.r==wet.r);
            assert(out.localDry.l==input.wet.l&&out.globalDry.r==input.dry.r);
            assert(out.ratio==applied/(1+input.blend*(input.requestedDrive-1)));
            const auto f=input.final;
            const float dl=(wet.l-input.wet.l)*f[0],dr=(wet.r-input.wet.r)*f[0];
            wet.l*=f[0];wet.r*=f[0];
            float l=f[3]*(input.dry.l*(1-f[2])+wet.l*f[2]),r=f[3]*(input.dry.r*(1-f[2])+wet.r*f[2]);
            l+=f[5]*(f[3]*dl-l);r+=f[5]*(f[3]*dr-r);
            l*=f[1];r*=f[1];
            const auto actual=out.render(1);
            assert(actual.l==l+(input.dry.l-l)*f[4]);assert(actual.r==r+(input.dry.r-r)*f[4]);
        }
    }
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        // All 48 quality settings retain an exact dry/bypass delay.
        for(int look=0;look<6;++look)for(int os=0;os<4;++os)for(int tp=0;tp<2;++tp)
        {
            Path p;p.prepare(sr,look|(os<<3)|(tp<<5));
            constexpr int times[]={0,1,2,5,10,20};
            const int expected=static_cast<int>(std::round(sr*times[look]*.001))+(os>0?24:0)+(tp?12+std::max(13,static_cast<int>(std::round(sr*.003))):0);
            assert(p.delay()==expected);
            for(int i=0;i<p.delay()+100;++i)
            {
                PathInput in;in.dry=in.wet={i==10?.25f:0.f,i==10?-.5f:0.f};
                in.final={1,1,.37f,1,0,0};
                auto out=p.process(in);auto rendered=out.render(1);
                const float l=i==p.delay()+10?.25f:0.f,r=i==p.delay()+10?-.5f:0.f;
                assert(std::abs(rendered.l-l)<1e-7f&&std::abs(rendered.r-r)<1e-7f);
                assert(out.globalDry.l==l&&out.localDry.r==r);
            }
        }
        // Repeated live config changes: never mute constant audio, warm before
        // blending, fade smoothly, and preserve both channels at endpoints.
        Path old;old.prepare(sr,0);
        auto sample=[&](){PathInput in;in.dry=in.wet={.25f,-.5f};in.final={1,1,.6f,1,0,0};return in;};
        for(int i=0;i<100;++i)old.process(sample());
        for(int cfg:{5|24|32,1,16,32,0,3|8|32,0})
        {
            Path next;next.prepare(sr,cfg);
            Transition transition;transition.begin(sr,next.delay());float previous=0;int count=0;
            while(!transition.done())
            {
                MixedOutput out;out.a=old.process(sample());out.b=next.process(sample());out.amount=transition.next();
                assert(out.amount>=previous&&out.amount<=1);previous=out.amount;
                const auto y=out.render(1),b=out.bypass();
                assert(std::abs(y.l-.25f)<1e-7f&&std::abs(y.r+.5f)<1e-7f);
                assert(std::abs(b.l-.25f)<1e-7f&&std::abs(b.r+.5f)<1e-7f);
                assert(++count<sr*.06);
            }
            assert(previous==1);old=std::move(next);assert(old.config()==cfg);
        }
        // Active signal: two different delays and clipping modes must
        // remain finite and sample-ceiling bounded through the transition.
        Path p,q;p.prepare(sr,0);q.prepare(sr,5|24|32);
        int phase=0;
        const auto activeInput=[&](){
            PathInput in;const float v=.8f*static_cast<float>(std::sin(2*3.141592653589793*997*phase++/sr));
            in.dry=in.wet={v,-v*.7f};in.final={1,1,1,1,0,0};
            in.drive=in.requestedDrive=5;in.blend=1;in.ceiling=.8f;
            in.weights[Maximize::hardClip]=1;return in;
        };
        for(int i=0;i<sr*.05;++i)p.process(activeInput());
        Transition t;t.begin(sr,q.delay());
        while(!t.done())
        {
            const auto in=activeInput();MixedOutput o;
            o.a=p.process(in);o.b=q.process(in);o.amount=t.next();
            const auto v=o.render(1);
            assert(std::isfinite(v.l)&&std::isfinite(v.r));
            assert(std::abs(v.l)<=.800001f&&std::abs(v.r)<=.800001f);
        }
        assert(old.delay()==0);
        std::cout<<sr<<" Hz: all 48 latency configs, repeated transitions, dry and bypass PASS\n";
    }
}
