#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>

namespace radiancefx::excitedisplay
{
constexpr std::size_t size = 1024;
constexpr std::size_t bins = size / 2 + 1;
constexpr std::size_t bassCapacity = 32768;
constexpr std::size_t warmthCapacity = 16384;
constexpr std::size_t presenceCapacity = 8192;
constexpr std::size_t spectralCapacity = bassCapacity;
constexpr float pi = 3.14159265358979323846f;
// Approximately constant bass frequency resolution at common host rates.
inline std::size_t bassWindowLength(double sr) noexcept
{ return sr <= 48000.0 ? 8192u : sr <= 96000.0 ? 16384u : bassCapacity; }
inline std::size_t warmthWindowLength(double sr) noexcept
{ return sr <= 48000.0 ? 4096u : sr <= 96000.0 ? 8192u : warmthCapacity; }
inline std::size_t presenceWindowLength(double sr) noexcept
{ return sr <= 48000.0 ? 2048u : sr <= 96000.0 ? 4096u : presenceCapacity; }
inline std::size_t spectralWindowLength(double sr) noexcept { return bassWindowLength(sr); }

template<std::size_t Capacity> using WindowT = std::array<float, Capacity>;
template<std::size_t Capacity> using SpectrumT = std::array<float, Capacity / 2 + 1>;
template<std::size_t Capacity>
struct FrameT
{
    std::array<WindowT<Capacity>, 2> input {}, added {};
    double sampleRate = 44100.0;
    bool stereo = false;
    std::size_t length = Capacity;
};

// SPSC mailbox. The producer owns the frame until its release-store; the
// editor copies only the valid window before releasing it back. No locks,
// allocations or sample-level atomics on the audio thread.
template<std::size_t Capacity>
class CaptureT
{
public:
    bool beginBlock(bool visible, double sr, bool stereo, std::size_t windowLength = Capacity) noexcept
    {
        if (!visible)
        {
            if (wasVisible) { ++session; visibleSession.store(session, std::memory_order_release); }
            wasVisible = false;
            position = 0;
            return false;
        }
        if (!wasVisible)
        {
            ++session;
            visibleSession.store(session, std::memory_order_release);
            wasVisible = true;
        }
        if (ready.load(std::memory_order_acquire)) return false;
        if (position == 0 || frame.sampleRate != sr || frame.stereo != stereo || frame.length != windowLength)
        {
            position = 0;
            frame.sampleRate = sr;
            frame.stereo = stereo;
            frame.length = windowLength;
        }
        return true;
    }
    bool push(float l, float r, float addedL, float addedR) noexcept
    {
        frame.input[0][position] = l;
        frame.added[0][position] = addedL;
        if (frame.stereo)
        {
            frame.input[1][position] = r;
            frame.added[1][position] = addedR;
        }
        if (++position != frame.length) return true;
        position = 0;
        frameSession = session;
        ready.store(true, std::memory_order_release);
        return false;
    }
    bool read(FrameT<Capacity>& destination) noexcept
    {
        if (!ready.load(std::memory_order_acquire)) return false;
        if (frameSession != visibleSession.load(std::memory_order_acquire))
        {
            ready.store(false, std::memory_order_release);
            return false;
        }
        destination.sampleRate = frame.sampleRate;
        destination.stereo = frame.stereo;
        destination.length = frame.length;
        for (std::size_t c = 0; c < (frame.stereo ? 2u : 1u); ++c)
        {
            std::copy_n(frame.input[c].begin(), frame.length, destination.input[c].begin());
            std::copy_n(frame.added[c].begin(), frame.length, destination.added[c].begin());
        }
        const bool current = frameSession == visibleSession.load(std::memory_order_acquire);
        ready.store(false, std::memory_order_release);
        return current;
    }
private:
    FrameT<Capacity> frame {};
    std::atomic<bool> ready { false };
    std::size_t position = 0;
    bool wasVisible = false;
    std::uint32_t session = 0, frameSession = 0;
    std::atomic<std::uint32_t> visibleSession { 0 };
};

// Continuous bass capture with overlapping analysis windows. The audio
// thread publishes small contiguous chunks into an SPSC queue, not entire
// FFT windows. The editor alone assembles overlapping history and runs FFTs.
// A whole long window is therefore not discarded after each analysis.
template<std::size_t Capacity>
class RollingCaptureT
{
public:
    static constexpr std::size_t chunkSize = 128;
    static constexpr std::size_t queueSize = 128;
    static constexpr std::size_t hopSize(std::size_t length) noexcept { return length / 8; }

