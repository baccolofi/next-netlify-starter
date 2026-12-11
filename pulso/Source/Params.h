#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Global limits of the engine.
inline constexpr int kNumSlots = 4;
inline constexpr int kMaxVel   = 12;   // velocity columns per slot
inline constexpr int kMaxRR    = 12;   // round-robin rows per slot
inline constexpr int kCells    = kMaxVel * kMaxRR;

namespace pid
{
    // detector / main row
    inline const juce::String input      { "input" };
    inline const juce::String threshold  { "threshold" };   // sensitivity 0..100 (higher = more sensitive)
    inline const juce::String hold       { "hold" };
    inline const juce::String hpf        { "hpf" };
    inline const juce::String lpf        { "lpf" };
    inline const juce::String focusOn    { "focusOn" };
    inline const juce::String focusPos   { "focusPos" };
    inline const juce::String focusWidth { "focusWidth" };
    inline const juce::String leveling   { "leveling" };
    inline const juce::String mix        { "mix" };
    inline const juce::String phase      { "phase" };
    inline const juce::String output     { "output" };
    inline const juce::String mode       { "mode" };        // 0 LIVE, 1 STUDIO
    inline const juce::String linkOn     { "linkOn" };

    // sample engine
    inline const juce::String rrMode     { "rrMode" };      // CYCLE / RANDOM / NOREP
    inline const juce::String rrReset    { "rrReset" };     // OFF / HOST / TIMEOUT
    inline const juce::String trim       { "trim" };
    inline const juce::String playback   { "playback" };    // sample playback on/off

    // articulation
    inline const juce::String artMode    { "artMode" };     // OFF / VEL / DAW
    inline const juce::String artSlot    { "artSlot" };     // 1..4 (DAW automation)
    inline const juce::String artSplit1  { "artSplit1" };
    inline const juce::String artSplit2  { "artSplit2" };
    inline const juce::String artSplit3  { "artSplit3" };
    inline const juce::String artFull    { "artFull" };     // map each zone to full range

    // midi out
    inline const juce::String midiOut    { "midiOut" };
    inline const juce::String midiMode   { "midiMode" };    // SINGLE / BY SLOT
    inline const juce::String midiNote   { "midiNote" };
    inline const juce::String midiChan   { "midiChan" };
    inline const juce::String midiLen    { "midiLen" };
    inline const juce::String midiVelSrc { "midiVelSrc" };  // INPUT DYNAMICS / AFTER LEVELING

    // per-slot parameters: "s1_gain" ...
    inline juce::String slot (int s, const char* name) { return "s" + juce::String (s + 1) + "_" + name; }
}

namespace choices
{
    inline const juce::StringArray mode     { "LIVE", "STUDIO" };
    inline const juce::StringArray rrMode   { "CYCLE", "RANDOM", "NOREP" };
    inline const juce::StringArray rrReset  { "OFF", "HOST", "TIMEOUT" };
    inline const juce::StringArray artMode  { "ART OFF", "ART VEL", "ART DAW" };
    inline const juce::StringArray map     { "AUTO V", "AUTO R" };
    inline const juce::StringArray midiMode { "SINGLE NOTE", "BY SLOT" };
    inline const juce::StringArray velSrc   { "INPUT DYNAMICS", "AFTER LEVELING" };
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// Threshold sensitivity (0..100) -> detector threshold in dBFS.
inline float sensitivityToDb (float sens) { return -66.0f + (100.0f - sens) * 0.62f; }

// Parametric S-curve used by every slot's VEL CURVE.
//  mid   : 0.05..0.95  horizontal position of the bend
//  sharp : 0.5..20     steepness (≈ linear when small)
inline float velocityCurve (float v, float mid, float sharp)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    auto sig = [] (float x) { return 1.0f / (1.0f + std::exp (-x)); };
    const float a  = sharp;
    const float lo = sig (-a * mid);
    const float hi = sig (a * (1.0f - mid));
    return juce::jlimit (0.0f, 1.0f, (sig (a * (v - mid)) - lo) / juce::jmax (1.0e-6f, hi - lo));
}
