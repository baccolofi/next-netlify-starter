#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <memory>
#include "../Params.h"

struct SampleData
{
    juce::AudioBuffer<float> audio;     // 1 or 2 channels
    double sampleRate = 44100.0;
    juce::File file;
    int   trimStart = 0;                // first sample after leading silence
    float peak = 0.0f;
    bool  missing = false;
};

struct Cell
{
    std::shared_ptr<const SampleData> sample;
    bool disabled = false;

    bool isPlayable() const noexcept { return sample != nullptr && ! sample->missing && ! disabled; }
};

// Immutable snapshot of one slot's matrix. Edits create a new snapshot.
struct SlotContent
{
    std::array<Cell, kCells> cells;     // index = col * kMaxRR + row
    bool tagged = false;                // layout came from filename tags

    static int index (int col, int row) noexcept { return col * kMaxRR + row; }
    const Cell& at (int col, int row) const noexcept { return cells[(size_t) index (col, row)]; }
    Cell& at (int col, int row) noexcept { return cells[(size_t) index (col, row)]; }

    bool columnHasPlayable (int col) const noexcept
    {
        for (int r = 0; r < kMaxRR; ++r)
            if (at (col, r).isPlayable()) return true;
        return false;
    }

    bool isEmpty() const noexcept
    {
        for (auto& c : cells) if (c.sample != nullptr) return false;
        return true;
    }

    int numMissing() const noexcept
    {
        int n = 0;
        for (auto& c : cells) if (c.sample != nullptr && c.sample->missing) ++n;
        return n;
    }
};

namespace SampleLibrary
{
    // Parses "..._v03_rr02..." style tags (also "vel3", "rr 2"). Values are 1-based.
    bool parseTags (const juce::String& fileName, int& vel, int& rr);

    std::shared_ptr<const SampleData> loadFile (juce::AudioFormatManager&, const juce::File&);
    std::shared_ptr<const SampleData> makeMissing (const juce::File&);

    // Builds a matrix from loose files. mapMode: 0 = velocity priority, 1 = round-robin priority.
    // Fully tagged sets use their tags; otherwise files are sorted by loudness.
    std::shared_ptr<SlotContent> buildFromFiles (juce::AudioFormatManager&, const juce::Array<juce::File>&, int mapMode);

    // Serialisation of a slot layout (file references only, never audio).
    std::unique_ptr<juce::XmlElement> toXml (const SlotContent&, int slotIndex);
    std::shared_ptr<SlotContent> fromXml (juce::AudioFormatManager&, const juce::XmlElement&);

    bool isSupportedAudioFile (const juce::File&);
}
