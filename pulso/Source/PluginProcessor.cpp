#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

//==============================================================================
PulsoProcessor::PulsoProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    formatManager.registerBasicFormats();

    for (auto& m : colMask)         m.store (0x0FFF);
    for (auto& a : auditionRequest) a.store (-1);
    for (auto& c : lastCell)        c.store (-1);

    endpoint = LinkHub::get().registerEndpoint ({});
    instanceName = "PULSO " + String (endpoint->id);
    LinkHub::get().rename (endpoint, instanceName);

    apvts.state.addListener (this);
    startTimer (400);
}

PulsoProcessor::~PulsoProcessor()
{
    stopTimer();
    apvts.state.removeListener (this);
    loaderPool.removeAllJobs (true, 5000);
    LinkHub::get().unregisterEndpoint (endpoint);
}

bool PulsoProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

int PulsoProcessor::windowForMode (int mode, double rate)
{
    // LIVE: very short analysis window = the whole plug-in latency (~4.2 ms)
    // STUDIO: longer window for steadier level & colour measurement
    return (int) std::lround ((mode == 0 ? 0.0042 : 0.010) * rate);
}

int PulsoProcessor::latencyForMode (int mode, double rate)
{
    // STUDIO adds look-ahead so LINK can wait for the other instances.
    return mode == 0 ? windowForMode (0, rate) : (int) std::lround (0.060 * rate);
}

void PulsoProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    detector.prepare (sr);

    const int needed = latencyForMode (1, sr) + 16;
    const int size = nextPowerOfTwo (needed);
    delayBuf.setSize (2, size);
    delayBuf.clear();
    delayMask = size - 1;
    delayWrite = 0;

    currentMode = -1;   // forces latency update on the next block
    const int mode = (int) apvts.getRawParameterValue (pid::mode)->load();
    setLatencySamples (latencyForMode (mode, sr));

    pendCount = pendHead = 0;
    for (auto& v : voices) { v.active = false; v.sample.reset(); }
    for (auto& r : rrPos)  r.fill (-1);
    for (auto& r : rrLast) r.fill (-1);
    lastHitTime.fill (0);
    for (auto& n : noteOffs) n.active = false;
    scope.sampleRate.store ((float) sr);
}

//==============================================================================
PulsoProcessor::BlockParams PulsoProcessor::readParams() const
{
    auto get = [this] (const String& id) { return apvts.getRawParameterValue (id)->load(); };

    BlockParams p {};
    p.inGain     = Decibels::decibelsToGain (get (pid::input));
    p.outGain    = Decibels::decibelsToGain (get (pid::output));
    p.thrDb      = sensitivityToDb (get (pid::threshold));
    p.holdMs     = get (pid::hold);
    p.hpf        = get (pid::hpf);
    p.lpf        = get (pid::lpf);
    p.mix        = get (pid::mix) * 0.01f;
    p.leveling   = get (pid::leveling) * 0.01f;
    p.focusOn    = get (pid::focusOn) > 0.5f;
    p.focusPos   = get (pid::focusPos);
    p.focusWidth = get (pid::focusWidth);
    p.phase      = get (pid::phase) > 0.5f;
    p.linkOn     = get (pid::linkOn) > 0.5f;
    p.playback   = get (pid::playback) > 0.5f;
    p.trim       = get (pid::trim) > 0.5f;
    p.mode       = (int) get (pid::mode);
    p.rrMode     = (int) get (pid::rrMode);
    p.rrReset    = (int) get (pid::rrReset);
    p.artMode    = (int) get (pid::artMode);
    p.artSlot    = (int) get (pid::artSlot);
    p.artFull    = get (pid::artFull) > 0.5f;
    p.splits[0]  = get (pid::artSplit1);
    p.splits[1]  = get (pid::artSplit2);
    p.splits[2]  = get (pid::artSplit3);
    p.midiOut    = get (pid::midiOut) > 0.5f;
    p.midiMode   = (int) get (pid::midiMode);
    p.midiNote   = (int) get (pid::midiNote);
    p.midiChan   = (int) get (pid::midiChan);
    p.midiLenMs  = get (pid::midiLen);
    p.midiVelSrc = (int) get (pid::midiVelSrc);

    p.anySolo = false;
    for (int s = 0; s < kNumSlots; ++s)
    {
        auto& sp = p.slots[s];
        sp.gainDb   = get (pid::slot (s, "gain"));
        sp.pan      = get (pid::slot (s, "pan"));
        sp.pitch    = get (pid::slot (s, "pitch"));
        sp.mute     = get (pid::slot (s, "mute")) > 0.5f;
        sp.solo     = get (pid::slot (s, "solo")) > 0.5f;
        sp.velMid   = get (pid::slot (s, "velMid"));
        sp.velSharp = get (pid::slot (s, "velSharp"));
        sp.lo       = (int) get (pid::slot (s, "rangeLo"));
        sp.hi       = (int) get (pid::slot (s, "rangeHi"));
        sp.note     = (int) get (pid::slot (s, "note"));
        p.anySolo  |= sp.solo;
    }
    return p;
}

