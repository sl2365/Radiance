#pragma once
#include "RadianceMaximizeQuality.h"
namespace radiancefx::maximizerefine
{
// Stereo-linked programme detector. Never add gain, bypass the ceiling,
// or mix dry around the limiter. Neutral controls return the original drive.
class Protection
{
public:
    void prepare(double sr) noexcept
    {
        const auto coef=[sr](double ms){return static_cast<float>(1-std::exp(-1/(0.001*ms*sr)));};
        lowCoef=static_cast<float>(1-std::exp(-2*3.141592653589793*180/sr));
        fastA=coef(0.7); fastR=coef(12); slowA=coef(35); slowR=coef(110);
        energyCoef=coef(35); attackCoef=coef(2); releaseCoef=coef(65);
        reset();
    }
    void reset() noexcept { low1=low2={}; fast=slow=totalEnergy=lowEnergy=onset=lowShare=0; }
    float process(quality::Stereo x,float drive,float transientAmount,float bassAmount) noexcept
    {
        if(transientAmount<=0 && bassAmount<=0) return drive;
        const float pk=quality::peak(x);
        fast+=(pk>fast?fastA:fastR)*(pk-fast);
        slow+=(pk>slow?slowA:slowR)*(pk-slow);
        const float hit=std::clamp((fast-slow)/(fast+0.00003f),0.0f,1.0f);
        onset+=(hit>onset?attackCoef:releaseCoef)*(hit-onset);
        low1.l+=lowCoef*(x.l-low1.l);low1.r+=lowCoef*(x.r-low1.r);
        low2.l+=lowCoef*(low1.l-low2.l);low2.r+=lowCoef*(low1.r-low2.r);
        const float total=0.5f*(x.l*x.l+x.r*x.r);
        const float low=0.5f*(low2.l*low2.l+low2.r*low2.r);
        totalEnergy+=energyCoef*(total-totalEnergy);
        lowEnergy+=energyCoef*(low-lowEnergy);
        const float target=std::clamp(lowEnergy/(totalEnergy+1e-10f),0.0f,1.0f);
        lowShare+=attackCoef*(target-lowShare);
        const float reduction=1-(1-0.92f*transientAmount*onset)*(1-0.88f*bassAmount*lowShare);
        return drive>1 ? 1+(drive-1)*(1-reduction) : drive;
    }
private:
    quality::Stereo low1{},low2{};
    float fast=0,slow=0,totalEnergy=0,lowEnergy=0,onset=0,lowShare=0;
    float lowCoef=0,fastA=0,fastR=0,slowA=0,slowR=0,energyCoef=0,attackCoef=0,releaseCoef=0;
};

struct Reading { float truePeak=-120, crest=-120, match=1; };
class Monitor
{
public:
    void prepare(double sr) noexcept
    {
        window=std::max(1,static_cast<int>(std::round(sr*0.4)));
        gainCoef=1-std::exp(-1/(sr*0.12));
        interp.prepare(4,1.0);
        gain=1; resetMeasurement();
    }
    void resetMeasurement() noexcept
    {
        interp.clear();
        count=0; inputPower=outputPower=0; peak=samplePeak=0;
        reading={};
    }
    // Read actual local output before gain-matched audition. Crest uses
    // sample peak / RMS; true peak is the separate 4x reconstruction.
    bool push(quality::Stereo input,quality::Stereo output,bool stereo) noexcept
    {
        inputPower+=power(input,stereo); outputPower+=power(output,stereo);
        samplePeak=std::max(samplePeak,stereo?quality::peak(output):std::abs(output.l));
        if(!stereo) output.r=output.l;
        interp.push(output);
        for(int p=0;p<4;++p) peak=std::max(peak,quality::peak(interp.phase(p)));
        if(++count<window) return false;
        const double in=inputPower/count, out=outputPower/count;
        if(out>1e-12)
        {
            reading.truePeak=db(peak);
            reading.crest=std::clamp(db(samplePeak)-10.0f*static_cast<float>(std::log10(out)),0.0f,60.0f);
        }
        else {reading.truePeak=-120;reading.crest=-120;}
        // Attenuation-only audition: never add output gain above ceiling.
        if(in>1e-10 && out>1e-10) reading.match=std::clamp(static_cast<float>(std::sqrt(in/out)),0.125f,1.0f);
        count=0; inputPower=outputPower=0; peak=samplePeak=0;
        return true;
    }
    float nextGain(bool enabled) noexcept
    {
        const double target=enabled?reading.match:1.0;
        gain+=gainCoef*(target-gain);
        if(std::abs(gain-target)<1e-6f) gain=target;
        return static_cast<float>(gain);
    }
    bool fading() const noexcept { return gain!=1.0f; }
    Reading values() const noexcept {return reading;}
private:
    static double power(quality::Stereo x,bool stereo) noexcept
    {return stereo?0.5*(static_cast<double>(x.l)*x.l+static_cast<double>(x.r)*x.r):static_cast<double>(x.l)*x.l;}
    static float db(float v) noexcept {return 20*std::log10(std::max(v,1e-6f));}
    quality::Interpolator interp;
    int count=0,window=1;
    double inputPower=0,outputPower=0;
    float peak=0,samplePeak=0;
    double gain=1,gainCoef=1;
    Reading reading;
};
}
