// Offline tests for Pulso: synthetic drum signals -> detector / full processor.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr double SR = 48000.0;
int failures = 0;

void check (bool ok, const String& what)
{
    std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << what << std::endl;
    if (! ok) ++failures;
}

struct Synth
{
    Random rng { 1234 };

    void addSnare (std::vector<float>& b, int at, float amp)
    {
        for (int i = 0; i < (int) (0.25 * SR) && at + i < (int) b.size(); ++i)
        {
            const double t = i / SR;
            b[(size_t) (at + i)] += amp * (float) (0.6 * std::exp (-t / 0.05) * (rng.nextFloat() * 2 - 1)
                                                + 0.5 * std::exp (-t / 0.04) * std::sin (2 * MathConstants<double>::pi * 190 * t));
        }
    }

    void addKick (std::vector<float>& b, int at, float amp)
    {
        double ph = 0;
        for (int i = 0; i < (int) (0.4 * SR) && at + i < (int) b.size(); ++i)
        {
            const double t = i / SR;
            const double f = 50 + 70 * std::exp (-t / 0.03);
            ph += 2 * MathConstants<double>::pi * f / SR;
            b[(size_t) (at + i)] += amp * (float) (std::exp (-t / 0.12) * std::sin (ph));
        }
    }

    void addHat (std::vector<float>& b, int at, float amp)
    {
        float prev = 0;
        for (int i = 0; i < (int) (0.08 * SR) && at + i < (int) b.size(); ++i)
        {
            const double t = i / SR;
            const float n = rng.nextFloat() * 2 - 1;
            b[(size_t) (at + i)] += amp * (float) std::exp (-t / 0.02) * (n - prev) * 0.7f;   // crude high-pass
            prev = n;
        }
    }

    void addTom (std::vector<float>& b, int at, float amp)
    {
        for (int i = 0; i < (int) (1.0 * SR) && at + i < (int) b.size(); ++i)
        {
            const double t = i / SR;
            b[(size_t) (at + i)] += amp * (float) (std::exp (-t / 0.4) * std::sin (2 * MathConstants<double>::pi * 110 * t)
                                                 + 0.3 * std::exp (-t / 0.005) * (rng.nextFloat() * 2 - 1));
        }
    }
};

struct FakePlayHead : public AudioPlayHead
{
    int64 pos = 0;
    bool playing = true;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setTimeInSamples (pos);
        p.setIsPlaying (playing);
        return p;
    }
};

void setParam (PulsoProcessor& p, const String& id, float value)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

struct RunResult
{
    std::vector<float> out;
    std::vector<int64> noteOns;
    std::vector<int> velocities;
};

RunResult runProcessor (PulsoProcessor& p, const std::vector<float>& in, FakePlayHead* ph = nullptr, int block = 512)
{
    RunResult r;
    r.out.resize (in.size());
    AudioBuffer<float> buf (2, block);
    MidiBuffer midi;
    for (size_t start = 0; start < in.size(); start += (size_t) block)
    {
        const int n = (int) jmin<size_t> ((size_t) block, in.size() - start);
        buf.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
            buf.setSample (0, i, in[start + (size_t) i]), buf.setSample (1, i, in[start + (size_t) i]);
        if (ph != nullptr) ph->pos = (int64) start;
        midi.clear();
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i) r.out[start + (size_t) i] = buf.getSample (0, i);
        for (const auto m : midi)
            if (m.getMessage().isNoteOn())
            {
                r.noteOns.push_back ((int64) start + m.samplePosition);
                r.velocities.push_back (m.getMessage().getVelocity());
            }
    }
    return r;
}

std::vector<int64> detectAll (const std::vector<float>& sig, float sens, float holdMs, int window)
{
    Detector d;
    d.prepare (SR);
    d.setParameters (sensitivityToDb (sens), holdMs, 24.0f, 20000.0f, window);
    std::vector<int64> onsets;
    DetectedHit h;
    for (size_t i = 0; i < sig.size(); ++i)
        if (d.process (sig[i], (int64) i, h)) onsets.push_back (h.onset);
    return onsets;
}

