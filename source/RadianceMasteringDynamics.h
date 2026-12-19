#pragma once
#include "RadianceMaximize.h"
namespace radiancefx
{
class MasteringDynamics
{
public:
    void prepare(double sr) noexcept { linked.prepare(sr); left.prepare(sr); right.prepare(sr); independentActive=false; }
    void reset() noexcept { linked.reset(); left.reset(); right.reset(); independentActive=false; }
    float process(float& l,float& r,bool stereo,float drive,float ceiling,float blend,
                  const Maximize::Settings& settings,const Maximize::Weights& weights,float linkage) noexcept
    {
        if (!stereo || linkage >= 1.0f)
        {
            if (independentActive) { left.reset(); right.reset(); independentActive=false; }
            return linked.process(l,r,stereo,drive,ceiling,blend,settings,weights);
        }
        independentActive=true;
        float il=l,ir=r,unusedL=il,unusedR=ir;
        const float lg=linked.process(l,r,true,drive,ceiling,blend,settings,weights);
        const float gl=left.process(il,unusedL,false,drive,ceiling,blend,settings,weights);
        const float gr=right.process(ir,unusedR,false,drive,ceiling,blend,settings,weights);
        l=il+linkage*(l-il);r=ir+linkage*(r-ir);
        if (blend >= 1.0f)
        {
            l=std::clamp(l,-ceiling,ceiling);
            r=std::clamp(r,-ceiling,ceiling);
        }
        return std::min(gl+linkage*(lg-gl),gr+linkage*(lg-gr));
    }
private:
    Maximize linked,left,right;
    bool independentActive=false;
};
}
