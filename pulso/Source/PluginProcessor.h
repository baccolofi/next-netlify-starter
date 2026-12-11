#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Params.h"
#include "dsp/Detector.h"
#include "dsp/SampleLibrary.h"
#include "dsp/LinkHub.h"
#include "dsp/ScopeBuffer.h"

class PulsoProcessor : public juce::AudioProcessor,
                       private juce::Timer,
                       private juce::ValueTree::Listener
{
public:
    PulsoProcessor();
    ~PulsoProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Pulso Trigger"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;

    // ---- sample slots (message thread) ----
    std::shared_ptr<const SlotContent> getSlotContent (int slot) const;
    void setSlotContent (int slot, std::shared_ptr<const SlotContent>);
    void loadFilesAsync (int slot, juce::Array<juce::File> files);   // background loading
    void loadFilesSync (int slot, const juce::Array<juce::File>& files);
    void clearSlot (int slot);
    void moveCell (int slot, int fromIndex, int toIndex, bool copy);
    void toggleCellDisabled (int slot, int index);
    void relocateMissing (int slot, const juce::File& folder);
    bool isLoading (int slot) const { return loading[(size_t) slot].load() > 0; }

    juce::uint16 getColumnMask (int slot) const { return colMask[(size_t) slot].load(); }
    void setColumnMask (int slot, juce::uint16 m) { colMask[(size_t) slot].store (m); }

    void audition (int slot, int cellIndex) { auditionRequest[(size_t) slot].store (cellIndex); }

    // ---- instance name / LINK ----
    juce::String getInstanceName() const;
    void setInstanceName (const juce::String&);
    juce::StringArray getLinkSources() const;
    void setLinkSources (const juce::StringArray&);
    juce::uint32 getEndpointId() const { return endpoint->id; }
    enum class LinkStatus { off, none, active, wait };
    LinkStatus getLinkStatus() const { return (LinkStatus) linkStatus.load(); }

    // ---- presets ----
    static juce::File getPresetDirectory();
    bool savePreset (const juce::File&);
    bool loadPreset (const juce::File&);
    juce::String getPresetName() const;
    juce::File getPresetFile() const;
    bool isDirty() const { return dirty.load(); }

    // ---- MIDI helpers ----
    void requestPanic()    { panicRequested.store (true); }
    void requestTestNote() { testNoteRequested.store (true); }

    // ---- visual feedback ----
    ScopeBuffer scope;
    std::atomic<float> inputPeak { 0 }, outputPeak { 0 };
    std::array<std::atomic<int>, kNumSlots> lastCell {}, slotFlash {};
    std::atomic<int> midiFlash { 0 };

    static int latencyForMode (int mode, double sr);
    static int windowForMode (int mode, double sr);

    juce::AudioFormatManager formatManager;

private:
    void timerCallback() override;
    void updateLinkTargets();
    std::unique_ptr<juce::XmlElement> createStateXml();
    void applyStateXml (const juce::XmlElement&);
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { dirty.store (true); }

    struct Voice
    {
        std::shared_ptr<const SampleData> sample;
        double pos = 0, inc = 1;
        float gl = 1, gr = 1, fade = 1, fadeStep = 0;
        int slot = -1;
        juce::uint64 age = 0;
        bool active = false;
    };

    struct Pending { DetectedHit hit; };

    struct BlockParams
    {
        float inGain, outGain, thrDb, holdMs, hpf, lpf, mix, leveling, focusPos, focusWidth;
        bool focusOn, phase, linkOn, playback, trim, artFull, midiOut;
        int mode, rrMode, rrReset, artMode, artSlot, midiMode, midiNote, midiChan, midiVelSrc;
        float midiLenMs, splits[3];
        struct Slot { float gainDb, pan, pitch, velMid, velSharp; bool mute, solo; int lo, hi, note; } slots[kNumSlots];
        bool anySolo;
    };

    BlockParams readParams() const;
    void decide (const DetectedHit&, int sampleInBlock, const BlockParams&, juce::MidiBuffer&);
    int  triggerSlot (int slot, float velocity, const BlockParams&, bool honourMuteSolo);
    void startVoice (const std::shared_ptr<const SampleData>&, int slot, float gain, float pan, float pitch, bool trim);
    bool slotAudible (int slot, const BlockParams&) const;
    juce::int64 hostTimeOf (juce::int64 internalTime) const { return hostOffset + internalTime; }

    // ---- slot storage ----
    mutable juce::SpinLock contentLock;
    std::array<std::shared_ptr<const SlotContent>, kNumSlots> contents;      // message-thread owned
    std::array<std::shared_ptr<const SlotContent>, kNumSlots> audioContents; // audio-thread copy
    std::vector<std::shared_ptr<const SlotContent>> contentGraveyard;
    std::vector<std::shared_ptr<const SampleData>> sampleGraveyard;
    std::array<std::atomic<juce::uint16>, kNumSlots> colMask {};
    std::array<std::atomic<int>, kNumSlots> auditionRequest {};
    std::array<std::atomic<int>, kNumSlots> loading {};
    juce::ThreadPool loaderPool { 1 };

    // ---- DSP state ----
    double sr = 48000.0;
    Detector detector;
    juce::AudioBuffer<float> delayBuf;
    int delayMask = 0, delayWrite = 0;
    int currentMode = -1, latency = 0, window = 0;
    juce::int64 now = 0;                       // internal input-timeline sample counter
    std::array<Pending, 64> pending {};
    int pendHead = 0, pendCount = 0;

    std::array<Voice, 64> voices {};
    juce::uint64 voiceAge = 0;

    float refDb = -6.0f, meanVel = 0.6f;
    std::array<std::array<int, kMaxVel>, kNumSlots> rrPos {}, rrLast {};
    std::array<juce::int64, kNumSlots> lastHitTime {};
    juce::Random rng;

    // host transport
    bool hostPlaying = false, wasPlaying = false;
    juce::int64 hostOffset = 0;

    // MIDI
    struct NoteOff { int note = 0, channel = 1; juce::int64 dueSample = 0; bool active = false; };
    std::array<NoteOff, 64> noteOffs {};
    std::atomic<bool> panicRequested { false }, testNoteRequested { false };

    // presets
    juce::File presetFile;
    std::atomic<bool> dirty { false };

    // LINK
    std::shared_ptr<LinkHub::Endpoint> endpoint;
    mutable juce::CriticalSection nameLock;
    juce::String instanceName;
    juce::StringArray linkSources;
    juce::SpinLock linkLock;
    std::vector<std::shared_ptr<LinkHub::Endpoint>> linkTargets;
    int linkGeneration = -1;
    std::atomic<int> linkStatus { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PulsoProcessor)
};
