#pragma once
#include "RadianceHarmonicFilters.h"

namespace radiancefx::harmonic
{
// Duplicated ring buffers keep FIR dot products contiguous and allocate no
// memory. Oversampling is applied to the residual generator, not to dry audio.
template<std::size_t N> struct History
{
    std::array<float, N * 2> data{};
    std::size_t head=0;
    void push(float x) noexcept
    {
        head=head>0 ? head-1 : N-1;
        data[head]=data[head+N]=x;
    }
    const float* recent() const noexcept { return data.data()+head; }
};

template<int Factor, std::size_t N> class ResidualResampler
{
    struct Channel
    {
        History<(N+Factor-1)/Factor> up;
        History<N> down;
    };
    std::array<Channel,2> channels{};
public:
    void reset() noexcept { channels={}; }
    template<class Generate>
    float generated(float input,int channel,const std::array<float,N>& taps,Generate&& generate) noexcept
    {
        auto& s=channels[static_cast<std::size_t>(channel)];
        s.up.push(input);
        for(int phase=0;phase<Factor;++phase)
        {
            float x=0;
            for(std::size_t j=static_cast<std::size_t>(phase), k=0;j<N;j+=Factor,++k)
                x+=taps[j]*s.up.recent()[k];
            s.down.push(generate(x*Factor));
        }
        float y=0;
        for(std::size_t i=0;i<N;++i)y+=taps[i]*s.down.recent()[i];
        return y;
    }
};
}
