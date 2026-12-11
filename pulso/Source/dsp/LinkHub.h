#pragma once
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <array>
#include <atomic>

// Process-wide registry that lets Pulso instances in the same DAW use each
// other as bleed references. Every instance publishes its accepted-or-not
// candidate hits on the host timeline; a target instance (in STUDIO mode,
// with enough look-ahead) rejects a candidate when a linked source saw the
// same moment much louder in its own close microphone.
class LinkHub
{
public:
    struct HitRecord { juce::int64 hostTime = 0; float peakDb = -120.0f; };

    struct Endpoint
    {
        juce::uint32 id = 0;
        juce::String name;                       // guarded by hub lock
        std::atomic<juce::int64> processedUpTo { INT64_MIN }; // host time already analysed
        std::atomic<bool> playing { false };

        juce::SpinLock hitLock;
        std::array<HitRecord, 128> hits {};
        int writePos = 0;

        void publish (juce::int64 hostTime, float peakDb)
        {
            const juce::SpinLock::ScopedLockType sl (hitLock);
            hits[(size_t) writePos] = { hostTime, peakDb };
            writePos = (writePos + 1) % (int) hits.size();
        }

        // Loudest hit inside [t - tol, t + tol], or -120 if none.
        float loudestNear (juce::int64 t, juce::int64 tol)
        {
            const juce::SpinLock::ScopedLockType sl (hitLock);
            float best = -120.0f;
            for (auto& h : hits)
                if (std::abs (h.hostTime - t) <= tol)
                    best = juce::jmax (best, h.peakDb);
            return best;
        }
    };

    static LinkHub& get();

    std::shared_ptr<Endpoint> registerEndpoint (const juce::String& name);
    void unregisterEndpoint (const std::shared_ptr<Endpoint>&);
    void rename (const std::shared_ptr<Endpoint>&, const juce::String& newName);

    // Names of the other instances (for the LINK menu).
    juce::StringArray getOtherNames (juce::uint32 selfId) const;

    // Resolve names to endpoints (non-realtime; call from the message thread).
    std::vector<std::shared_ptr<Endpoint>> resolve (const juce::StringArray& names, juce::uint32 selfId) const;

    // Bumps every time the set of instances or their names change.
    int getGeneration() const noexcept { return generation.load(); }

private:
    mutable juce::CriticalSection lock;
    std::vector<std::shared_ptr<Endpoint>> endpoints;
    juce::uint32 nextId = 1;
    std::atomic<int> generation { 0 };
};
