#include "MatrixView.h"
#include "LookAndFeel.h"

using namespace juce;

MatrixView::MatrixView (PulsoProcessor& p) : proc (p)
{
    startTimerHz (30);
}

Rectangle<float> MatrixView::rangeBar() const     { return getLocalBounds().toFloat().removeFromTop (5.0f); }
Rectangle<float> MatrixView::maskBar() const      { return getLocalBounds().toFloat().withTrimmedTop (6.0f).removeFromTop (4.0f); }
Rectangle<float> MatrixView::gridArea() const     { return getLocalBounds().toFloat().withTrimmedTop (12.0f).withTrimmedBottom (8.0f); }
Rectangle<float> MatrixView::expandHandle() const { return getLocalBounds().toFloat().removeFromBottom (6.0f).withSizeKeepingCentre (50.0f, 6.0f); }

void MatrixView::getDims (int& cols, int& rows) const
{
    cols = 9; rows = 5;                    // empty slot placeholder
    if (expanded) { cols = kMaxVel; rows = kMaxRR; return; }
    if (auto c = proc.getSlotContent (slot))
    {
        cols = rows = 1;
        for (int col = 0; col < kMaxVel; ++col)
            for (int row = 0; row < kMaxRR; ++row)
                if (c->at (col, row).sample != nullptr)
                {
                    cols = jmax (cols, col + 1);
                    rows = jmax (rows, row + 1);
                }
    }
}

int MatrixView::columnAt (float x) const
{
    int cols, rows;
    getDims (cols, rows);
    const auto g = gridArea();
    return jlimit (0, cols - 1, (int) ((x - g.getX()) / (g.getWidth() / (float) cols)));
}

int MatrixView::cellAt (Point<float> p) const
{
    int cols, rows;
    getDims (cols, rows);
    const auto g = gridArea();
    if (! g.contains (p)) return -1;
    const int col = columnAt (p.x);
    const int row = jlimit (0, rows - 1, (int) ((p.y - g.getY()) / (g.getHeight() / (float) rows)));
    return SlotContent::index (col, row);
}

void MatrixView::setIntParam (const String& id, int value)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) value));
        prm->endChangeGesture();
    }
}

void MatrixView::timerCallback()
{
    const int f = proc.slotFlash[(size_t) slot].load();
    if (f != lastFlash)
    {
        lastFlash = f;
        flash = 1.0f;
        flashCell = proc.lastCell[(size_t) slot].load();
    }
    flash *= 0.8f;
    repaint();
}

static Colour columnColour (int col, int cols)
{
    if (col == 0) return Colour (0xff968760);                          // softest layer: gold
    const float t = cols > 2 ? (float) (col - 1) / (float) (cols - 2) : 1.0f;
    return Colour (0xff7a4a3c).interpolatedWith (Colour (0xff6a2424), t); // brown -> deep red
}

