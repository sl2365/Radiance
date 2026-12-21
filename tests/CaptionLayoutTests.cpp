#include "../source/RadianceCaptionLayout.h"
#include <cassert>
#include <cmath>
#include <cstdio>
int main()
{
    using namespace radiancefx::captionLayout;
    for(float caption : {8.f,16.f,24.f,30.f,36.f,44.f,50.f,65.f})
    for(float marker : {4.f,6.f,8.f})
    for(bool right : {false,true})
    {
        const auto e=naturalExtents(caption,marker,right);
        const float centre=static_cast<float>(e.left);
        const float mc=markerCentre(centre,caption,marker,right);
        assert(mc-marker*.5f>=padding-.001f);
        assert(mc+marker*.5f<=e.left+e.right-padding+.001f);
        assert(centre-caption*.5f>=padding-.001f);
        assert(centre+caption*.5f<=e.left+e.right-padding+.001f);
        if(right) assert(mc-marker*.5f>=centre+caption*.5f+gap-.001f);
        else assert(mc+marker*.5f<=centre-caption*.5f-gap+.001f);
    }
    std::array<Extents,7> maxWidths{};
    const std::array<float,7> textWidths {54.f,49.f,25.f,37.f,38.f,31.f,48.f};
    for(std::size_t i=0;i<maxWidths.size();++i) maxWidths[i]=naturalExtents(textWidths[i],7.f,false,26);
    include(maxWidths[0],naturalExtents(37.f,7.f,false,26));
    include(maxWidths[2],naturalExtents(41.f,7.f,false,26));
    const std::array<int,7> nominal{491,543,595,647,699,751,803};
    const auto centres=packFromRight(nominal,maxWidths,829);
    for(std::size_t i=0;i<centres.size();++i)
    {
        assert(centres[i]<=nominal[i]);
        if(i) assert(centres[i-1]+maxWidths[i-1].right<=centres[i]-maxWidths[i].left);
    }
    assert(centres.back()+maxWidths.back().right<=829);
    assert(centres[3]+maxWidths[3].right<684);
    std::puts("Inline natural-width caption and collision tests passed.");
}
