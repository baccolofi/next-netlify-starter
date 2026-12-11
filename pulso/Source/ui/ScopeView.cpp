#include "ScopeView.h"
#include "LookAndFeel.h"

using namespace juce;

ScopeView::ScopeView (PulsoProcessor& p) : proc (p)
{
    startTimerHz (30);
    setTooltip ("Scope: incoming waveform with accepted-hit markers. Orange lines = THRESHOLD, light red = HOLD. "
                "Click x1/x2/x4 to zoom, the MIDI connector opens MIDI OUT.");
}

Rectangle<float> ScopeView::zoomBox() const { return { (float) getWidth() - 78.0f, 6.0f, 34.0f, 24.0f }; }
Rectangle<float> ScopeView::midiBox() const { return { (float) getWidth() - 38.0f, 6.0f, 24.0f, 24.0f }; }

void ScopeView::mouseUp (const MouseEvent& e)
{
    if (zoomBox().contains (e.position)) { zoom = zoom == 4 ? 1 : zoom * 2; repaint(); }
    else if (midiBox().contains (e.position) && onMidiIconClicked) onMidiIconClicked();
}

static void drawDinConnector (Graphics& g, Rectangle<float> r, Colour body, float glow)
{
    g.setColour (body.interpolatedWith (Colours::white, glow * 0.5f));
    g.fillEllipse (r);
    const auto c = r.getCentre();
    const float rad = r.getWidth() * 0.3f;
    g.setColour (Colour (0xff2a1a14));
    for (int i = 0; i < 5; ++i)
    {
        const float a = MathConstants<float>::pi * (1.0f + 0.25f * (float) i);   // pins on an arc (screen space)
        g.fillEllipse (Rectangle<float> (r.getWidth() * 0.13f, r.getWidth() * 0.13f)
                           .withCentre ({ c.x + rad * std::cos (a), c.y + 1.0f + rad * std::sin (a) * 0.8f }));
    }
    g.fillRect (Rectangle<float> (r.getWidth() * 0.16f, r.getWidth() * 0.1f).withCentre ({ c.x, r.getBottom() - r.getWidth() * 0.12f }));
}

