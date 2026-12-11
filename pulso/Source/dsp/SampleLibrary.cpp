#include "SampleLibrary.h"
#include <regex>
#include <set>

using namespace juce;

namespace SampleLibrary
{

bool isSupportedAudioFile (const File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg");
}

bool parseTags (const String& fileName, int& vel, int& rr)
{
    const std::string s = fileName.toLowerCase().toStdString();
    static const std::regex velRe ("(?:^|[^a-z])(?:v|vel|velocity)[ _-]?(\\d{1,2})(?:[^0-9]|$)");
    static const std::regex rrRe  ("(?:^|[^a-z])(?:rr|robin|var)[ _-]?(\\d{1,2})(?:[^0-9]|$)");

    std::smatch mv, mr;
    if (std::regex_search (s, mv, velRe) && std::regex_search (s, mr, rrRe))
    {
        vel = std::stoi (mv[1].str());
        rr  = std::stoi (mr[1].str());
        return vel >= 1 && vel <= kMaxVel && rr >= 1 && rr <= kMaxRR;
    }
    return false;
}

std::shared_ptr<const SampleData> makeMissing (const File& f)
{
    auto d = std::make_shared<SampleData>();
    d->file = f;
    d->missing = true;
    return d;
}

std::shared_ptr<const SampleData> loadFile (AudioFormatManager& fm, const File& f)
{
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr)
        return makeMissing (f);

    auto d = std::make_shared<SampleData>();
    d->file = f;
    d->sampleRate = reader->sampleRate;

    const int numCh  = jlimit (1, 2, (int) reader->numChannels);
    const int length = (int) jmin<int64> (reader->lengthInSamples, (int64) (reader->sampleRate * 30.0)); // cap 30 s
    d->audio.setSize (numCh, jmax (1, length));
    d->audio.clear();
    reader->read (&d->audio, 0, length, 0, true, numCh > 1);

    float peak = 0.0f;
    for (int c = 0; c < numCh; ++c)
        peak = jmax (peak, d->audio.getMagnitude (c, 0, length));
    d->peak = peak;

    // leading-silence detection for TRIM (-50 dB relative to the peak)
    const float thr = peak * 0.00316f;
    int start = 0;
    for (; start < length; ++start)
    {
        bool above = false;
        for (int c = 0; c < numCh; ++c)
            if (std::abs (d->audio.getSample (c, start)) > thr) { above = true; break; }
        if (above) break;
    }
    d->trimStart = jmax (0, jmin (start, length - 1) - 16);
    return d;
}

std::shared_ptr<SlotContent> buildFromFiles (AudioFormatManager& fm, const Array<File>& files, int mapMode)
{
    auto content = std::make_shared<SlotContent>();

    Array<File> list;
    for (auto& f : files)
        if (isSupportedAudioFile (f)) list.addIfNotAlreadyThere (f);

    if (list.isEmpty())
        return content;

    // 1) fully tagged set?
    bool allTagged = true;
    std::set<int> used;
    std::vector<std::pair<int,int>> tags;
    for (auto& f : list)
    {
        int v = 0, r = 0;
        if (! parseTags (f.getFileNameWithoutExtension(), v, r) || ! used.insert (SlotContent::index (v - 1, r - 1)).second)
        {
            allTagged = false;
            break;
        }
        tags.emplace_back (v - 1, r - 1);
    }

    if (allTagged)
    {
        for (int i = 0; i < list.size(); ++i)
            content->at (tags[(size_t) i].first, tags[(size_t) i].second).sample = loadFile (fm, list[i]);
        content->tagged = true;
        return content;
    }

    // 2) automatic: sort by loudness, quiet -> loud columns
    std::vector<std::shared_ptr<const SampleData>> samples;
    for (auto& f : list)
    {
        auto s = loadFile (fm, f);
        if (! s->missing) samples.push_back (s);
        if ((int) samples.size() >= kCells) break;
    }

    std::stable_sort (samples.begin(), samples.end(), [] (auto& a, auto& b) { return a->peak < b->peak; });

    const int n = (int) samples.size();
    int cols, rows;
    if (mapMode == 0) { cols = jmin (kMaxVel, n); rows = jmin (kMaxRR, (n + cols - 1) / cols); }
    else              { rows = jmin (kMaxRR, n);  cols = jmin (kMaxVel, (n + rows - 1) / rows); }

    std::array<int, kMaxVel> fill {};
    for (int i = 0; i < n; ++i)
    {
        const int col = jmin (cols - 1, (int) ((int64) i * cols / n));
        if (fill[(size_t) col] < rows)
            content->at (col, fill[(size_t) col]++).sample = samples[(size_t) i];
    }
    return content;
}

std::unique_ptr<XmlElement> toXml (const SlotContent& c, int slotIndex)
{
    auto xml = std::make_unique<XmlElement> ("SLOT");
    xml->setAttribute ("index", slotIndex);
    xml->setAttribute ("tagged", c.tagged);
    for (int col = 0; col < kMaxVel; ++col)
        for (int row = 0; row < kMaxRR; ++row)
        {
            auto& cell = c.at (col, row);
            if (cell.sample == nullptr) continue;
            auto* e = xml->createNewChildElement ("CELL");
            e->setAttribute ("v", col);
            e->setAttribute ("r", row);
            e->setAttribute ("path", cell.sample->file.getFullPathName());
            e->setAttribute ("off", cell.disabled);
        }
    return xml;
}

std::shared_ptr<SlotContent> fromXml (AudioFormatManager& fm, const XmlElement& xml)
{
    auto content = std::make_shared<SlotContent>();
    content->tagged = xml.getBoolAttribute ("tagged");

    std::map<String, std::shared_ptr<const SampleData>> cache;   // same file in several cells
    for (auto* e : xml.getChildWithTagNameIterator ("CELL"))
    {
        const int col = e->getIntAttribute ("v"), row = e->getIntAttribute ("r");
        if (! isPositiveAndBelow (col, kMaxVel) || ! isPositiveAndBelow (row, kMaxRR)) continue;

        const String path = e->getStringAttribute ("path");
        auto& s = cache[path];
        if (s == nullptr)
        {
            const File f (path);
            s = f.existsAsFile() ? loadFile (fm, f) : makeMissing (f);
        }
        content->at (col, row).sample = s;
        content->at (col, row).disabled = e->getBoolAttribute ("off");
    }
    return content;
}

} // namespace SampleLibrary
