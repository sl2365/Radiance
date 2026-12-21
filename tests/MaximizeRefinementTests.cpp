#include "RadianceMaximizeRefinement.h"
#include <cassert>
#include <iostream>
using namespace radiancefx;
using namespace radiancefx::maximizerefine;
int main()
{
    constexpr double pi=3.141592653589793;
    for(double sr:{32000.,44100.,48000.,96000.,192000.})
    {
        Protection neutral,transient,bass,treble;
        neutral.prepare(sr);transient.prepare(sr);bass.prepare(sr);treble.prepare(sr);
        float transientMin=6,bassMean=0,trebleMean=0;
        int n=static_cast<int>(sr);
        for(int i=0;i<n;++i)
        {
            const float lo=0.3f*static_cast<float>(std::sin(2*pi*55*i/sr));
            const float hi=0.3f*static_cast<float>(std::sin(2*pi*1500*i/sr));
            assert(neutral.process({lo,hi},6,0,0)==6);
            // Alternating polarity tests linked detection without mono cancellation.
            const float b=bass.process({lo,-lo},6,0,1);
            const float t=treble.process({hi,-hi},6,0,1);
            assert(b>=1&&b<=6&&t>=1&&t<=6);
            if(i>n/2){bassMean+=b;trebleMean+=t;}
            const float burst=i>n/4&&i<n/4+sr*0.010?hi:0.001f*hi;
            const float d=transient.process({burst,-burst},6,1,0);
            assert(d>=1&&d<=6);
            if(i>n/4&&i<n/4+sr*.010)transientMin=std::min(transientMin,d);
        }
        bassMean/=static_cast<float>(n-n/2-1);trebleMean/=static_cast<float>(n-n/2-1);
        assert(bassMean<3.0f&&trebleMean>5.5f&&transientMin<3.7f);
        Monitor m;m.prepare(sr);
        for(int i=0;i<n*2;++i)
        {
            const float y=.5f*static_cast<float>(std::sin(2*pi*997*i/sr));
            m.push({y*.25f,y*.25f},{y,y},true);
            m.nextGain(true);
        }
        auto reading=m.values();
        assert(std::abs(reading.crest-3.0103f)<.06f);
        assert(std::abs(reading.truePeak+6.0206f)<.08f);
        assert(std::abs(reading.match-.25f)<.0001f);
        assert(std::abs(m.nextGain(true)-.25f)<.0001f);
        for(int i=0;i<n*3;++i)m.nextGain(false);
        assert(m.nextGain(false)>.999f);
        // A quieter output is never boosted by the audition path.
        for(int i=0;i<n;++i)m.push({.5f,.5f},{.1f,.1f},true);
        assert(m.values().match==1);
        std::cout<<sr<<" Hz: transient minimum drive "<<transientMin<<", bass/treble drive "<<bassMean<<"/"<<trebleMean<<", crest "<<reading.crest<<", true peak "<<reading.truePeak<<" dBTP PASS\n";
    }
}