bool PulsoProcessor::slotAudible (int s, const BlockParams& p) const
{
    if (! isPositiveAndBelow (s, kNumSlots)) return true;
    if (p.slots[s].mute) return false;          // mute wins over solo
    return ! p.anySolo || p.slots[s].solo;
}

//==============================================================================
void PulsoProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    midi.clear();

    const int numSamples = buffer.getNumSamples();
    const int numIn  = jmax (1, getTotalNumInputChannels());
    const int numOut = buffer.getNumChannels();
    if (numSamples == 0 || numOut == 0) return;

    const auto P = readParams();

    // ---- LIVE / STUDIO ----
    if (P.mode != currentMode)
    {
        currentMode = P.mode;
        latency = latencyForMode (currentMode, sr);
        window  = windowForMode (currentMode, sr);
        setLatencySamples (latency);
        detector.reset();
        pendCount = pendHead = 0;
    }
    detector.setParameters (P.thrDb, P.holdMs, P.hpf, P.lpf, window);
    scope.thresholdLin.store (Decibels::decibelsToGain (P.thrDb));

    // ---- grab the current sample matrices ----
    {
        const SpinLock::ScopedTryLockType tl (contentLock);
        if (tl.isLocked())
            for (int s = 0; s < kNumSlots; ++s)
                audioContents[(size_t) s] = contents[(size_t) s];
    }

    // ---- host transport ----
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto ts = pos->getTimeInSamples())
            {
                playing = pos->getIsPlaying();
                hostOffset = *ts - now;
            }
    hostPlaying = playing;
    if (hostPlaying && ! wasPlaying && P.rrReset == 1)
        for (auto& r : rrPos) r.fill (-1);
    wasPlaying = hostPlaying;
    endpoint->playing.store (hostPlaying);

    // ---- LINK status (may be raised to WAIT while deciding) ----
    {
        int status = (int) LinkStatus::off;
        if (P.linkOn && P.mode == 1)
        {
            const SpinLock::ScopedTryLockType tl (linkLock);
            status = (tl.isLocked() && ! linkTargets.empty()) ? (int) LinkStatus::active : (int) LinkStatus::none;
        }
        linkStatus.store (status);
    }

    // ---- MIDI utilities ----
    if (panicRequested.exchange (false))
    {
        for (int ch = 1; ch <= 16; ++ch) midi.addEvent (MidiMessage::allNotesOff (ch), 0);
        for (auto& n : noteOffs) n.active = false;
    }
    if (testNoteRequested.exchange (false))
    {
        const int note = P.midiNote;
        midi.addEvent (MidiMessage::noteOn (P.midiChan, note, (uint8) 100), 0);
        midi.addEvent (MidiMessage::noteOff (P.midiChan, note), jmin (numSamples - 1, (int) (P.midiLenMs * 0.001 * sr)));
        midiFlash.fetch_add (1);
    }

    // ---- auditions from the matrix ----
    for (int s = 0; s < kNumSlots; ++s)
    {
        const int a = auditionRequest[(size_t) s].exchange (-1);
        if (a < 0 || audioContents[(size_t) s] == nullptr || ! slotAudible (s, P)) continue;
        const auto& cell = audioContents[(size_t) s]->cells[(size_t) a];
        if (cell.sample != nullptr && ! cell.sample->missing)
        {
            const auto& sp = P.slots[s];
            startVoice (cell.sample, s, Decibels::decibelsToGain (sp.gainDb), sp.pan, sp.pitch, P.trim);
            lastCell[(size_t) s].store (a);
            slotFlash[(size_t) s].fetch_add (1);
        }
    }

    // ---- start fading voices of slots that became inaudible ----
    for (auto& v : voices)
        if (v.active && v.fadeStep <= 0.0f && ! slotAudible (v.slot, P))
            v.fadeStep = 1.0f / (float) (0.005 * sr);

    const float* inL = buffer.getReadPointer (0);
    const float* inR = numIn > 1 ? buffer.getReadPointer (1) : inL;
    float* outL = buffer.getWritePointer (0);
    float* outR = numOut > 1 ? buffer.getWritePointer (1) : nullptr;

    const float wetGain = P.playback ? (P.phase ? -P.mix : P.mix) : 0.0f;
    const float dryGain = 1.0f - P.mix;
    float inPk = 0.0f, outPk = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = inL[i] * P.inGain;
        const float r = inR[i] * P.inGain;
        inPk = jmax (inPk, std::abs (l), std::abs (r));

        // dry path, delayed by the plug-in latency
        delayBuf.setSample (0, delayWrite, l);
        delayBuf.setSample (1, delayWrite, r);
        const int rp = (delayWrite - latency) & delayMask;
        const float dl = delayBuf.getSample (0, rp);
        const float dr = delayBuf.getSample (1, rp);
        delayWrite = (delayWrite + 1) & delayMask;

        // detection on the undelayed signal
        DetectedHit h;
        if (detector.process (numIn > 1 ? 0.5f * (l + r) : l, now, h))
        {
            if (hostPlaying)
                endpoint->publish (hostTimeOf (h.onset), h.peakDb);

            if (pendCount < (int) pending.size())
            {
                pending[(size_t) ((pendHead + pendCount) % (int) pending.size())].hit = h;
                ++pendCount;
            }
        }

        // a pending hit is decided exactly when its onset reaches the output
        while (pendCount > 0 && pending[(size_t) pendHead].hit.onset + latency <= now)
        {
            decide (pending[(size_t) pendHead].hit, i, P, midi);
            pendHead = (pendHead + 1) % (int) pending.size();
            --pendCount;
        }

        // render sample voices
        float wl = 0.0f, wr = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const auto& a = v.sample->audio;
            const int len = a.getNumSamples();
            const int i0 = (int) v.pos;
            if (i0 >= len - 1) { v.active = false; v.sample.reset(); continue; }

            const float t = (float) (v.pos - i0);
            auto interp = [&] (int ch)
            {
                const float* d = a.getReadPointer (ch);
                const float xm1 = d[jmax (0, i0 - 1)], x0 = d[i0], x1 = d[i0 + 1], x2 = d[jmin (len - 1, i0 + 2)];
                const float c1 = 0.5f * (x1 - xm1);
                const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
                const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
                return ((c3 * t + c2) * t + c1) * t + x0;
            };
            const float sL = interp (0);
            const float sR = a.getNumChannels() > 1 ? interp (1) : sL;
            wl += sL * v.gl * v.fade;
            wr += sR * v.gr * v.fade;
            v.pos += v.inc;

            if (v.fadeStep > 0.0f)
            {
                v.fade -= v.fadeStep;
                if (v.fade <= 0.0f) { v.active = false; v.sample.reset(); }
            }
        }

        scope.push (0.5f * (dl + dr));

        if (outR != nullptr)
        {
            const float ol = (dl * dryGain + wl * wetGain) * P.outGain;
            const float orr = (dr * dryGain + wr * wetGain) * P.outGain;
            outL[i] = ol;
            outR[i] = orr;
            outPk = jmax (outPk, std::abs (ol), std::abs (orr));
        }
        else
        {
            const float o = (dl * dryGain + 0.5f * (wl + wr) * wetGain) * P.outGain;
            outL[i] = o;
            outPk = jmax (outPk, std::abs (o));
        }
        ++now;
    }

    // ---- scheduled MIDI note-offs ----
    const int64 blockStart = now - numSamples;
    for (auto& n : noteOffs)
        if (n.active && n.dueSample < now)
        {
            midi.addEvent (MidiMessage::noteOff (n.channel, n.note), (int) jlimit<int64> (0, numSamples - 1, n.dueSample - blockStart));
            n.active = false;
        }

    endpoint->processedUpTo.store (hostPlaying ? hostTimeOf (now) - window - 1 : INT64_MIN);

    inputPeak.store (inPk);
    outputPeak.store (outPk);
}

