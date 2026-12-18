#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace radiancefx::maximizedisplay
{
// Measured peak levels and strongest gain reduction relative to driven input.
// Producer publishes one input/output peak pair and minimum gain ratio per 5 ms of audio.
// The message thread owns the displayed 1.28 s history.
constexpr std::size_t historySize = 256;
constexpr double bucketSeconds = 0.005;
struct Frame
{
    std::array<float, historySize> input {}, output {}, gainRatio {};
    std::size_t count = 0;
    double secondsPerBucket = bucketSeconds;
};
class Capture
{
public:
    static constexpr std::size_t queueSize = 512;

    bool beginBlock(bool visible, double sr, bool stereo) noexcept
    {
        if (!visible)
        {
            clearPartial();
            if (wasVisible) advanceSession();
            wasVisible = false;
            return false;
        }
        if (!wasVisible || sr != producerRate || stereo != producerStereo)
        {
            clearPartial();
            producerRate = sr; producerStereo = stereo;
            bucketSamples = std::max(1, static_cast<int>(std::round(sr * bucketSeconds)));
            advanceSession();
        }
        wasVisible = true;
        if (position == 0 && full()) { markGap(); return false; }
        gap = false;
        return true;
    }

    bool push(float inputL, float inputR, float outputL, float outputR, float reductionRatio) noexcept
    {
        float in = std::abs(inputL), out = std::abs(outputL);
        if (producerStereo)
        {
            in = std::max(in, std::abs(inputR));
            out = std::max(out, std::abs(outputR));
        }
        inputPeak = std::max(inputPeak, in);
        outputPeak = std::max(outputPeak, out);
        minimumRatio = std::min(minimumRatio, std::clamp(reductionRatio, 0.0f, 1.0f));
        if (++position < bucketSamples) return true;
        auto& bucket = queue[static_cast<std::size_t>(writeIndex) % queueSize];
        bucket = { inputPeak, outputPeak, minimumRatio, static_cast<double>(bucketSamples) / producerRate, session };
        clearPartial();
        ++writeIndex;
        publishedWrite.store(writeIndex, std::memory_order_release);
        if (full()) { markGap(); return false; }
        return true;
    }

    bool read(Frame& destination) noexcept
    {
        const auto expected = visibleSession.load(std::memory_order_acquire);
        if (readerSession != expected)
        {
            readerSession = expected;
            historyPosition = historyCount = 0;
        }
        const auto end = publishedWrite.load(std::memory_order_acquire);
        bool changed = false;
        while (readIndex != end)
        {
            const auto& bucket = queue[static_cast<std::size_t>(readIndex) % queueSize];
            if (bucket.session == expected)
            {
                history.input[historyPosition] = bucket.input;
                history.output[historyPosition] = bucket.output;
                history.gainRatio[historyPosition] = bucket.gainRatio;
                history.secondsPerBucket = bucket.seconds;
                historyPosition = (historyPosition + 1) % historySize;
                historyCount = std::min(historyCount + 1, historySize);
                changed = true;
            }
            ++readIndex;
        }
        publishedRead.store(readIndex, std::memory_order_release);
        if (!changed || visibleSession.load(std::memory_order_acquire) != expected)
            return false;

        destination.count = historyCount;
        destination.secondsPerBucket = history.secondsPerBucket;
        const auto first = (historyPosition + historySize - historyCount) % historySize;
        for (std::size_t i = 0; i < historyCount; ++i)
        {
            const auto index = (first + i) % historySize;
            destination.input[i] = history.input[index];
            destination.output[i] = history.output[index];
            destination.gainRatio[i] = history.gainRatio[index];
        }
        return true;
    }
private:
    struct Bucket
    {
        float input = 0, output = 0, gainRatio = 1.0f;
        double seconds = bucketSeconds;
        std::uint32_t session = 0;
    };
    bool full() const noexcept
    {
        return writeIndex - publishedRead.load(std::memory_order_acquire)
            >= static_cast<std::uint32_t>(queueSize);
    }
    void clearPartial() noexcept { position = 0; inputPeak = outputPeak = 0.0f; minimumRatio = 1.0f; }
    void advanceSession() noexcept
    {
        ++session;
        visibleSession.store(session, std::memory_order_release);
    }
    void markGap() noexcept
    {
        if (!gap) { advanceSession(); gap = true; }
    }
    std::array<Bucket, queueSize> queue {};
    std::atomic<std::uint32_t> publishedWrite { 0 }, publishedRead { 0 }, visibleSession { 0 };
    std::uint32_t writeIndex = 0, session = 0;
    int position = 0, bucketSamples = 240;
    double producerRate = 48000.0;
    float inputPeak = 0.0f, outputPeak = 0.0f, minimumRatio = 1.0f;
    bool producerStereo = false, wasVisible = false, gap = false;
    Frame history;
    std::uint32_t readIndex = 0, readerSession = 0;
    std::size_t historyPosition = 0, historyCount = 0;
};
}