void ScopeView::paint (Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const float w = area.getWidth(), h = area.getHeight(), mid = h * 0.5f;

    g.setGradientFill (ColourGradient (Pal::scopeTop, 0, 0, Pal::scopeBot, 0, h, false));
    g.fillRect (area);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.7f), 0, 0, Colours::transparentBlack, 40, 0, false));
    g.fillRect (area.withWidth (40.0f));

    auto& sb = proc.scope;
    const float sr = sb.sampleRate.load();
    const double samplesPerPx = 3.0 * sr / jmax (1.0f, w);
    const int64 chunks = sb.chunksWritten.load (std::memory_order_acquire);
    const int64 nowSample = chunks * ScopeBuffer::chunkSize;
    // square-root display: between linear and dB, so transients read as spikes
    // while quieter ghost notes stay visible; zoom multiplies the gain
    const float halfH = h * 0.47f;
    auto disp = [&] (float lin)
    {
        const float n = jmin (1.0f, std::sqrt (std::abs (lin) * (float) zoom));
        return (lin < 0 ? -n : n) * halfH;
    };
    const float thr = jmin (mid - 2.0f, disp (sb.thresholdLin.load()));

    auto xOf = [&] (int64 sample) { return w - (float) ((double) (nowSample - sample) / samplesPerPx); };

    const bool focusOn = proc.apvts.getRawParameterValue (pid::focusOn)->load() > 0.5f
                      && proc.apvts.getRawParameterValue (pid::mode)->load() > 0.5f;

    // ---- HOLD shading (under the waveform) ----
    const int64 hw = sb.hitsWritten.load (std::memory_order_acquire);
    const int64 firstHit = jmax<int64> (0, hw - (int64) sb.hits.size());
    auto extentOf = [&] (const ScopeBuffer::Hit& hit) { return jlimit (6.0f, mid - 10.0f, jmax (thr, disp (hit.peak))); };
    for (int64 k = firstHit; k < hw; ++k)
    {
        const auto hit = sb.hits[(size_t) (k % (int64) sb.hits.size())];
        if (hit.status != 0) continue;
        const float x = xOf (hit.sample);
        const float hx = (float) (hit.holdSamples / samplesPerPx);
        if (x + hx < 0 || x > w) continue;
        const float e = extentOf (hit);
        g.setColour (Pal::hit.withAlpha (0.28f));
        g.fillRect (x, mid - e, jmax (1.5f, hx), 2.0f * e);
    }

    // ---- waveform: filled envelope with a light edge ----
    const int64 available = jmin<int64> (chunks, ScopeBuffer::numChunks);
    Path top, bottom;
    bool started = false;
    for (int px = 0; px <= (int) w; ++px)
    {
        const int64 s0 = nowSample - (int64) ((w - (float) px) * samplesPerPx);
        const int64 c0 = s0 / ScopeBuffer::chunkSize;
        const int64 c1 = jmax (c0 + 1, (s0 + (int64) samplesPerPx) / ScopeBuffer::chunkSize);
        if (c0 < chunks - available || c0 < 0) continue;

        float mn = 0.0f, mx = 0.0f;
        for (int64 c = c0; c < c1 && c < chunks; ++c)
        {
            mn = jmin (mn, sb.mins[(size_t) (c % ScopeBuffer::numChunks)]);
            mx = jmax (mx, sb.maxs[(size_t) (c % ScopeBuffer::numChunks)]);
        }
        const float yt = jlimit (1.0f, h - 1.0f, mid - disp (mx));
        const float yb = jlimit (1.0f, h - 1.0f, mid - disp (mn));
        if (! started) { top.startNewSubPath ((float) px, yt); bottom.startNewSubPath ((float) px, yb); started = true; }
        else           { top.lineTo ((float) px, yt); bottom.lineTo ((float) px, yb); }
    }
    if (started)
    {
        Path fill (top);
        // close along the bottom contour, walking backwards
        Path::Iterator it (bottom);
        std::vector<Point<float>> pts;
        while (it.next()) pts.push_back ({ it.x1, it.y1 });
        for (auto p = pts.rbegin(); p != pts.rend(); ++p) fill.lineTo (*p);
        fill.closeSubPath();
        g.setColour (Pal::wave);
        g.fillPath (fill);
        g.setColour (Pal::waveEdge.withAlpha (0.9f));
        g.strokePath (top, PathStrokeType (1.0f));
        g.strokePath (bottom, PathStrokeType (1.0f));
    }

    // centre line and threshold lines
    g.setColour (Pal::waveEdge.withAlpha (0.85f));
    g.drawHorizontalLine ((int) mid, 0.0f, w);
    g.setColour (Pal::thrLine);
    g.drawHorizontalLine ((int) (mid - thr), 0.0f, w);
    g.drawHorizontalLine ((int) (mid + thr), 0.0f, w);

    // ---- accepted-hit markers ----
    for (int64 k = firstHit; k < hw; ++k)
    {
        const auto hit = sb.hits[(size_t) (k % (int64) sb.hits.size())];
        const float x = xOf (hit.sample);
        if (x < -8 || x > w + 8) continue;

        if (hit.status != 0)
        {
            g.setColour (Pal::waveEdge.withAlpha (0.25f));
            const float d[] = { 2.0f, 3.0f };
            g.drawDashedLine ({ x, mid - thr, x, mid + thr }, d, 2, 1.0f);
            continue;
        }

        const auto col = focusOn ? Pal::focusColour (hit.colour) : Pal::hit;
        const float e = extentOf (hit);
        g.setColour (col);
        g.drawLine (x, mid - e, x, mid + e, 1.5f);
        const float t = 6.0f;
        Path tri;
        tri.addTriangle (x - t, mid - e - t * 0.9f, x + t, mid - e - t * 0.9f, x, mid - e + 1.0f);   // pointing down
        tri.addTriangle (x - t, mid + e + t * 0.9f, x + t, mid + e + t * 0.9f, x, mid + e - 1.0f);   // pointing up
        g.fillPath (tri);
    }

    // ---- zoom + MIDI connector ----
    g.setColour (Pal::gold.withAlpha (0.85f));
    g.setFont (Pal::font (17.0f));
    g.drawText (String::fromUTF8 ("\xc3\x97") + String (zoom), zoomBox(), Justification::centred);

    const int mf = proc.midiFlash.load();
    if (mf != lastMidiFlash) { lastMidiFlash = mf; midiGlow = 1.0f; }
    midiGlow *= 0.8f;
    const bool midiOn = proc.apvts.getRawParameterValue (pid::midiOut)->load() > 0.5f;
    drawDinConnector (g, midiBox(), midiOn ? Colour (0xffb8643c) : Colour (0xff5a3426), midiGlow);

    // ---- FOCUS colour guide ----
    if (focusOn)
    {
        const float pos = proc.apvts.getRawParameterValue (pid::focusPos)->load();
        const float wid = proc.apvts.getRawParameterValue (pid::focusWidth)->load();
        for (int i = 0; i < 140; ++i)
        {
            const float c = (float) i / 139.0f;
            g.setColour (Pal::focusColour (c).withAlpha (std::abs (c - pos) <= wid * 0.5f ? 0.9f : 0.15f));
            g.fillRect (10.0f + (float) i, h - 9.0f, 1.0f, 4.0f);
        }
    }
}