//==============================================================================
void PulsoProcessor::decide (const DetectedHit& h, int sampleInBlock, const BlockParams& P, MidiBuffer& midi)
{
    int8_t status = 0;
    const bool studio = P.mode == 1;

    // FOCUS: keep only hits whose spectral colour lies inside the selected range
    if (studio && P.focusOn)
    {
        const float lo = P.focusPos - P.focusWidth * 0.5f;
        const float hi = P.focusPos + P.focusWidth * 0.5f;
        if (h.colour < lo || h.colour > hi) status = 1;
    }

    // LINK: reject when a linked close mic saw this moment much louder
    if (studio && P.linkOn && status == 0)
    {
        const SpinLock::ScopedTryLockType tl (linkLock);
        if (tl.isLocked() && ! linkTargets.empty())
        {
            const int64 tol = (int64) (0.003 * sr);
            const int64 hostOnset = hostTimeOf (h.onset);
            bool waiting = ! hostPlaying;

            if (hostPlaying)
                for (auto& ep : linkTargets)
                {
                    if (! ep->playing.load() || ep->processedUpTo.load() < hostOnset + tol)
                    {
                        waiting = true;
                        continue;
                    }
                    if (ep->loudestNear (hostOnset, tol) - h.peakDb > 6.0f)
                        status = 2;
                }

            if (waiting)
                linkStatus.store ((int) LinkStatus::wait);
        }
    }

    // ---- dynamics ----
    const float floorDb = jmax (P.thrDb - 3.0f, refDb - 48.0f);
    const float v = jlimit (0.0f, 1.0f, (h.peakDb - floorDb) / jmax (1.0f, refDb - floorDb));
    if (status == 0)
    {
        refDb = jmax (refDb - 0.05f, h.peakDb);
        meanVel += 0.15f * (v - meanVel);
    }
    const float vl = jlimit (0.0f, 1.0f, v + P.leveling * (meanVel - v));

    // ---- articulation slot ----
    int artSlot = -1;
    float artVel = vl;
    if (P.artMode == 1)
    {
        float b[5] = { 0.0f, P.splits[0], P.splits[1], P.splits[2], 1.0001f };
        std::sort (b + 1, b + 4);
        artSlot = 3;
        for (int z = 0; z < 4; ++z)
            if (vl < b[z + 1]) { artSlot = z; break; }
        if (P.artFull)
            artVel = jlimit (0.0f, 1.0f, (vl - b[artSlot]) / jmax (0.001f, b[artSlot + 1] - b[artSlot]));
    }
    else if (P.artMode == 2)
    {
        artSlot = jlimit (0, kNumSlots - 1, P.artSlot - 1);
    }

    int firstSlot = -1;
    if (status == 0)
    {
        if (P.playback)
        {
            if (artSlot < 0)
            {
                for (int s = 0; s < kNumSlots; ++s)
                    if (triggerSlot (s, vl, P, true) && firstSlot < 0) firstSlot = s;
            }
            else if (triggerSlot (artSlot, artVel, P, true))
            {
                firstSlot = artSlot;
            }
        }

        if (P.midiOut)
        {
            int note = P.midiNote;
            if (P.midiMode == 1)
                note = P.slots[artSlot >= 0 ? artSlot : jmax (0, firstSlot)].note;

            const float mv = P.midiVelSrc == 0 ? v : vl;
            const auto vel = (uint8) jlimit (1, 127, (int) std::lround (1.0f + 126.0f * mv));

            for (auto& n : noteOffs)   // retrigger of a sounding note: close it first
                if (n.active && n.note == note && n.channel == P.midiChan)
                {
                    midi.addEvent (MidiMessage::noteOff (n.channel, n.note), sampleInBlock);
                    n.active = false;
                }

            midi.addEvent (MidiMessage::noteOn (P.midiChan, note, vel), sampleInBlock);
            for (auto& n : noteOffs)
                if (! n.active)
                {
                    n = { note, P.midiChan, now + jmax<int64> (1, (int64) (P.midiLenMs * 0.001 * sr)), true };
                    break;
                }
            midiFlash.fetch_add (1);
        }
    }

    ScopeBuffer::Hit sh;
    sh.sample = scope.getSamplesWritten();
    sh.velocity = vl;
    sh.peak = Decibels::decibelsToGain (h.peakDb);
    sh.colour = h.colour;
    sh.holdSamples = (int) detector.getHoldSamples();
    sh.status = status;
    sh.slot = (int8_t) firstSlot;
    scope.pushHit (sh);
}