    bool beginBlock(bool visible, double sr, bool stereo, std::size_t windowLength = Capacity) noexcept
    {
        if (!visible)
        {
            position = 0;
            if (wasVisible) advanceSession();
            wasVisible = false;
            return false;
        }
        if (!wasVisible || producerRate != sr || producerStereo != stereo || producerLength != windowLength)
        {
            position = 0;
            producerRate = sr;
            producerStereo = stereo;
            producerLength = windowLength;
            advanceSession();
        }
        wasVisible = true;
        // Never overwrite a chunk that the message thread still owns.
        if (position == 0 && full()) { markGap(); return false; }
        gap = false;
        return true;
    }
    bool push(float l, float r, float addedL, float addedR) noexcept
    {
        auto& chunk = queue[static_cast<std::size_t>(writeIndex) % queueSize];
        if (position == 0)
        {
            chunk.session = session;
            chunk.sampleRate = producerRate;
            chunk.stereo = producerStereo;
            chunk.length = producerLength;
        }
        chunk.input[0][position] = l;
        chunk.added[0][position] = addedL;
        if (producerStereo)
        {
            chunk.input[1][position] = r;
            chunk.added[1][position] = addedR;
        }
        if (++position != chunkSize) return true;
        position = 0;
        // The completed chunk transfers to the consumer with one release
        // store. No atomics or FFTs for individual captured samples.
        ++writeIndex;
        publishedWrite.store(writeIndex, std::memory_order_release);
        if (full()) { markGap(); return false; }
        return true;
    }
    bool read(FrameT<Capacity>& destination) noexcept
    {
        const auto expectedSession = visibleSession.load(std::memory_order_acquire);
        const auto end = publishedWrite.load(std::memory_order_acquire);
        while (readIndex != end)
        {
            const auto& chunk = queue[static_cast<std::size_t>(readIndex) % queueSize];
            if (chunk.session == expectedSession)
            {
                if (readerSession != chunk.session || history.length != chunk.length
                    || history.sampleRate != chunk.sampleRate || history.stereo != chunk.stereo)
                {
                    readerSession = chunk.session;
                    history.length = chunk.length;
                    history.sampleRate = chunk.sampleRate;
                    history.stereo = chunk.stereo;
                    historyPosition = historyCount = samplesSinceFrame = 0;
                }
                // Every supported window length is a multiple of chunkSize,
                // so this copy never wraps inside one chunk.
                for (std::size_t c = 0; c < (chunk.stereo ? 2u : 1u); ++c)
                {
                    std::copy_n(chunk.input[c].begin(), chunkSize, history.input[c].begin() + static_cast<std::ptrdiff_t>(historyPosition));
                    std::copy_n(chunk.added[c].begin(), chunkSize, history.added[c].begin() + static_cast<std::ptrdiff_t>(historyPosition));
                }
                historyPosition = (historyPosition + chunkSize) % history.length;
                historyCount = std::min(history.length, historyCount + chunkSize);
                samplesSinceFrame += chunkSize;
            }
            ++readIndex;
        }
        // Release consumed chunks only after copying their data.
        publishedRead.store(readIndex, std::memory_order_release);
        if (readerSession != expectedSession || expectedSession != visibleSession.load(std::memory_order_acquire)
            || historyCount < history.length || samplesSinceFrame < hopSize(history.length))
            return false;
        destination.sampleRate = history.sampleRate;
        destination.stereo = history.stereo;
        destination.length = history.length;
        const auto first = history.length - historyPosition;
        for (std::size_t c = 0; c < (history.stereo ? 2u : 1u); ++c)
        {
            const auto offset = static_cast<std::ptrdiff_t>(historyPosition);
            const auto tail = static_cast<std::ptrdiff_t>(first);
            std::copy_n(history.input[c].begin() + offset, first, destination.input[c].begin());
            std::copy_n(history.input[c].begin(), historyPosition, destination.input[c].begin() + tail);
            std::copy_n(history.added[c].begin() + offset, first, destination.added[c].begin());
            std::copy_n(history.added[c].begin(), historyPosition, destination.added[c].begin() + tail);
        }
        samplesSinceFrame = 0; // Analyse the latest complete window only.
        return true;
    }
private:
    struct Chunk
    {
        std::array<WindowT<chunkSize>, 2> input {}, added {};
        double sampleRate = 44100.0;
        std::size_t length = Capacity;
        std::uint32_t session = 0;
        bool stereo = false;
    };
    bool full() const noexcept
    {
        return writeIndex - publishedRead.load(std::memory_order_acquire)
            >= static_cast<std::uint32_t>(queueSize);
    }
    void advanceSession() noexcept
    {
        ++session;
        visibleSession.store(session, std::memory_order_release);
    }
    void markGap() noexcept
    {
        // If the editor stalls, drop data rather than block audio. The
        // next accepted chunk begins a fresh contiguous analysis history.
        if (!gap) { advanceSession(); gap = true; }
    }
    std::array<Chunk, queueSize> queue {};
    std::atomic<std::uint32_t> publishedWrite { 0 }, publishedRead { 0 }, visibleSession { 0 };
    // Producer-only state.
    std::uint32_t writeIndex = 0, session = 0;
    std::size_t position = 0, producerLength = Capacity;
    double producerRate = 44100.0;
    bool producerStereo = false, wasVisible = false, gap = false;
    // Message-thread-only analysis history.
    FrameT<Capacity> history;
    std::uint32_t readIndex = 0, readerSession = 0;
    std::size_t historyPosition = 0, historyCount = 0, samplesSinceFrame = 0;
};

// Fixed resources, no runtime allocation. Rebuild the FFT plan on the
// message thread only when the window length changes.
template<std::size_t Capacity>
class AnalyserT
{
public:
    void analyse(const FrameT<Capacity>& frame, SpectrumT<Capacity>& input, SpectrumT<Capacity>& added) noexcept
    {
        if (frame.length != length) prepare(frame.length);
        spectrum(frame.input, frame.stereo, input);
        spectrum(frame.added, frame.stereo, added);
    }
private:
    void prepare(std::size_t windowLength) noexcept
    {
        length = windowLength;
        windowSum = 0.0f;
        for (std::size_t i = 0; i < length; ++i)
        {
            window[i] = 0.5f - 0.5f * std::cos(2.0f * pi * static_cast<float>(i) / static_cast<float>(length - 1));
            windowSum += window[i];
            std::size_t reversed = 0, n = i;
            for (std::size_t bit = 1; bit < length; bit <<= 1)
            { reversed = (reversed << 1) | (n & 1u); n >>= 1; }
            reverse[i] = reversed;
        }
        for (std::size_t i = 0; i < length / 2; ++i)
            twiddles[i] = std::polar(1.0f, -2.0f * pi * static_cast<float>(i) / static_cast<float>(length));
    }
    void spectrum(const std::array<WindowT<Capacity>, 2>& samples, bool stereo, SpectrumT<Capacity>& output) noexcept
    {
        const std::size_t activeBins = length / 2 + 1;
        std::fill_n(output.begin(), activeBins, 0.0f);
        const int channels = stereo ? 2 : 1;
        for (int c = 0; c < channels; ++c)
        {
            for (std::size_t i = 0; i < length; ++i)
                fft[reverse[i]] = { samples[static_cast<std::size_t>(c)][i] * window[i], 0.0f };
            for (std::size_t span = 2; span <= length; span *= 2)
                for (std::size_t start = 0; start < length; start += span)
                    for (std::size_t j = 0; j < span / 2; ++j)
                    {
                        const auto u = fft[start + j];
                        const auto v = fft[start + j + span / 2] * twiddles[j * length / span];
                        fft[start + j] = u + v;
                        fft[start + j + span / 2] = u - v;
                    }
            for (std::size_t i = 0; i < activeBins; ++i)
            {
                const float scale = (i == 0 || i == length / 2 ? 1.0f : 2.0f) / windowSum;
                output[i] += std::norm(fft[i]) * scale * scale / static_cast<float>(channels);
            }
        }
        for (std::size_t i = 0; i < activeBins; ++i)
            output[i] = 10.0f * std::log10(std::max(1.0e-12f, output[i]));
        std::fill(output.begin() + static_cast<std::ptrdiff_t>(activeBins), output.end(), -120.0f);
    }
    std::size_t length = 0;
    WindowT<Capacity> window {};
    float windowSum = 0.0f;
    std::array<std::size_t, Capacity> reverse {};
    std::array<std::complex<float>, Capacity / 2> twiddles {};
    std::array<std::complex<float>, Capacity> fft {};
};

using Window = WindowT<size>;
using Spectrum = SpectrumT<size>;
using Frame = FrameT<size>;
using Capture = CaptureT<size>;
using Analyser = AnalyserT<size>;
using ExciteFrame = FrameT<bassCapacity>;
using ExciteCapture = RollingCaptureT<bassCapacity>;
using BassFrame = FrameT<bassCapacity>;
using BassCapture = RollingCaptureT<bassCapacity>;
using WarmthFrame = FrameT<warmthCapacity>;
using WarmthCapture = RollingCaptureT<warmthCapacity>;
using PresenceFrame = FrameT<presenceCapacity>;
using PresenceCapture = RollingCaptureT<presenceCapacity>;
using SpectralFrame = FrameT<spectralCapacity>;
using SpectralCapture = RollingCaptureT<spectralCapacity>;
using BassAnalyser = AnalyserT<bassCapacity>;
using BassSpectrum = SpectrumT<bassCapacity>;
}
