#include "RadianceIdleRender.h"
#include "RadianceMaximizeLive.h"
#include "SequencerTargetOwnership.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
using namespace radiancefx;

int main()
{
    quality::Path path; path.prepare(48000,0);
    assert(path.delay()==0);
    const float max=std::numeric_limits<float>::max();
    const float inf=std::numeric_limits<float>::infinity();
    const float nan=std::numeric_limits<float>::quiet_NaN();
    std::vector<float> samples{0,-0.0f,1,-1,64,-64,100,-100,max,-max,inf,-inf,nan,
        std::numeric_limits<float>::denorm_min(),-std::numeric_limits<float>::denorm_min()};
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-3,3);
    for(int n=0;n<10000;++n) samples.push_back(dist(rng));
    for(float mix:{0.f,.13f,.5f,1.f})
        for(float gain:{.25f,1.f,2.f,4.f})
            for(float bypass:{0.f,.45f,1.f})
            {
                auto actual=samples;
                idle::renderBlock(actual.data(),static_cast<int>(actual.size()),mix,gain,bypass);
                for(std::size_t n=0;n<samples.size();++n)
                {
                    quality::PathInput in;
                    in.wet=in.dry={samples[n],samples[n]};
                    in.final={1,1,mix,gain,bypass,0};
                    const float y=idle::sanitise(path.process(in).render().l);
                    assert(std::memcmp(&y,&actual[n],sizeof(float))==0);
                }
            }
    using Layout=dca::targetOwnership::Layout<3,16,163>;
    Layout layout;
    std::uniform_int_distribution<int> choice(-1,164);
    for(int n=0;n<1000;++n)
    {
        for(auto& bank:layout.choices) for(auto& slot:bank) slot=choice(rng);
        const auto owners=layout.owners();
        for(int target=1;target<=163;++target)
        {
            int old=-1;
            for(int bank=0;bank<3&&old<0;++bank)
                for(int slot:layout.choices[bank]) if(slot==target) {old=bank;break;}
            assert(owners[target].bank==old);
        }
    }
    std::cout<<"Idle render: exact comparison passed; ownership snapshot matches legacy scan.\n";
}