int PulsoProcessor::triggerSlot (int s, float velocity, const BlockParams& P, bool honourMuteSolo)
{
    const auto& content = audioContents[(size_t) s];
    if (content == nullptr) return 0;
    if (honourMuteSolo && ! slotAudible (s, P)) return 0;

    const auto& sp = P.slots[s];
    const uint16 mask = colMask[(size_t) s].load();
    const int lo = jmin (sp.lo, sp.hi) - 1, hi = jmax (sp.lo, sp.hi) - 1;

    int cols[kMaxVel], n = 0;
    for (int c = lo; c <= hi; ++c)
        if ((mask >> c) & 1 && content->columnHasPlayable (c))
            cols[n++] = c;
    if (n == 0) return 0;

    const float vc = velocityCurve (velocity, sp.velMid, sp.velSharp);
    const int col = cols[jmin (n - 1, (int) (vc * (float) n))];

    int rows[kMaxRR], nr = 0;
    for (int r = 0; r < kMaxRR; ++r)
        if (content->at (col, r).isPlayable()) rows[nr++] = r;

    if (P.rrReset == 2 && now - lastHitTime[(size_t) s] > (int64) sr)
    {
        rrPos[(size_t) s].fill (-1);
        rrLast[(size_t) s].fill (-1);
    }
    lastHitTime[(size_t) s] = now;

    int idx = 0;
    auto& pos = rrPos[(size_t) s][(size_t) col];
    auto& last = rrLast[(size_t) s][(size_t) col];
    switch (P.rrMode)
    {
        case 0:  idx = pos = (pos + 1) % nr; break;
        case 1:  idx = rng.nextInt (nr); break;
        default:
            idx = rng.nextInt (nr);
            if (nr > 1 && idx == last) idx = (idx + 1 + rng.nextInt (nr - 1)) % nr;
            break;
    }
    last = idx;
    const int row = rows[idx];

    // dynamics inside the chosen layer follow the curved velocity
    const float layerDb = (vc - 1.0f) * (n > 1 ? 12.0f : 30.0f);
    startVoice (content->at (col, row).sample, s, Decibels::decibelsToGain (layerDb + sp.gainDb), sp.pan, sp.pitch, P.trim);

    lastCell[(size_t) s].store (SlotContent::index (col, row));
    slotFlash[(size_t) s].fetch_add (1);
    return 1;
}