bool matchOnsets (const std::vector<int64>& got, const std::vector<int>& expected, int tol)
{
    if (got.size() != expected.size()) return false;
    for (size_t i = 0; i < got.size(); ++i)
        if (std::abs (got[i] - expected[i]) > tol) return false;
    return true;
}

File writeSample (const File& dir, const String& name, float amp, float freq)
{
    const File f = dir.getChildFile (name);
    f.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os (f.createOutputStream().release());
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), SR, 1, 24, {}, 0));
    if (w == nullptr) return {};
    os.release();
    AudioBuffer<float> b (1, (int) (0.2 * SR));
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / SR;
        // 2 ms of leading silence to exercise TRIM
        b.setSample (0, i, t < 0.002 ? 0.0f : amp * (float) (std::exp (-(t - 0.002) / 0.03) * std::sin (2 * MathConstants<double>::pi * freq * (t - 0.002))));
    }
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}
} // namespace

// Renders the editor with a short groove already played through it.
int snapshot (const File& out)
{
    Synth syn;
    const File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("pulso_snapshot_samples");
    dir.createDirectory();
    Array<File> snare, kick;
    for (int v = 1; v <= 8; ++v)
        for (int rr = 1; rr <= 4; ++rr)
            snare.add (writeSample (dir, "Snare_v" + String (v).paddedLeft ('0', 2) + "_rr" + String (rr).paddedLeft ('0', 2) + ".wav", 0.1f * (float) v, 250.0f + 30.0f * (float) rr));
    for (int i = 0; i < 5; ++i)
        kick.add (writeSample (dir, "room_" + String (i) + ".wav", 0.15f * (float) (i + 1), 80.0f));

    PulsoProcessor p;
    p.prepareToPlay (SR, 512);
    p.loadFilesSync (0, snare);
    p.loadFilesSync (1, kick);
    p.setInstanceName ("SNARE TOP");
    setParam (p, pid::mode, 1.0f);
    setParam (p, pid::mix, 85.0f);
    setParam (p, pid::threshold, 32.0f);
    setParam (p, pid::hpf, 58.0f);
    setParam (p, pid::focusOn, 0.0f);
    setParam (p, pid::focusPos, 0.68f);
    setParam (p, pid::focusWidth, 0.35f);
    setParam (p, pid::leveling, 20.0f);
    setParam (p, pid::slot (0, "velSharp"), 6.0f);
    setParam (p, pid::slot (0, "velMid"), 0.4f);
    setParam (p, pid::slot (0, "rangeLo"), 2.0f);
    p.setColumnMask (0, 0x0FFF & ~(1 << 6));

    std::vector<float> sig ((size_t) (3.2 * SR), 0.0f);
    for (int k = 0; k < 12; ++k)
    {
        const int at = (int) ((0.1 + 0.25 * k) * SR);
        if (k % 4 == 1 || k % 4 == 3) syn.addSnare (sig, at, k == 7 ? 0.4f : 0.85f);
        if (k % 2 == 0) syn.addKick (sig, at, 0.05f);                       // kick bleed
        syn.addHat (sig, at + (int) (0.125 * SR), 0.035f);                  // hat bleed
        if (k == 4) syn.addSnare (sig, at + (int) (0.06 * SR), 0.15f);      // ghost note
    }
    runProcessor (p, sig);

    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (PulsoEditor::baseW, PulsoEditor::baseH);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    FileOutputStream os (out);
    PNGImageFormat png;
    const bool ok = png.writeImageToStream (img, os);
    ed.reset();
    dir.deleteRecursively();
    std::cout << (ok ? "snapshot written: " : "snapshot FAILED: ") << out.getFullPathName() << std::endl;
    return ok ? 0 : 1;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc > 2 && String (argv[1]) == "--snapshot")
        return snapshot (File (String (argv[2])));

    Synth syn;

    //==========================================================================
    std::cout << "\n== 1. Detector: accents, ghost notes and a fast roll ==" << std::endl;
    {
        std::vector<float> sig ((size_t) (4.0 * SR), 0.0f);
        std::vector<int> expected;
        const float amps[] = { 0.9f, 0.45f, 0.05f, 0.7f, 0.04f, 1.0f };
        for (int k = 0; k < 6; ++k) { const int at = (int) ((0.2 + 0.4 * k) * SR); syn.addSnare (sig, at, amps[k]); expected.push_back (at); }
        for (int k = 0; k < 8; ++k) { const int at = (int) ((2.8 + 0.07 * k) * SR); syn.addSnare (sig, at, 0.6f); expected.push_back (at); }

        for (int mode = 0; mode < 2; ++mode)
        {
            auto got = detectAll (sig, 60.0f, 15.0f, PulsoProcessor::windowForMode (mode, SR));
            check (matchOnsets (got, expected, 48),
                   String (mode == 0 ? "LIVE" : "STUDIO") + ": " + String ((int) got.size()) + "/" + String ((int) expected.size())
                   + " hits, all within 1 ms (incl. -26 dB ghost notes and 70 ms roll)");
        }

        auto strict = detectAll (sig, 25.0f, 15.0f, 480);
        check (strict.size() == expected.size() - 2, "lower THRESHOLD sensitivity drops the two ghost notes (" + String ((int) strict.size()) + " hits)");

        auto longHold = detectAll (sig, 60.0f, 120.0f, 480);
        check (longHold.size() < expected.size(), "a HOLD longer than the roll spacing removes roll notes (" + String ((int) longHold.size()) + " hits)");
    }

    //==========================================================================
    std::cout << "\n== 2. Detector: ringing tom does not re-trigger ==" << std::endl;
    {
        std::vector<float> sig ((size_t) (4.0 * SR), 0.0f);
        std::vector<int> expected;
        for (int k = 0; k < 5; ++k) { const int at = (int) ((0.1 + 0.75 * k) * SR); syn.addTom (sig, at, 0.8f); expected.push_back (at); }
        auto got = detectAll (sig, 75.0f, 15.0f, 480);
        check (matchOnsets (got, expected, 48), "5 tom hits -> " + String ((int) got.size()) + " triggers with the shortest HOLD");
    }

    //==========================================================================
    std::cout << "\n== 3. FOCUS colour separates kick / snare / hat ==" << std::endl;
    {
        auto colourOf = [&] (int type)
        {
            std::vector<float> sig ((size_t) (0.5 * SR), 0.0f);
            if (type == 0) syn.addKick (sig, 1000, 0.8f);
            if (type == 1) syn.addSnare (sig, 1000, 0.8f);
            if (type == 2) syn.addHat (sig, 1000, 0.8f);
            Detector d; d.prepare (SR); d.setParameters (-50.0f, 15.0f, 24.0f, 20000.0f, 480);
            DetectedHit h;
            for (size_t i = 0; i < sig.size(); ++i)
                if (d.process (sig[i], (int64) i, h)) return h.colour;
            return -1.0f;
        };
        const float ck = colourOf (0), cs = colourOf (1), ch = colourOf (2);
        std::cout << "     colours: kick " << ck << "  snare " << cs << "  hat " << ch << std::endl;
        check (ck < cs && cs < ch && ck < 0.3f && ch > 0.7f, "kick is dark, hat is bright, snare in between");
    }

    //==========================================================================
    std::cout << "\n== 4. Full processor: tagged samples, phase-aligned replacement, MIDI OUT ==" << std::endl;
    const File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("pulso_test_samples");
    dir.createDirectory();
    Array<File> files;
    for (int v = 1; v <= 3; ++v)
        for (int rr = 1; rr <= 2; ++rr)
            files.add (writeSample (dir, "Snare_v0" + String (v) + "_rr0" + String (rr) + ".wav", 0.25f * (float) v, 300.0f + 40.0f * (float) rr));
    {
        PulsoProcessor p;
        p.prepareToPlay (SR, 512);
        p.loadFilesSync (0, files);
        auto c = p.getSlotContent (0);
        check (c != nullptr && c->tagged && c->at (2, 1).isPlayable() && c->at (0, 0).isPlayable() && ! c->at (3, 0).isPlayable(),
               "6 files tagged _v0X_rr0Y placed in a 3x2 matrix");
        check (c != nullptr && c->at (0, 0).sample->trimStart > 80 && c->at (0, 0).sample->trimStart < 100,
               "TRIM finds the 2 ms of leading silence (" + String (c != nullptr ? c->at (0, 0).sample->trimStart : -1) + " samples)");

        setParam (p, pid::mode, 0.0f);      // LIVE
        setParam (p, pid::mix, 100.0f);
        setParam (p, pid::midiOut, 1.0f);
        setParam (p, pid::threshold, 60.0f);

        std::vector<float> sig ((size_t) (3.0 * SR), 0.0f);
        std::vector<int> hits;
        const float amps[] = { 0.9f, 0.08f, 0.5f, 0.9f, 0.2f };
        for (int k = 0; k < 5; ++k) { const int at = (int) ((0.25 + 0.5 * k) * SR); syn.addSnare (sig, at, amps[k]); hits.push_back (at); }

        auto r = runProcessor (p, sig);
        const int lat = p.getLatencySamples();
        check (lat == PulsoProcessor::latencyForMode (0, SR), "LIVE latency reported to host: " + String (lat) + " samples ("
               + String (1000.0 * lat / SR, 2) + " ms)");
        check (r.noteOns.size() == hits.size(), "MIDI OUT: " + String ((int) r.noteOns.size()) + " notes for 5 hits");

        // replacement starts where the dry hit starts on the (latency-compensated) output timeline
        bool aligned = true;
        for (auto h : hits)
        {
            const int64 expect = h + lat + 96;     // +2 ms leading silence (trimmed to ~16 samples before)
            int64 first = -1;
            for (int64 i = h + lat - 200; i < h + lat + 400; ++i)
                if (std::abs (r.out[(size_t) i]) > 1.0e-3f) { first = i; break; }
            if (first < 0 || std::abs (first - (h + lat)) > 48) aligned = false;
            ignoreUnused (expect);
        }
        check (aligned, "wet sample starts within 1 ms of the original hit (latency compensated, TRIM on)");

        bool velOrder = r.velocities.size() == 5 && r.velocities[1] < r.velocities[4] && r.velocities[4] < r.velocities[2] && r.velocities[2] < r.velocities[0];
        String vs; for (auto v : r.velocities) vs << v << " ";
        check (velOrder, "MIDI velocities follow the performance dynamics: " + vs);

        // silence between hits = full replacement (MIX 100%) kills the dry snare tail
        float between = 0.0f;
        for (int64 i = hits[0] + lat + (int64) (0.3 * SR); i < hits[1] + lat - 200; ++i) between = jmax (between, std::abs (r.out[(size_t) i]));
        check (between < 1.0e-3f, "MIX 100% outputs only the replacement (" + String (between, 6) + " peak between hits)");

        // state round trip
        setParam (p, pid::slot (0, "pitch"), 2.5f);
        p.setInstanceName ("snare top");
        MemoryBlock state;
        p.getStateInformation (state);
        PulsoProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        auto qc = q.getSlotContent (0);
        check (qc != nullptr && qc->at (2, 1).isPlayable() && qc->at (2, 1).sample->file == c->at (2, 1).sample->file
               && std::abs (q.apvts.getRawParameterValue (pid::slot (0, "pitch"))->load() - 2.5f) < 0.01f
               && q.getInstanceName() == "SNARE TOP",
               "state save/restore keeps matrix, parameters and NAME");

        // missing files keep their cell and can be located
        const File moved = dir.getChildFile ("moved");
        moved.createDirectory();
        files[0].moveFileTo (moved.getChildFile (files[0].getFileName()));
        PulsoProcessor m;
        m.setStateInformation (state.getData(), (int) state.getSize());
        const bool missingShown = m.getSlotContent (0) != nullptr && m.getSlotContent (0)->numMissing() == 1;
        m.relocateMissing (0, dir);
        check (missingShown && m.getSlotContent (0)->numMissing() == 0, "missing sample keeps its position and LOCATE finds it");
        moved.getChildFile (files[0].getFileName()).moveFileTo (files[0]);
    }

    //==========================================================================
    std::cout << "\n== 5. STUDIO + FOCUS: keep kicks, reject hats on the same mic ==" << std::endl;
    {
        std::vector<float> sig ((size_t) (3.0 * SR), 0.0f);
        int kicks = 0;
        for (int k = 0; k < 10; ++k)
        {
            const int at = (int) ((0.15 + 0.25 * k) * SR);
            if (k % 2 == 0) { syn.addKick (sig, at, 0.8f); ++kicks; }
            else syn.addHat (sig, at, 0.5f);
        }
        PulsoProcessor p;
        p.prepareToPlay (SR, 512);
        setParam (p, pid::mode, 1.0f);
        setParam (p, pid::midiOut, 1.0f);
        setParam (p, pid::threshold, 70.0f);
        auto all = runProcessor (p, sig);
        check (all.noteOns.size() == 10, "FOCUS off: " + String ((int) all.noteOns.size()) + " triggers (kicks + hats)");

        setParam (p, pid::focusOn, 1.0f);
        setParam (p, pid::focusPos, 0.15f);
        setParam (p, pid::focusWidth, 0.3f);
        auto focused = runProcessor (p, sig);
        check ((int) focused.noteOns.size() == kicks, "FOCUS on the dark range: " + String ((int) focused.noteOns.size()) + " triggers (only the " + String (kicks) + " kicks)");
        check (p.getLatencySamples() == PulsoProcessor::latencyForMode (1, SR), "STUDIO latency reported: " + String (1000.0 * p.getLatencySamples() / SR, 1) + " ms");

        setParam (p, pid::mode, 0.0f);
        auto live = runProcessor (p, sig);
        check (live.noteOns.size() == 10, "in LIVE, FOCUS is bypassed (" + String ((int) live.noteOns.size()) + " triggers)");
    }

    //==========================================================================
    std::cout << "\n== 6. LINK: kick instance uses the snare instance as bleed reference ==" << std::endl;
    {
        std::vector<float> kickMic ((size_t) (4.0 * SR), 0.0f), snareMic ((size_t) (4.0 * SR), 0.0f);
        int kicks = 0;
        for (int k = 0; k < 12; ++k)
        {
            const int at = (int) ((0.2 + 0.3 * k) * SR);
            if (k % 3 != 2) { syn.addKick (kickMic, at, 0.9f); syn.addKick (snareMic, at + 40, 0.06f); ++kicks; }
            else            { syn.addSnare (snareMic, at, 0.9f); syn.addSnare (kickMic, at + 40, 0.12f); }
        }

        auto run2 = [&] (bool link)
        {
            PulsoProcessor a, b;
            FakePlayHead ph;
            for (auto* p : { &a, &b })
            {
                p->prepareToPlay (SR, 512);
                p->setPlayHead (&ph);
                setParam (*p, pid::mode, 1.0f);
                setParam (*p, pid::midiOut, 1.0f);
                setParam (*p, pid::threshold, 80.0f);
            }
            a.setInstanceName ("KICK");
            b.setInstanceName ("SNARE");
            if (link) a.setLinkSources ({ "SNARE" });

            int notesA = 0;
            AudioBuffer<float> buf (2, 512);
            MidiBuffer midi;
            for (size_t start = 0; start < kickMic.size(); start += 512)
            {
                ph.pos = (int64) start;
                // alternate the processing order to make sure LINK copes with both
                const bool aFirst = (start / 512) % 2 == 0;
                for (int pass = 0; pass < 2; ++pass)
                {
                    const bool doA = (pass == 0) == aFirst;
                    auto& sig = doA ? kickMic : snareMic;
                    const int n = (int) jmin<size_t> (512, sig.size() - start);
                    buf.setSize (2, n, false, false, true);
                    for (int i = 0; i < n; ++i) buf.setSample (0, i, sig[start + (size_t) i]), buf.setSample (1, i, sig[start + (size_t) i]);
                    midi.clear();
                    (doA ? a : b).processBlock (buf, midi);
                    if (doA) for (const auto m : midi) if (m.getMessage().isNoteOn()) ++notesA;
                }
            }
            return notesA;
        };

        const int without = run2 (false);
        const int with = run2 (true);
        check (without == 12, "without LINK the kick mic triggers on snare bleed too: " + String (without) + " triggers");
        check (with == kicks, "with LINK -> SNARE: " + String (with) + " triggers (" + String (kicks) + " real kicks)");
    }

    dir.deleteRecursively();
    std::cout << "\n" << (failures == 0 ? "ALL TESTS PASSED" : String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