void MatrixView::paint (Graphics& g)
{
    g.fillAll (Colours::black);

    auto content = proc.getSlotContent (slot);
    int cols, rows;
    getDims (cols, rows);
    const int lo = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeLo"))->load() - 1;
    const int hi = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeHi"))->load() - 1;
    const int rlo = jmin (lo, hi), rhi = jmax (lo, hi);
    const uint16 mask = proc.getColumnMask (slot);
    const int last = proc.lastCell[(size_t) slot].load();

    const auto grid = gridArea();
    const float cw = grid.getWidth() / (float) cols, ch = grid.getHeight() / (float) rows;

    for (int c = 0; c < cols; ++c)
    {
        const float x = grid.getX() + cw * (float) c;
        const bool inRange = c >= rlo && c <= rhi;
        const bool on = (mask >> c) & 1;

        // column selection line
        g.setColour (on ? Pal::redDim.brighter (0.3f) : Colour (0xff2a1a18));
        g.fillRect (x + 2.0f, maskBar().getY(), cw - 4.0f, 2.0f);

        // range handles (gold ticks at the first / last playable column)
        if (c == rlo || c == jmin (rhi, cols - 1))
        {
            g.setColour (Pal::gold.withAlpha (content != nullptr ? 0.8f : 0.3f));
            Path tri;
            const float tx = c == rlo ? x + 3.0f : x + cw - 3.0f;
            tri.addTriangle (tx - 3.5f, 0.0f, tx + 3.5f, 0.0f, tx, 4.5f);
            g.fillPath (tri);
        }

        for (int r = 0; r < rows; ++r)
        {
            const int idx = SlotContent::index (c, r);
            auto rect = Rectangle<float> (x, grid.getY() + ch * (float) r, cw, ch).reduced (jmin (3.0f, cw * 0.08f), jmin (2.5f, ch * 0.12f));
            const Cell* cell = content != nullptr ? &content->cells[(size_t) idx] : nullptr;
            const auto base = columnColour (c, cols);
            const float alpha = (inRange && on) ? 1.0f : 0.35f;

            if (cell == nullptr || cell->sample == nullptr)
            {
                g.setColour (Colour (0xff0d0b0a));
                g.fillRoundedRectangle (rect, 2.0f);
                g.setColour (Colour (0xff1f1a17));
                g.drawRoundedRectangle (rect, 2.0f, 1.0f);
                continue;
            }

            if (cell->sample->missing)
            {
                g.setColour (Pal::redDim.withAlpha (0.6f));
                g.fillRoundedRectangle (rect, 2.0f);
                g.setColour (Pal::red);
                g.setFont (Pal::font (jmin (ch, cw) * 0.75f, true));
                g.drawText ("?", rect, Justification::centred);
                continue;
            }

            if (cell->disabled)
            {
                g.setColour (base.withAlpha (0.5f * alpha));
                g.drawRoundedRectangle (rect, 2.0f, 1.0f);
                continue;
            }

            // soft glow + body + lighter border
            g.setColour (base.withAlpha (0.25f * alpha));
            g.fillRoundedRectangle (rect.expanded (1.5f), 3.0f);
            g.setColour (base.withAlpha (alpha));
            g.fillRoundedRectangle (rect, 2.0f);
            g.setColour (base.brighter (0.45f).withAlpha (0.8f * alpha));
            g.drawRoundedRectangle (rect, 2.0f, 1.0f);

            if (idx == last)
            {
                g.setColour (Colours::white.withAlpha (0.28f));
                g.fillRoundedRectangle (rect, 2.0f);
                g.setColour (Colours::white.withAlpha (0.85f));
                g.drawRoundedRectangle (rect, 2.0f, 1.2f);
            }
            if (idx == flashCell && flash > 0.02f)
            {
                g.setColour (Colours::white.withAlpha (0.6f * flash));
                g.fillRoundedRectangle (rect, 2.0f);
            }
            if (idx == dragTarget && dragFrom >= 0 && dragged)
            {
                g.setColour (Pal::gold);
                g.drawRoundedRectangle (rect.expanded (1.0f), 2.0f, 1.5f);
            }
        }
    }

    // expand handle
    g.setColour (expanded ? Pal::gold.withAlpha (0.7f) : Pal::goldDim.withAlpha (0.5f));
    g.fillRect (expandHandle().withSizeKeepingCentre (50.0f, 1.5f));

    if (content == nullptr || proc.isLoading (slot))
    {
        g.setColour (Colours::black.withAlpha (0.55f));
        g.fillRect (grid);
        g.setColour (Pal::goldDim);
        g.setFont (Pal::font (13.0f, true));
        g.drawFittedText (proc.isLoading (slot) ? "LOADING..." : "DROP WAV / FOLDER HERE",
                          grid.toNearestInt(), Justification::centred, 1);
    }

    if (dragHover)
    {
        g.setColour (Pal::gold);
        g.drawRect (getLocalBounds().toFloat(), 1.5f);
    }
}