void PulsoProcessor::startVoice (const std::shared_ptr<const SampleData>& sample, int slot, float gain, float pan, float pitch, bool trim)
{
    Voice* target = nullptr;
    for (auto& v : voices)
        if (! v.active) { target = &v; break; }

    if (target == nullptr)   // steal the oldest
    {
        target = &voices[0];
        for (auto& v : voices)
            if (v.age < target->age) target = &v;
    }

    const float angle = (pan + 1.0f) * MathConstants<float>::pi * 0.25f;
    target->sample = sample;
    target->pos  = trim ? sample->trimStart : 0;
    target->inc  = sample->sampleRate / sr * std::pow (2.0, pitch / 12.0);
    target->gl   = gain * std::cos (angle) * MathConstants<float>::sqrt2;
    target->gr   = gain * std::sin (angle) * MathConstants<float>::sqrt2;
    target->fade = 1.0f;
    target->fadeStep = 0.0f;
    target->slot = slot;
    target->age  = ++voiceAge;
    target->active = true;
}

//==============================================================================
std::shared_ptr<const SlotContent> PulsoProcessor::getSlotContent (int slot) const
{
    const SpinLock::ScopedLockType sl (contentLock);
    return contents[(size_t) slot];
}

void PulsoProcessor::setSlotContent (int slot, std::shared_ptr<const SlotContent> c)
{
    if (c != nullptr && c->isEmpty()) c = nullptr;

    std::shared_ptr<const SlotContent> old;
    {
        const SpinLock::ScopedLockType sl (contentLock);
        old = contents[(size_t) slot];
        contents[(size_t) slot] = std::move (c);
    }
    dirty.store (true);
    if (old != nullptr)
    {
        const SpinLock::ScopedLockType sl (contentLock);
        contentGraveyard.push_back (std::move (old));   // freed later, never on the audio thread
    }
}

