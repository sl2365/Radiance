#include "../source/RadianceMaximizeMeterLayout.h"
#include "../source/RadianceCaptionLayout.h"
#include <cassert>
#include <cstdio>
using namespace radiancefx::maximizemeterlayout;
static bool overlaps(Rect a, Rect b)
{
    return a.x<b.right() && b.x<a.right() && a.y<b.bottom() && b.y<a.bottom();
}
int main()
{
    const Widths metrics{30,35,23,78,47,33,42,53,53,{36,35,65}};
    for (int width : {160,170,180,190,215,234,260})
    {
        const auto l=make(width,154,metrics);
        const std::array<Rect,18> items{l.input,l.output,l.status,l.match,l.peakPlot,l.reductionPlot,
            l.gainLabel,l.gainValue,l.crestLabel,l.crestValue,l.peakLabel,l.peakValue,
            l.lufsLabel[0],l.lufsLabel[1],l.lufsLabel[2],l.lufsValue[0],l.lufsValue[1],l.lufsValue[2]};
        for (std::size_t i=0;i<items.size();++i)
        {
            const auto a=items[i];
            assert(a.x>=0 && a.y>=0 && a.w>0 && a.h>0 && a.right()<=width && a.bottom()<=154);
            for(std::size_t j=i+1;j<items.size();++j) assert(!overlaps(a,items[j]));
        }
        for(std::size_t i=0;i<3;++i) assert(l.lufsLabel[i].w>=metrics.lufs[i]);
        assert(l.peakValue.w>=metrics.peakValue && l.crestValue.w>=metrics.crestValue);
        assert(l.peakPlot.x==l.reductionPlot.x && l.peakPlot.right()==l.reductionPlot.right());
        assert(l.reset.contains(l.lufsValue[2].x,l.lufsValue[2].y));
        assert(!l.reset.contains(l.lufsValue[1].x,l.lufsValue[1].y));
        assert(l.match.right()==width-5);
    }
    using namespace radiancefx::captionLayout;
    constexpr int displayX = 220, standardWidth = 234;
    const auto standard = make(standardWidth, 154, metrics);
    assert(standard.match.right() <= standardWidth);
    assert(standard.peakPlot.right() <= standardWidth);
    assert(standard.lufsLabel[2].right() <= standardWidth);
    // Exercise natural font metric variations. Both rows use the exact
    // same seven centres, with the full caption space and 52 px rotaries.
    for (float scale : {0.85f,1.0f,1.1f})
    {
        const std::array<float,7> names{35,49,38,32,35,30,45};
        std::array<Extents,7> measured{};
        for(std::size_t i=0;i<7;++i) measured[i]=naturalExtents(names[i]*scale,7*scale,false);
        const auto grid=equidistantFromRight(803,52,measured,829);
        const int pitch=grid[1]-grid[0];
        for(std::size_t i=1;i<grid.size();++i)
        {
            assert(grid[i]-grid[i-1]==pitch && pitch>=52);
            assert(grid[i-1]+measured[i-1].right<=grid[i]-measured[i].left);
        }
        assert(grid.back()+std::max(26,measured.back().right)<=829);
        assert(grid[3]+std::max(26,measured[3].right)<684);
        // The outer display width no longer changes with the grid. At the
        // representative 52 px pitch, verify separation from the first knob.
        if (pitch == 52)
            assert(grid.front()-std::max(26,measured.front().left) >= displayX+standardWidth+6);
        std::printf("Uniform pitch %d px (representative scale %.2f); standard meter %d px.\n",
                    pitch,scale,standardWidth);
    }
}
