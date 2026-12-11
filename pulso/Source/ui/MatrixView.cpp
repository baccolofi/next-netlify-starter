#include "MatrixView.h"
#include "LookAndFeel.h"

using namespace juce;

MatrixView::MatrixView (PulsoProcessor& p) : proc (p)
{
    startTimerHz (30);
}

Rectangle<float> MatrixView::rangeBar() const { return getLocalBounds().toFloat().removeFromTop (9.0f); }
Rectangle<float> MatrixView::maskBar() const  { return getLocalBounds().toFloat().withTrimmedTop (11.0f).removeFromTop (8.0f); }
Rectangle<float> MatrixView::gridArea() const { return getLocalBounds().toFloat().withTrimmedTop (22.0f); }

int MatrixView::columnAt (float x) const
{
    const auto g = gridArea();
    return jlimit (0, kMaxVel - 1, (int) ((x - g.getX()) / (g.getWidth() / kMaxVel)));
}

int MatrixView::cellAt (Point<float> p) const
{
    const auto g = gridArea();
    if (! g.contains (p)) return -1;
    const int col = columnAt (p.x);
    const int row = jlimit (0, kMaxRR - 1, (int) ((p.y - g.getY()) / (g.getHeight() / kMaxRR)));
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
    flash *= 0.82f;
    repaint();
}

void MatrixView::paint (Graphics& g)
{
    auto content = proc.getSlotContent (slot);
    const int lo = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeLo"))->load() - 1;
    const int hi = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeHi"))->load() - 1;
    const int rlo = jmin (lo, hi), rhi = jmax (lo, hi);
    const uint16 mask = proc.getColumnMask (slot);

    const auto grid = gridArea();
    const float cw = grid.getWidth() / kMaxVel, ch = grid.getHeight() / kMaxRR;

    // range bar
    auto rb = rangeBar();
    g.setColour (Pal::bg);
    g.fillRoundedRectangle (rb, 2.0f);
    g.setColour (Pal::accent.withAlpha (0.5f));
    g.fillRoundedRectangle (rb.withX (grid.getX() + cw * (float) rlo).withWidth (cw * (float) (rhi - rlo + 1)).reduced (1.0f, 2.0f), 2.0f);
    g.setColour (Pal::accent);
    g.fillRect (grid.getX() + cw * (float) rlo, rb.getY(), 2.0f, rb.getHeight());
    g.fillRect (grid.getX() + cw * (float) (rhi + 1) - 2.0f, rb.getY(), 2.0f, rb.getHeight());

    // column strip
    auto mb = maskBar();
    for (int c = 0; c < kMaxVel; ++c)
    {
        const bool on = (mask >> c) & 1;
        auto r = Rectangle<float> (grid.getX() + cw * (float) c, mb.getY(), cw, mb.getHeight()).reduced (1.0f, 0.0f);
        g.setColour (on ? Pal::text.withAlpha (0.55f) : Pal::line);
        g.fillRect (r);
    }

    // cells
    for (int c = 0; c < kMaxVel; ++c)
    {
        const bool colActive = ((mask >> c) & 1) && c >= rlo && c <= rhi;
        const auto colColour = Pal::accent.interpolatedWith (Pal::hit, (float) c / (kMaxVel - 1));
        for (int r = 0; r < kMaxRR; ++r)
        {
            const int idx = SlotContent::index (c, r);
            auto rect = Rectangle<float> (grid.getX() + cw * (float) c, grid.getY() + ch * (float) r, cw, ch).reduced (1.0f);
            const Cell* cell = content != nullptr ? &content->cells[(size_t) idx] : nullptr;

            if (cell == nullptr || cell->sample == nullptr)
            {
                g.setColour (Pal::bg);
                g.fillRect (rect);
            }
            else if (cell->sample->missing)
            {
                g.setColour (Pal::reject.withAlpha (0.35f));
                g.fillRect (rect);
                g.setColour (Pal::reject);
                g.setFont (Pal::font (jmin (ch, cw) * 0.8f, true));
                g.drawText ("?", rect, Justification::centred);
            }
            else if (cell->disabled)
            {
                g.setColour (colColour.withAlpha (0.4f));
                g.drawRect (rect, 1.0f);
            }
            else
            {
                g.setColour (colColour.withAlpha (colActive ? 0.85f : 0.22f));
                g.fillRect (rect);
            }

            if (idx == flashCell && flash > 0.02f)
            {
                g.setColour (Colours::white.withAlpha (flash));
                g.fillRect (rect);
            }
            if (idx == dragTarget && dragFrom >= 0 && dragged)
            {
                g.setColour (Pal::text);
                g.drawRect (rect.expanded (1.0f), 1.5f);
            }
        }
    }

    if (content == nullptr)
    {
        g.setColour (Pal::dim);
        g.setFont (Pal::font (12.0f));
        g.drawFittedText (proc.isLoading (slot) ? "loading..." : "drop samples / folder\nor use SAMPLES",
                          grid.toNearestInt(), Justification::centred, 2);
    }
    else if (proc.isLoading (slot))
    {
        g.setColour (Pal::bg.withAlpha (0.7f));
        g.fillRect (grid);
        g.setColour (Pal::text);
        g.drawText ("loading...", grid, Justification::centred);
    }

    if (dragHover)
    {
        g.setColour (Pal::accent);
        g.drawRect (getLocalBounds().toFloat(), 2.0f);
    }
}

void MatrixView::mouseDown (const MouseEvent& e)
{
    dragged = false;
    dragFrom = dragTarget = -1;
    draggingRange = 0;
    paintMaskValue = -1;

    if (e.mods.isAltDown() && gridArea().contains (e.position))
    {
        proc.clearSlot (slot);
        return;
    }

    if (rangeBar().contains (e.position))
    {
        const auto grid = gridArea();
        const float cw = grid.getWidth() / kMaxVel;
        const int lo = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeLo"))->load() - 1;
        const int hi = (int) proc.apvts.getRawParameterValue (pid::slot (slot, "rangeHi"))->load() - 1;
        const float xLo = grid.getX() + cw * (float) lo, xHi = grid.getX() + cw * (float) (hi + 1);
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
