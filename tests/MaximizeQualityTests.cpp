#include "RadianceMaximizeQuality.h"
#include <iostream>
#include <cassert>
#include <random>
using namespace radiancefx;
using namespace radiancefx::quality;
int main() {
  for(double sr:{32000.,44100.,48000.,96000.,192000.})
  for(int look:{0,1,5,20}) for(int os:{1,2,4,8}) for(bool tp:{false,true}) {
    Engine e; e.prepare(sr,look,os,tp);
    Maximize::Weights w{};w[Maximize::clean]=1;
    int latency=e.delay(), size=latency+300;
    for(int i=0;i<size;i++){
      Stereo x{i==100?0.3f:0,i==100?-0.2f:0},dry;
      e.process(x,dry,true,1,1,0,{},w,1);
      assert(x.l==(i==100+latency?0.3f:0)); assert(x.r==(i==100+latency?-0.2f:0));
      assert(x.l==dry.l&&x.r==dry.r);
    }
    if(!tp){
      e.prepare(sr,look,os,tp);
      int peakIndex=0;float pk=0;
      for(int i=0;i<size;i++){
        Stereo x{i==100?0.1f:0,0},dry;
        e.process(x,dry,true,1,1,1,{},w,1);
        if(std::abs(x.l)>pk){pk=std::abs(x.l);peakIndex=i;}
      }
      if(peakIndex!=100+latency){std::cerr<<"delay "<<sr<<" "<<look<<" "<<os<<" observed "<<peakIndex<<" expected "<<100+latency<<"\n";return 2;}
    }
  }
  std::cout<<"all 160 dry/impulse alignment configurations pass\n";
  // Sliding-minimum/average must anticipate, not overshoot the gain
  // target of the sample delayed by the selected lookahead.
  Anticipation a; a.prepare(64);
  for(int i=0;i<200;i++){
      const float g=a.push(i==80?0.25f:1.0f);
      if(i==80) assert(g<1 && g>0.25f);
      if(i==144) assert(g<=0.250001f);
  }
  for(int os:{1,2,4,8}) for(int mode=0;mode<5;mode++){
    Engine e;e.prepare(48000,5,os,true); Interpolator reference; reference.prepare(8,1.0);
    Maximize::Weights w{}; w[mode]=1;
    float maxSample=0,maxTP=0;
    for(int i=0;i<50000;i++){
      float val=0.85f*std::sin(2*3.141592653589793*0.24*i+0.71);
      Stereo x{val,-val*0.8f},dry;
      e.process(x,dry,true,4,0.8f,1,{},w,1);
      assert(std::isfinite(x.l)&&std::isfinite(x.r));
      if(i>5000){maxSample=std::max(maxSample,peak(x)); reference.push(x); for(int p=0;p<8;p++)maxTP=std::max(maxTP,peak(reference.phase(p)));}
    }
    std::cout<<os<<"x mode "<<mode<<" sample "<<maxSample<<" TP "<<maxTP<<"\n";
    assert(maxSample<=0.800001f);assert(maxTP<=0.800001f);
  }
  std::mt19937 rng(19);
  std::uniform_real_distribution<float> dist(-1,1);
  for(int os:{1,2,4,8}) for(int mode=0;mode<5;mode++){
    Engine e;e.prepare(48000,0,os,true);
    Interpolator reference;reference.prepare(8,1.0);
    Maximize::Weights w{};w[mode]=1;
    for(int i=0;i<60000;i++){
      Stereo x{dist(rng),dist(rng)},dry;
      e.process(x,dry,true,6,.8f,1,{},w,1);
      reference.push(x);
      if(i>1000) for(int p=0;p<8;p++) assert(peak(reference.phase(p))<=.800001f);
    }
  }
  double baseline=0;
  for(int os:{1,2,4,8}){
    Engine e;e.prepare(48000,0,os,false);
    Maximize::Weights w{};w[Maximize::hardClip]=1;
    double re=0,im=0;
    for(int i=0;i<25000;i++){
      Stereo x{float(.9*std::sin(2*3.141592653589793*11000*i/48000.)),0},dry;
      e.process(x,dry,false,6,.8f,1,{},w,1);
      if(i>=1000){
        const double a=2*3.141592653589793*15000*i/48000.;
        re+=x.l*std::cos(a);im+=x.l*std::sin(a);
      }
    }
    const double alias=20*std::log10(2*std::hypot(re,im)/24000);
    if(os==1) baseline=alias;else assert(alias<baseline-10);
    std::cout<<os<<"x alias "<<alias<<" dBFS\n";
  }
  std::cout<<"Anticipation, estimated peak stress and alias reduction PASS\n";
}
