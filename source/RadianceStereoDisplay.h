#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace radiancefx::stereodisplay
{
// One measured 40–50 ms vectorscope snapshot. Correlation uses every
// sample in the window, not just the plotted, decimated points.
constexpr std::size_t points = 512;
struct Frame
{
    std::array<float, points> inputMid {}, inputSide {}, outputMid {}, outputSide {};
    float inputCorrelation = 0.0f, outputCorrelation = 0.0f;
    bool inputSignal = false, outputSignal = false, stereo = false;
    std::uint32_t session = 0;
};
class Capture
{
public:
    bool beginBlock(bool visible, double sr, bool stereo) noexcept
    {
        if (!visible)
        {
            if (wasVisible) { advanceSession(); clear(); }
            wasVisible = false;
            return false;
        }
        if (!wasVisible || rate != sr || isStereo != stereo)
        {
            advanceSession();
            clear();
            rate = sr;
            isStereo = stereo;
            stride = std::max(1, static_cast<int>(std::round(sr / 12000.0)));
        }
        wasVisible = true;
        // The consumer owns the finished frame until it clears ready.
        if (ready.load(std::memory_order_acquire)) return false;
        return true;
    }
    bool push(float il, float ir, float ol, float oright) noexcept
    {
        if (!isStereo) { ir = il; oright = ol; }
        in.add(il, ir);
        out.add(ol, oright);
        if (++phase < stride) return true;
        phase = 0;
        frame.inputMid[position] = 0.5f * (il + ir);
        frame.inputSide[position] = 0.5f * (il - ir);
        frame.outputMid[position] = 0.5f * (ol + oright);
        frame.outputSide[position] = 0.5f * (ol - oright);
        if (++position < points) return true;
        frame.inputCorrelation = in.correlation();
        frame.outputCorrelation = out.correlation();
        frame.inputSignal = in.hasSignal();
        frame.outputSignal = out.hasSignal();
        frame.stereo = isStereo;
        frame.session = session;
        clear();
        ready.store(true, std::memory_order_release);
        return false;
    }
    bool read(Frame& destination) noexcept
    {
        if (!ready.load(std::memory_order_acquire)) return false;
        const bool valid = frame.session == visibleSession.load(std::memory_order_acquire);
        if (valid) destination = frame;
        ready.store(false, std::memory_order_release);
        return valid;
    }
private:
    struct Energy
    {
        double l = 0.0, r = 0.0, cross = 0.0;
        void add(float left, float right) noexcept
        {
            l += static_cast<double>(left) * left;
            r += static_cast<double>(right) * right;
            cross += static_cast<double>(left) * right;
        }
        bool hasSignal() const noexcept { return l > 1.0e-12 && r > 1.0e-12; }
        float correlation() const noexcept
        {
            return hasSignal() ? static_cast<float>(std::clamp(cross / std::sqrt(l * r), -1.0, 1.0)) : 0.0f;
        }
    };
    void clear() noexcept { position = 0; phase = 0; in = {}; out = {}; }
    void advanceSession() noexcept { visibleSession.store(++session, std::memory_order_release); }
    std::atomic<bool> ready { false };
    std::atomic<std::uint32_t> visibleSession { 0 };
    Frame frame {};
    std::size_t position = 0;
    std::uint32_t session = 0;
    int stride = 4, phase = 0;
    double rate = 48000.0;
    bool wasVisible = false, isStereo = false;
    Energy in, out;
};
}
