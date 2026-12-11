#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <algorithm>

// Single-writer (audio thread) / single-reader (UI) visual buffer.
// Tearing between reader and writer is harmless: it only affects pixels.
struct ScopeBuffer
{
    static constexpr int chunkSize = 64;
    static constexpr int numChunks = 8192;     // ≈ 10 s at 48 kHz

    struct Hit
    {
        int64_t sample = 0;     // output-timeline sample index
        float   velocity = 0;   // 0..1 after leveling
        float   peak = 0;       // linear peak of the hit (input gained)
        float   colour = 0.5f;  // FOCUS colour
        int     holdSamples = 0;
        int8_t  status = 0;     // 0 accepted, 1 rejected by FOCUS, 2 rejected by LINK
        int8_t  slot = -1;      // first slot played
    };

    std::array<float, numChunks> mins {}, maxs {};
    std::atomic<int64_t> chunksWritten { 0 };

    std::array<Hit, 512> hits {};
    std::atomic<int64_t> hitsWritten { 0 };

    std::atomic<float> sampleRate { 48000.0f };
    std::atomic<float> thresholdLin { 0.05f };

    void push (float x) noexcept
    {
        curMin = std::min (curMin, x);
        curMax = std::max (curMax, x);
        if (++curCount == chunkSize)
        {
            const auto w = chunksWritten.load (std::memory_order_relaxed);
            mins[(size_t) (w % numChunks)] = curMin;
            maxs[(size_t) (w % numChunks)] = curMax;
            chunksWritten.store (w + 1, std::memory_order_release);
            curMin = 1.0f; curMax = -1.0f; curCount = 0;
        }
        ++samplesWritten;
    }

    void pushHit (Hit h) noexcept
    {
        const auto w = hitsWritten.load (std::memory_order_relaxed);
        hits[(size_t) (w % (int64_t) hits.size())] = h;
        hitsWritten.store (w + 1, std::memory_order_release);
    }

    int64_t getSamplesWritten() const noexcept { return samplesWritten; }

private:
    float curMin = 1.0f, curMax = -1.0f;
    int curCount = 0;
    int64_t samplesWritten = 0;
};