void PulsoProcessor::loadFilesSync (int slot, const Array<File>& files)
{
    const int map = (int) apvts.getRawParameterValue (pid::slot (slot, "map"))->load();
    setSlotContent (slot, SampleLibrary::buildFromFiles (formatManager, files, map));
    colMask[(size_t) slot].store (0x0FFF);
}

void PulsoProcessor::loadFilesAsync (int slot, Array<File> files)
{
    loading[(size_t) slot].fetch_add (1);
    loaderPool.addJob ([this, slot, files]
    {
        loadFilesSync (slot, files);
        loading[(size_t) slot].fetch_sub (1);
    });
}

void PulsoProcessor::clearSlot (int slot) { setSlotContent (slot, nullptr); }

void PulsoProcessor::moveCell (int slot, int from, int to, bool copy)
{
    auto cur = getSlotContent (slot);
    if (cur == nullptr || from == to || ! isPositiveAndBelow (from, kCells) || ! isPositiveAndBelow (to, kCells)) return;

    auto c = std::make_shared<SlotContent> (*cur);
    if (copy) c->cells[(size_t) to] = c->cells[(size_t) from];
    else      std::swap (c->cells[(size_t) from], c->cells[(size_t) to]);
    c->tagged = false;
    setSlotContent (slot, c);
}

void PulsoProcessor::toggleCellDisabled (int slot, int index)
{
    auto cur = getSlotContent (slot);
    if (cur == nullptr || cur->cells[(size_t) index].sample == nullptr) return;
    auto c = std::make_shared<SlotContent> (*cur);
    c->cells[(size_t) index].disabled = ! c->cells[(size_t) index].disabled;
    setSlotContent (slot, c);
}

void PulsoProcessor::relocateMissing (int slot, const File& folder)
{
    auto cur = getSlotContent (slot);
    if (cur == nullptr || cur->numMissing() == 0) return;

    auto c = std::make_shared<SlotContent> (*cur);
    std::map<String, std::shared_ptr<const SampleData>> found;
    for (auto& cell : c->cells)
    {
        if (cell.sample == nullptr || ! cell.sample->missing) continue;
        const String name = cell.sample->file.getFileName();
        auto& s = found[name];
        if (s == nullptr)
        {
            auto matches = folder.findChildFiles (File::findFiles, true, name);
            if (! matches.isEmpty())
                s = SampleLibrary::loadFile (formatManager, matches.getFirst());
        }
        if (s != nullptr) cell.sample = s;
    }
    setSlotContent (slot, c);
}

//==============================================================================
String PulsoProcessor::getInstanceName() const
{
    const ScopedLock sl (nameLock);
    return instanceName;
}

void PulsoProcessor::setInstanceName (const String& n)
{
    {
        const ScopedLock sl (nameLock);
        instanceName = n.trim().isEmpty() ? "PULSO " + String (endpoint->id) : n.trim().toUpperCase();
    }
    LinkHub::get().rename (endpoint, getInstanceName());
    updateLinkTargets();
}

StringArray PulsoProcessor::getLinkSources() const
{
    const ScopedLock sl (nameLock);
    return linkSources;
}

void PulsoProcessor::setLinkSources (const StringArray& s)
{
    {
        const ScopedLock sl (nameLock);
        linkSources = s;
    }
    updateLinkTargets();
}

void PulsoProcessor::updateLinkTargets()
{
    auto resolved = LinkHub::get().resolve (getLinkSources(), endpoint->id);
    linkGeneration = LinkHub::get().getGeneration();
    const SpinLock::ScopedLockType sl (linkLock);
    std::swap (linkTargets, resolved);
}

