#include "../source/RadianceKnobTravel.h"
#include <cassert>
#include <cstdio>
int main()
{
    using namespace radiancefx::knobTravel;
    for (auto midpoint : { 8.01, 12., 22., 45., 54., 80., 99.99 })
    {
        const double k = curvature(8.,100.,midpoint);
        assert(std::abs(fromUnit(8.,100.,k,0.5)-midpoint)<1e-6);
        double last = 7.;
        for (int i=0;i<=400;++i)
        {
            const double t=i/400., v=fromUnit(8.,100.,k,t);
            assert(v>last && std::abs(toUnit(8.,100.,k,v)-t)<1e-9);
            last=v;
        }
    }
    for (auto mid : {22.,45.})
    {
        const double lo=mid==22.?8.:15., hi=mid==22.?100.:250.;
        const double k=curvature(lo,hi,mid);
        printf("Time %.0f..%.0f ms: first fine pixel %.4f ms; first normal pixel %.4f ms\n",
            lo,hi,fromUnit(lo,hi,k,1./400.)-lo,fromUnit(lo,hi,k,1./80.)-lo);
    }
}
