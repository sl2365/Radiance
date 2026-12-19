#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

namespace radiancefx::maximizemeterlayout
{
struct Rect
{
    int x=0, y=0, w=0, h=0;
    int right() const noexcept { return x+w; }
    int bottom() const noexcept { return y+h; }
    bool contains(int px, int py) const noexcept
    { return px>=x && px<right() && py>=y && py<bottom(); }
};
struct Widths
{
    int input, output, status, gainLabel, gainValue,
        crestLabel, crestValue, peakLabel, peakValue;
    std::array<int,3> lufs;
};
struct Layout
{
    Rect input,output,status,match,peakPlot,reductionPlot,gainLabel,gainValue,
         crestLabel,crestValue,peakLabel,peakValue,reset;
    std::array<Rect,3> lufsLabel,lufsValue;
};
inline Layout make(int width, int height, const Widths& m) noexcept
{
    constexpr int inset=5, gap=4, matchWidth=54;
    const int right=width-inset, inner=right-inset;
    Layout r;
    r.match={right-matchWidth,2,matchWidth,15};
    r.status={r.match.x-gap-m.status,3,m.status,13};
    const bool twoHeaderRows=inset+m.input+gap+m.output+gap>r.status.x;
    const int legendY=twoHeaderRows?18:3;
    r.input={inset,legendY,m.input,13};
    r.output={inset+m.input+gap,legendY,m.output,13};

    const int lufsY=height-29;
    const int crestNeed=m.crestLabel+gap+m.crestValue;
    const int peakNeed=m.peakLabel+gap+m.peakValue;
    const bool stackStats=crestNeed+gap+peakNeed>inner;
    const int statsY=lufsY-(stackStats?27:15);
    if (!stackStats)
    {
        const int extra=inner-gap-crestNeed-peakNeed;
        const int first=crestNeed+extra/2;
        r.crestLabel={inset,statsY,m.crestLabel,12};
        r.crestValue={inset+first-m.crestValue,statsY,m.crestValue,12};
        r.peakLabel={inset+first+gap,statsY,m.peakLabel,12};
        r.peakValue={right-m.peakValue,statsY,m.peakValue,12};
    }
    else
    {
        const int half=(inner-gap)/2;
        r.crestLabel={inset,statsY,half,12};
        r.crestValue={inset,statsY+12,half,12};
        r.peakLabel={inset+half+gap,statsY,inner-half-gap,12};
        r.peakValue={inset+half+gap,statsY+12,inner-half-gap,12};
    }

    const int top=twoHeaderRows?35:20;
    const int graphRoom=std::max(16,statsY-6-top-16);
    const int peakHeight=graphRoom*10/17;
    const int plotX=30, plotWidth=std::max(1,right-2-plotX);
    r.peakPlot={plotX,top,plotWidth,peakHeight};
    const int gainY=r.peakPlot.bottom()+2;
    const int gainX=plotX+1+m.gainLabel+gap+m.gainValue<=right?plotX+1:inset;
    r.gainLabel={gainX,gainY,m.gainLabel,12};
    r.gainValue={right-m.gainValue,gainY,m.gainValue,12};
    r.reductionPlot={plotX,gainY+14,plotWidth,graphRoom-peakHeight};

    const int spare=std::max(0,inner-m.lufs[0]-m.lufs[1]-m.lufs[2]);
    int x=inset;
    for(int i=0;i<3;++i)
    {
        const int w=i==2?right-x:m.lufs[static_cast<std::size_t>(i)]+spare/3;
        r.lufsLabel[static_cast<std::size_t>(i)]={x,lufsY,w,11};
        r.lufsValue[static_cast<std::size_t>(i)]={x,lufsY+12,w,12};
        x+=w;
    }
    r.reset={r.lufsLabel[2].x,lufsY,r.lufsLabel[2].w,24};
    return r;
}
}