void MatrixView::mouseDown (const MouseEvent& e)
{
    dragged = false;
    dragFrom = dragTarget = -1;
    draggingRange = 0;
    paintMaskValue = -1;

    if (expandHandle().expanded (0, 2).contains (e.position))
    {
        expanded = ! expanded;
        repaint();
        return;
    }

    if (e.mods.isAltDown() && gridArea().contains (e.position))
    {
        proc.clearSlot (slot);
        return;
    }

    if (rangeBar().expanded (0, 1).contains (e.position))
    {
        int cols, rows;
        getDims (cols, rows);
        const auto grid = gridArea();
        const float cw = grid.getWidth() / (float) cols;
        const int lo = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeLo"))->load() - 1;
        const int hi = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeHi"))->load() - 1;
        const float xLo = grid.getX() + cw * (float) lo, xHi = grid.getX() + cw * (float) (jmin (hi, cols - 1) + 1);
        draggingRange = std::abs (e.position.x - xLo) <= std::abs (e.position.x - xHi) ? 1 : 2;
        mouseDrag (e);
        return;
    }

    if (maskBar().contains (e.position))
    {
        const int c = columnAt (e.position.x);
        const uint16 m = proc.getColumnMask (slot);
        paintMaskValue = ((m >> c) & 1) ? 0 : 1;
        mouseDrag (e);
        return;
    }

    const int cell = cellAt (e.position);
    auto content = proc.getSlotContent (slot);
    if (cell >= 0 && content != nullptr && content->cells[(size_t) cell].sample != nullptr)
        dragFrom = cell;
}

void MatrixView::mouseDrag (const MouseEvent& e)
{
    if (draggingRange != 0)
    {
        const int c = columnAt (e.position.x) + 1;
        const int lo = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeLo"))->load();
        const int hi = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeHi"))->load();
        if (draggingRange == 1) setIntParam (pid::slot (slot, "rangeLo"), jmin (c, hi));
        else                    setIntParam (pid::slot (slot, "rangeHi"), jmax (c, lo));
        return;
    }

    if (paintMaskValue >= 0)
    {
        const int c = columnAt (e.position.x);
        uint16 m = proc.getColumnMask (slot);
        m = paintMaskValue ? (uint16) (m | (1 << c)) : (uint16) (m & ~(1 << c));
        proc.setColumnMask (slot, m);
        return;
    }

    if (dragFrom >= 0 && e.getDistanceFromDragStart() > 4)
    {
        dragged = true;
        dragTarget = cellAt (e.position);
    }
}

void MatrixView::mouseUp (const MouseEvent& e)
{
    if (dragFrom >= 0)
    {
        if (dragged && dragTarget >= 0 && dragTarget != dragFrom)
            proc.moveCell (slot, dragFrom, dragTarget, e.mods.isCommandDown() || e.mods.isCtrlDown());
        else if (! dragged)
            proc.audition (slot, dragFrom);
    }
    dragFrom = dragTarget = -1;
    draggingRange = 0;
    paintMaskValue = -1;
    dragged = false;
}

void MatrixView::mouseDoubleClick (const MouseEvent& e)
{
    const int cell = cellAt (e.position);
    if (cell >= 0) proc.toggleCellDisabled (slot, cell);
}

void MatrixView::mouseMove (const MouseEvent& e)
{
    hoverCell = cellAt (e.position);
}

String MatrixView::getTooltip()
{
    auto content = proc.getSlotContent (slot);
    if (content != nullptr && hoverCell >= 0)
    {
        const auto& cell = content->cells[(size_t) hoverCell];
        if (cell.sample != nullptr)
            return "V" + String (hoverCell / kMaxRR + 1) + " RR" + String (hoverCell % kMaxRR + 1) + ": "
                   + cell.sample->file.getFileName()
                   + (cell.sample->missing ? "  (MISSING - use LOCATE)" : "")
                   + (cell.disabled ? "  (disabled)" : "");
    }
    return "Matrix: columns = velocity layers (soft -> hard), rows = round robins. Click to audition, drag to move "
           "(Cmd/Ctrl copies), double-click to disable, Alt-click clears the slot. Drop files or folders here.";
}

bool MatrixView::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (File (f).isDirectory() || SampleLibrary::isSupportedAudioFile (File (f)))
            return true;
    return false;
}

void MatrixView::filesDropped (const StringArray& files, int, int)
{
    dragHover = false;
    Array<File> list;
    for (auto& path : files)
    {
        const File f (path);
        if (f.isDirectory())
            for (auto& child : f.findChildFiles (File::findFiles, true))
            {
                if (SampleLibrary::isSupportedAudioFile (child)) list.add (child);
            }
        else if (SampleLibrary::isSupportedAudioFile (f))
            list.add (f);
    }
    list.sort();
    if (! list.isEmpty())
        proc.loadFilesAsync (slot, list);
}
