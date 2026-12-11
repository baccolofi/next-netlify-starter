#include "ScopeView.h"
#include "LookAndFeel.h"

using namespace juce;

ScopeView::ScopeView (PulsoProcessor& p) : proc (p)
{
    startTimerHz (30);
    setTooltip ("Scope: incoming audio with detected hits. Coloured line = accepted hit (colour = FOCUS colour), "
                "red dashed = rejected by FOCUS/LINK, shaded = HOLD. Click x1/x2/x4 to zoom.");
}

Rectangle<float> ScopeView::zoomBox() const { return { (float) getWidth() - 74.0f, 6.0f, 30.0f, 18.0f }; }
Rectangle<float> ScopeView::midiBox() const { return { (float) getWidth() - 38.0f, 5.0f, 30.0f, 20.0f }; }

void ScopeView::mouseUp (const MouseEvent& e)
{
    if (zoomBox().contains (e.position)) { zoom = zoom == 4 ? 1 : zoom * 2; repaint(); }
    else if (midiBox().contains (e.position) && onMidiIconClicked) onMidiIconClicked();
}

void ScopeView::paint (Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const float w = area.getWidth(), h = area.getHeight(), mid = h * 0.5f;

    g.setGradientFill (ColourGradient (Pal::panel.darker (0.3f), 0, 0, Pal::bg, 0, h, false));
    g.fillRect (area);

    // grid
    g.setColour (Pal::line.withAlpha (0.5f));
    for (int i = 1; i < 12; ++i)
        g.drawVerticalLine ((int) (w * (float) i / 12.0f), 0.0f, h);
    g.drawHorizontalLine ((int) mid, 0.0f, w);

    auto& sb = proc.scope;
    const float sr = sb.sampleRate.load();
    const double spanSamples = 3.0 * sr;
    const double samplesPerPx = spanSamples / jmax (1.0f, w);
    const int64 chunks = sb.chunksWritten.load (std::memory_order_acquire);
    const int64 nowSample = chunks * ScopeBuffer::chunkSize;
    const float gain = (h * 0.46f) * (float) zoom;

    // threshold
    const float thr = jmin (1.0f, sb.thresholdLin.load()) * gain;
    g.setColour (Pal::accent.withAlpha (0.35f));
    const float dash[] = { 4.0f, 4.0f };
    if (thr < mid)
    {
        g.drawDashedLine ({ 0, mid - thr, w, mid - thr }, dash, 2, 1.0f);
        g.drawDashedLine ({ 0, mid + thr, w, mid + thr }, dash, 2, 1.0f);
    }

    auto xOf = [&] (int64 sample) { return w - (float) ((double) (nowSample - sample) / samplesPerPx); };

    // hits: hold shading first
    const int64 hw = sb.hitsWritten.load (std::memory_order_acquire);
    const int64 firstHit = jmax<int64> (0, hw - (int64) sb.hits.size());
    for (int64 k = firstHit; k < hw; ++k)
    {
        const auto hit = sb.hits[(size_t) (k % (int64) sb.hits.size())];
        const float x = xOf (hit.sample);
        if (x < -200 || x > w) continue;
        const float hx = (float) (hit.holdSamples / samplesPerPx);
        g.setColour (Pal::reject.withAlpha (0.10f));
        g.fillRect (x, 0.0f, jmax (1.0f, hx), h);
    }

    // waveform
    const int64 availableChunks = jmin<int64> (chunks, ScopeBuffer::numChunks);
    Path wave;
    for (int px = 0; px < (int) w; ++px)
    {
        const int64 s0 = nowSample - (int64) ((w - (float) px) * samplesPerPx);
        const int64 s1 = s0 + (int64) samplesPerPx + 1;
        const int64 c0 = s0 / ScopeBuffer::chunkSize, c1 = jmax (c0 + 1, s1 / ScopeBuffer::chunkSize);
        if (c0 < chunks - availableChunks || c0 < 0) continue;

        float mn = 0.0f, mx = 0.0f;
        for (int64 c = c0; c < c1 && c < chunks; ++c)
        {
            mn = jmin (mn, sb.mins[(size_t) (c % ScopeBuffer::numChunks)]);
            mx = jmax (mx, sb.maxs[(size_t) (c % ScopeBuffer::numChunks)]);
        }
        const float y0 = jlimit (0.0f, h, mid - mx * gain);
        const float y1 = jlimit (0.0f, h, mid - mn * gain);
        wave.addRectangle ((float) px, y0, 1.0f, jmax (1.0f, y1 - y0));
    }
    g.setColour (Pal::text.withAlpha (0.55f));
    g.fillPath (wave);

    // hit markers
    for (int64 k = firstHit; k < hw; ++k)
    {
        const auto hit = sb.hits[(size_t) (k % (int64) sb.hits.size())];
        const float x = xOf (hit.sample);
        if (x < -2 || x > w + 2) continue;

        if (hit.status == 0)
        {
            const auto c = Pal::focusColour (hit.colour);
            g.setColour (c);
            g.drawLine (x, 0.0f, x, h, 1.6f);
            const float tri = 5.0f + 7.0f * hit.velocity;
            Path p;
            p.addTriangle (x - tri, 0.0f, x + tri, 0.0f, x, tri * 1.3f);
            g.fillPath (p);
            // velocity bar at the bottom
            g.setColour (c.withAlpha (0.7f));
            g.fillRect (x - 1.5f, h - h * 0.22f * hit.velocity, 3.0f, h * 0.22f * hit.velocity);
        }
        else
        {
            g.setColour (Pal::reject.withAlpha (0.8f));
            const float d[] = { 3.0f, 3.0f };
            g.drawDashedLine ({ x, 8.0f, x, h - 8.0f }, d, 2, 1.0f);
            g.drawText (hit.status == 1 ? "F" : "L", Rectangle<float> (x + 2, 6, 12, 12), Justification::centredLeft);
        }
    }

    // zoom + midi icon
    g.setFont (Pal::font (12.0f, true));
    g.setColour (Pal::dim);
    g.drawText ("x" + String (zoom), zoomBox(), Justification::centred);

    const int mf = proc.midiFlash.load();
    if (mf != lastMidiFlash) { lastMidiFlash = mf; midiGlow = 1.0f; }
    midiGlow *= 0.85f;
    const bool midiOn = proc.apvts.getRawParameterValue (pid::midiOut)->load() > 0.5f;
    auto mb = midiBox();
    g.setColour ((midiOn ? Pal::accent : Pal::dim).interpolatedWith (Colours::white, midiGlow));
    g.drawRoundedRectangle (mb.reduced (1.0f), 4.0f, 1.2f);
    g.setFont (Pal::font (10.0f, true));
    g.drawText ("MIDI", mb, Justification::centred);

    // FOCUS legend
    const bool focusOn = proc.apvts.getRawParameterValue (pid::focusOn)->load() > 0.5f;
    const bool studio = proc.apvts.getRawParameterValue (pid::mode)->load() > 0.5f;
    if (focusOn)
    {
        const float pos = proc.apvts.getRawParameterValue (pid::focusPos)->load();
        const float wid = proc.apvts.getRawParameterValue (pid::focusWidth)->load();
        Rectangle<float> legend (8.0f, h - 12.0f, 160.0f, 6.0f);
        for (int i = 0; i < 160; ++i)
        {
            const float c = (float) i / 159.0f;
            const bool in = std::abs (c - pos) <= wid * 0.5f;
            g.setColour (Pal::focusColour (c).withAlpha (in ? 1.0f : 0.2f));
            g.fillRect (legend.getX() + (float) i, legend.getY(), 1.0f, legend.getHeight());
        }
        g.setColour (Pal::dim);
        g.setFont (Pal::font (10.0f));
        g.drawText (studio ? "FOCUS" : "FOCUS (STUDIO only)", Rectangle<float> (172.0f, h - 16.0f, 140.0f, 14.0f), Justification::centredLeft);
    }
}