void PulsoProcessor::timerCallback()
{
    if (LinkHub::get().getGeneration() != linkGeneration)
        updateLinkTargets();

    // free replaced sample sets once nothing else references them
    std::vector<std::shared_ptr<const SlotContent>> deadContents;
    {
        const SpinLock::ScopedLockType sl (contentLock);
        for (auto it = contentGraveyard.begin(); it != contentGraveyard.end();)
        {
            if (it->use_count() == 1) { deadContents.push_back (std::move (*it)); it = contentGraveyard.erase (it); }
            else ++it;
        }
    }
    for (auto& c : deadContents)
        for (auto& cell : c->cells)
            if (cell.sample != nullptr) sampleGraveyard.push_back (cell.sample);
    deadContents.clear();

    sampleGraveyard.erase (std::remove_if (sampleGraveyard.begin(), sampleGraveyard.end(),
                                           [] (auto& s) { return s.use_count() == 1; }),
                           sampleGraveyard.end());
}

//==============================================================================
std::unique_ptr<XmlElement> PulsoProcessor::createStateXml()
{
    auto root = std::make_unique<XmlElement> ("PULSO_STATE");
    root->setAttribute ("version", 1);

    if (auto params = apvts.copyState().createXml())
        root->addChildElement (params.release());

    auto* info = root->createNewChildElement ("INFO");
    info->setAttribute ("name", getInstanceName());
    info->setAttribute ("link", getLinkSources().joinIntoString ("|"));
    info->setAttribute ("preset", presetFile.getFullPathName());
    info->setAttribute ("dirty", dirty.load());
    for (int s = 0; s < kNumSlots; ++s)
        info->setAttribute ("mask" + String (s), (int) colMask[(size_t) s].load());

    for (int s = 0; s < kNumSlots; ++s)
        if (auto c = getSlotContent (s))
            root->addChildElement (SampleLibrary::toXml (*c, s).release());
    return root;
}

void PulsoProcessor::applyStateXml (const XmlElement& root)
{
    if (! root.hasTagName ("PULSO_STATE")) return;

    if (auto* params = root.getChildByName (apvts.state.getType()))
        apvts.replaceState (ValueTree::fromXml (*params));

    if (auto* info = root.getChildByName ("INFO"))
    {
        setInstanceName (info->getStringAttribute ("name"));
        setLinkSources (StringArray::fromTokens (info->getStringAttribute ("link"), "|", ""));
        presetFile = File (info->getStringAttribute ("preset"));
        for (int s = 0; s < kNumSlots; ++s)
            colMask[(size_t) s].store ((uint16) info->getIntAttribute ("mask" + String (s), 0x0FFF));
    }

    for (int s = 0; s < kNumSlots; ++s) setSlotContent (s, nullptr);
    for (auto* e : root.getChildWithTagNameIterator ("SLOT"))
    {
        const int s = e->getIntAttribute ("index", -1);
        if (isPositiveAndBelow (s, kNumSlots))
            setSlotContent (s, SampleLibrary::fromXml (formatManager, *e));
    }
}

void PulsoProcessor::getStateInformation (MemoryBlock& dest)
{
    copyXmlToBinary (*createStateXml(), dest);
}

void PulsoProcessor::setStateInformation (const void* data, int size)
{
    if (auto root = getXmlFromBinary (data, size))
    {
        applyStateXml (*root);
        dirty.store (root->getChildByName ("INFO") != nullptr && root->getChildByName ("INFO")->getBoolAttribute ("dirty"));
    }
}

//==============================================================================
File PulsoProcessor::getPresetDirectory()
{
    auto dir = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Pulso").getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

bool PulsoProcessor::savePreset (const File& f)
{
    const auto target = f.withFileExtension ("pulso");
    presetFile = target;
    auto xml = createStateXml();
    const bool ok = xml->writeTo (target);
    if (ok) dirty.store (false);
    return ok;
}

bool PulsoProcessor::loadPreset (const File& f)
{
    auto xml = XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("PULSO_STATE")) return false;
    const auto keepName = getInstanceName();
    const auto keepLinks = getLinkSources();
    applyStateXml (*xml);
    setInstanceName (keepName);          // NAME and LINK belong to the track, not the preset
    setLinkSources (keepLinks);
    presetFile = f;
    dirty.store (false);
    return true;
}

String PulsoProcessor::getPresetName() const
{
    return presetFile == File() ? String ("UNTITLED") : presetFile.getFileNameWithoutExtension().toUpperCase();
}

File PulsoProcessor::getPresetFile() const { return presetFile; }

//==============================================================================
AudioProcessorEditor* PulsoProcessor::createEditor() { return new PulsoEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PulsoProcessor(); }
