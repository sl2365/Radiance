#include "RadianceBassQuality.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>
#include <vector>
using namespace radiancefx;
constexpr double pi=3.141592653589793;
Bass::Settings settings(double sr)
{
    Bass::Settings c;
    c.g=Bass::tuning(240,sr);c.synthesisG=c.g;
    c.response=Bass::responseCoefficient(90,sr);
    c.cutCoefficient=Bass::lowCutCoefficient(30,sr);
    c.drive=1.0f;
    return c;
}
// Coherent one-second measurement of folded high-order wavefold harmonics.
// Probe low in-band frequencies which are not original integer harmonics.
double aliasRms(double sr,int choice)
{
    harmonic::BassQuality q;q.prepare(sr,choice,Bass::wavefold);
    auto c=settings(sr);Bass::Weights w{};w[Bass::wavefold]=1;
    int nSamples=static_cast<int>(sr);
    constexpr int f=239;
    std::vector<float> y(static_cast<std::size_t>(nSamples));
    for(int n=0;n<2*nSamples;++n)
    {
        float x=1.6f*static_cast<float>(std::sin(2*pi*f*n/sr)),l=0,r=0;
        q.generated(x,0,false,c,w,l,r);
        if(n>=nSamples)y[static_cast<std::size_t>(n-nSamples)]=l;
    }
    double power=0;
    // Odd harmonics around Fs produce alias frequencies in the lower band.
    for(int order=static_cast<int>(sr/f)-18;order<=static_cast<int>(sr/f)+18;++order)
    {
        if(order%2==0)continue;
        const int alias=std::abs(order*f-nSamples);
        if(alias==0 || alias%f==0)continue;
        double real=0,imag=0;
        for(int n=0;n<nSamples;++n)
        {
            const double a=2*pi*alias*n/sr;
            real+=y[static_cast<std::size_t>(n)]*std::cos(a);
            imag+=y[static_cast<std::size_t>(n)]*std::sin(a);
        }
        power+=(real*real+imag*imag)*4/(sr*sr);
    }
    return std::sqrt(power);
}
double response(double sr,int mode,int choice,float drive)
{
    harmonic::BassQuality q;q.prepare(sr,choice,mode);
    auto c=settings(sr);c.drive=drive;
    Bass::Weights w{};w[mode]=1;
    double power=0;
    for(int n=0;n<24000;++n)
    {
        float l=0,r=0,x=.5f*static_cast<float>(std::sin(2*pi*90*n/sr));
        q.generated(x,x,true,c,w,l,r);
        assert(l==r && std::isfinite(l));
        if(n>=12000)power+=l*l;
    }
    return std::sqrt(power/12000);
}
int main()
{
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        std::mt19937 rng(72);
        std::uniform_real_distribution<float> rand(-.8f,.8f);
        for(int mode=0;mode<Bass::count;++mode)
        {
            harmonic::BassQuality q;
            // Even if a higher choice is stored, unsupported modes are exact.
            const int choice=harmonic::BassQuality::supportsMode(mode)?0:2;
            q.prepare(sr,choice,mode);
            Bass reference;reference.prepare(sr);
            auto c=settings(sr);
            Bass::Weights w{};w[mode]=1;
            for(int n=0;n<3000;++n)
            {
                c.drive=.5f+.4f*rand(rng);c.dynamics=rand(rng);
                c.soften=.5f+.4f*rand(rng);c.harmonic=rand(rng);
                c.g=Bass::tuning(135+100*rand(rng),sr);
                c.cutMix=.4f;
                const float x=rand(rng),y=rand(rng);
                float l=0,r=0;q.generated(x,y,true,c,w,l,r);
                assert(l==reference.generated(x,0,c,w)&&r==reference.generated(y,1,c,w));
            }
        }
        for(int mode:{Bass::harmonics,Bass::virtualBass,Bass::saturation,Bass::octaveUp,Bass::wavefold})
        {
            const double off=response(sr,mode,0,.8f);
            for(int choice=1;choice<=2;++choice)
            {
                const double os=response(sr,mode,choice,.8f);
                assert(off>.001 && os>off*.6 && os<off*1.6);
            }
        }
        // Zero drive produces no correction for these three modes at every rate.
        for(int mode:{Bass::saturation,Bass::octaveUp,Bass::wavefold})
            for(int choice:{0,1,2}) assert(response(sr,mode,choice,0)==0);
        // Switching among supported/unsupported modes and quality choices.
        // Original period tracker remains warm; right channel stays isolated.
        harmonic::BassQuality q;q.prepare(sr,0,Bass::wavefold);
        auto c=settings(sr);
        Bass::Weights w{};w[Bass::wavefold]=1;
        for(int n=0;n<18000;++n)
        {
            if(n%173==0)
            {
                int mode=(n/173)%Bass::count;w={};w[mode]=1;
                q.setChoice((n/173)%3,mode,true);
            }
            float l=0,r=0;q.generated(.6f*static_cast<float>(std::sin(2*pi*110*n/sr)),0,true,c,w,l,r);
            assert(std::isfinite(l)&&std::abs(l)<15&&r==0);
        }
        // Direct path eventually returns to the continuously warm reference
        // after leaving nonlinear modes; exact sample comparison after fade.
        q.prepare(sr,2,Bass::wavefold);Bass original;original.prepare(sr);
        w={};w[Bass::wavefold]=1;
        for(int n=0;n<static_cast<int>(.12*sr);++n)
        {
            if(n==static_cast<int>(.04*sr)){w={};w[Bass::subharmonic]=1;q.setChoice(2,Bass::subharmonic,true);}
            float x=.4f*static_cast<float>(std::sin(2*pi*110*n/sr)),l=0,r=0;
            q.generated(x,x,true,c,w,l,r);
            float refL=original.generated(x,0,c,w),refR=original.generated(x,1,c,w);
            if(n>static_cast<int>(.07*sr))assert(l==refL&&r==refR);
        }
        if(sr<=48000)
        {
            const double a=aliasRms(sr,0),b=aliasRms(sr,1),d=aliasRms(sr,2);
            std::cout<<sr<<" Hz folded Wavefold alias RMS "<<a<<" / "<<b<<" / "<<d
                <<"; reduction "<<20*std::log10(a/b)<<" / "<<20*std::log10(a/d)<<" dB\n";
            assert(a>1e-6&&b<a*.5&&d<a*.5);
        }
        std::cout<<sr<<" Hz BASS oversampling regression passed\n";
    }
}
