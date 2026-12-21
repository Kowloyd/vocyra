#include "PitchEditor.h"
#include "../DSP/Scales.h"

namespace vocyra::ui
{
namespace
{
    constexpr float kKeysW = 92.0f, kRulerH = 24.0f;
    constexpr int kLivePoints = 300;     // 10 s at 30 Hz
    bool isBlack (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
}

PitchEditor::PitchEditor (VocyraProcessor& p) : proc (p), model (p.noteEditor)
{
    setWantsKeyboardFocus (true);
    model.addChangeListener (this);
    live.resize ((size_t) kLivePoints);
    notes = model.notes();
    fitView();
    startTimerHz (30);
}

PitchEditor::~PitchEditor() { model.removeChangeListener (this); }

void PitchEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    const bool hadNotes = ! notes.empty();
    notes = model.notes();
    if (! hadNotes && ! notes.empty()) fitView();
    repaint();
}

void PitchEditor::fitView()
{
    if (notes.empty()) { viewStart = 0.0; viewLen = 8.0; return; }
    float lo = 127.0f, hi = 0.0f;
    for (const auto& n : notes) { lo = juce::jmin (lo, n.targetPitch()); hi = juce::jmax (hi, n.targetPitch()); }
    const float mid = 0.5f * (lo + hi), span = juce::jmax (28.0f, hi - lo + 8.0f);
    pitchLo = mid - span * 0.5f; pitchHi = mid + span * 0.5f;
    viewStart = juce::jmax (0.0, notes.front().start - 0.3);
    viewLen = juce::jlimit (2.0, 60.0, notes.back().end - viewStart + 0.5);
}

void PitchEditor::timerCallback()
{
    // live history
    const float det = proc.voice.voiced ? proc.voice.detectedMidi.load() : 0.0f;
    const float tgt = proc.voice.voiced ? proc.voice.targetMidi.load() : 0.0f;
    live[(size_t) liveWrite] = { det, tgt, proc.voice.inputLevel.load() };
    liveWrite = (liveWrite + 1) % kLivePoints;

    const float pc = model.playbackPositionSec.load();
    if (std::abs (pc - playCursor) > 0.001f) playCursor = pc;
    if (proc.midiLearn.learnedFlag.exchange (false)) if (auto* top = getTopLevelComponent()) top->repaint();
    repaint();
}

void PitchEditor::resized() {}

juce::Rectangle<float> PitchEditor::roll() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (kKeysW).withTrimmedTop (kRulerH);
}
float PitchEditor::yForPitch (float m) const  { auto r = roll(); return r.getBottom() - (m - pitchLo) / (pitchHi - pitchLo) * r.getHeight(); }
float PitchEditor::pitchForY (float y) const  { auto r = roll(); return pitchLo + (r.getBottom() - y) / r.getHeight() * (pitchHi - pitchLo); }
float PitchEditor::xForTime (double s) const  { auto r = roll(); return r.getX() + (float) ((s - viewStart) / viewLen) * r.getWidth(); }
double PitchEditor::timeForX (float x) const  { auto r = roll(); return viewStart + (double) ((x - r.getX()) / r.getWidth()) * viewLen; }

// ============================================================================ painting
void PitchEditor::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xffe9e5df));
    g.fillRoundedRectangle (b, 6.0f);

    drawGrid (g, roll());
    drawWaveform (g, roll());
    if (model.hasAudio() && ! notes.empty()) drawNotes (g);
    else drawLive (g);
    drawKeyboard (g, b.withWidth (kKeysW).withTrimmedTop (kRulerH));

    // ruler
    auto ruler = b.withHeight (kRulerH).withTrimmedLeft (kKeysW);
    g.setColour (juce::Colour (0xffd9d4cd));
    g.fillRect (ruler);
    const double bpm = proc.hostBpm.load();
    const double barSec = 4.0 * 60.0 / juce::jmax (20.0, bpm);
    const double origin = model.hasAudio() ? model.hostStart() : 0.0;
    g.setFont (font (13.0f, false));
    for (int bar = (int) std::floor ((viewStart + origin) / barSec); ; ++bar)
    {
        const double t = bar * barSec - origin;
        const float x = xForTime (t);
        if (x > ruler.getRight()) break;
        if (x < ruler.getX() - 1.0f) continue;
        g.setColour (colours::gridStrong);
        g.drawVerticalLine ((int) x, ruler.getY(), b.getBottom());
        g.setColour (colours::text.withAlpha (0.8f));
        g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 6.0f, ruler.getY(), 40.0f, kRulerH), juce::Justification::centredLeft);
    }

    if (playCursor >= 0.0f && model.hasAudio())
    {
        const float x = xForTime (playCursor);
        if (x >= roll().getX() && x <= roll().getRight())
        {
            g.setColour (colours::amber);
            g.drawVerticalLine ((int) x, ruler.getY(), b.getBottom());
        }
    }
    if (marqueeActive)
    {
        g.setColour (colours::amber.withAlpha (0.12f));
        g.fillRect (marquee);
        g.setColour (colours::amber.withAlpha (0.7f));
        g.drawRect (marquee, 1.0f);
    }
    if (model.isBusy())
    {
        g.setColour (colours::textMuted);
        g.setFont (font (12.0f, true, 0.08f));
        g.drawText ("ANALYSING / RENDERING...", roll().reduced (10.0f).removeFromTop (18.0f), juce::Justification::topRight);
    }
    if (model.missingAsset.isNotEmpty())
    {
        g.setColour (juce::Colour (0xffb5532a));
        g.setFont (font (12.5f, true));
        g.drawText ("Missing take audio: " + juce::File (model.missingAsset).getFileName() + "  (edits kept, re-import the take)",
                    roll().reduced (10.0f).removeFromBottom (18.0f), juce::Justification::bottomLeft);
    }
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
}

void PitchEditor::drawKeyboard (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.saveState();
    g.reduceClipRegion (r.toNearestInt());
    g.setColour (colours::whiteKey);
    g.fillRect (r);
    const int lo = (int) std::floor (pitchLo), hi = (int) std::ceil (pitchHi);
    for (int n = lo; n <= hi; ++n)
    {
        const float y0 = yForPitch ((float) n + 0.5f), y1 = yForPitch ((float) n - 0.5f);
        if (isBlack (n))
        {
            g.setColour (colours::blackKey);
            g.fillRoundedRectangle (r.getX(), y0 + 1.0f, r.getWidth() * 0.62f, y1 - y0 - 2.0f, 2.0f);
        }
        else
        {
            const int pc = n % 12;
            if (pc == 4 || pc == 11)   // E/F and B/C boundaries
            {
                g.setColour (colours::gridStrong);
                g.drawHorizontalLine ((int) y0, r.getX(), r.getRight());
            }
        }
        if (n % 12 == 0)
        {
            g.setColour (colours::text);
            g.setFont (font (15.0f, true));
            g.drawText ("C" + juce::String (n / 12 - 1), juce::Rectangle<float> (r.getX() + r.getWidth() * 0.6f, (y0 + y1) * 0.5f - 10.0f, r.getWidth() * 0.38f, 20.0f),
                        juce::Justification::centredLeft);
        }
    }
    g.setColour (colours::gridStrong);
    g.drawVerticalLine ((int) r.getRight() - 1, r.getY(), r.getBottom());
    g.restoreState();
}

void PitchEditor::drawGrid (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (juce::Colour (0xffedeae5));
    g.fillRect (r);
    const int key = proc.params.idx (proc.params.h ("vp_key"));
    const uint16_t mask = dsp::scaleMask (proc.params.idx (proc.params.h ("vp_scale")), proc.params.idx (proc.params.h ("vp_customMask")));
    for (int n = (int) std::floor (pitchLo); n <= (int) std::ceil (pitchHi); ++n)
    {
        const float y0 = yForPitch ((float) n + 0.5f), y1 = yForPitch ((float) n - 0.5f);
        if (! dsp::inScale (n, key, mask) || isBlack (n))
        {
            g.setColour (juce::Colour (0xffe3dfd9).withAlpha (dsp::inScale (n, key, mask) ? 0.5f : 1.0f));
            g.fillRect (r.getX(), y0, r.getWidth(), y1 - y0);
        }
        g.setColour (colours::grid.withAlpha (0.8f));
        g.drawHorizontalLine ((int) y1, r.getX(), r.getRight());
    }
    // beat lines
    const double bpm = proc.hostBpm.load();
    const double beat = 60.0 / juce::jmax (20.0, bpm);
    const double origin = model.hasAudio() ? model.hostStart() : 0.0;
    g.setColour (colours::grid);
    for (double t = std::floor ((viewStart + origin) / beat) * beat - origin; t < viewStart + viewLen; t += beat)
        g.drawVerticalLine ((int) xForTime (t), r.getY(), r.getBottom());
}

void PitchEditor::drawWaveform (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float mid = r.getCentreY() + r.getHeight() * 0.02f, amp = r.getHeight() * 0.32f;
    juce::Path p;
    if (model.hasAudio() && model.analysis().valid)
    {
        const auto& ov = model.analysis().overview;
        const double hopSec = (double) editor::kHop / model.analysis().sampleRate;
        const int step = juce::jmax (1, (int) (viewLen / hopSec / r.getWidth()));
        std::vector<juce::Point<float>> top, bot;
        for (float x = r.getX(); x < r.getRight(); x += 1.5f)
        {
            const int i = (int) (timeForX (x) / hopSec);
            float mx = 0.0f;
            for (int k = i; k < i + step && k < (int) ov.size(); ++k) if (k >= 0) mx = juce::jmax (mx, juce::jmax (-ov[(size_t) k].first, ov[(size_t) k].second));
            const float a = std::sqrt (juce::jmin (1.0f, mx * 1.4f)) * amp;
            top.push_back ({ x, mid - a }); bot.push_back ({ x, mid + a });
        }
        if (top.empty()) return;
        p.startNewSubPath (top.front());
        for (auto& pt : top) p.lineTo (pt);
        for (auto it = bot.rbegin(); it != bot.rend(); ++it) p.lineTo (*it);
        p.closeSubPath();
    }
    else
    {
        p.startNewSubPath (r.getX(), mid);
        for (int i = 0; i < kLivePoints; ++i)
        {
            const auto& lp = live[(size_t) ((liveWrite + i) % kLivePoints)];
            const float x = r.getX() + (float) i / (float) (kLivePoints - 1) * r.getWidth();
            p.lineTo (x, mid - std::sqrt (juce::jmin (1.0f, lp.level * 2.0f)) * amp);
        }
        for (int i = kLivePoints - 1; i >= 0; --i)
        {
            const auto& lp = live[(size_t) ((liveWrite + i) % kLivePoints)];
            const float x = r.getX() + (float) i / (float) (kLivePoints - 1) * r.getWidth();
            p.lineTo (x, mid + std::sqrt (juce::jmin (1.0f, lp.level * 2.0f)) * amp);
        }
        p.closeSubPath();
    }
    g.setColour (juce::Colour (0xff8f8a84).withAlpha (0.32f));
    g.fillPath (p);
}

void PitchEditor::drawBlob (juce::Graphics& g, juce::Rectangle<float> r, bool sel, bool muted)
{
    if (muted)
    {
        g.setColour (colours::textFaint.withAlpha (0.35f));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        return;
    }
    // glow
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (colours::amber.withAlpha ((sel ? 0.16f : 0.09f) * (float) (4 - i) / 3.0f));
        g.fillRoundedRectangle (r.expanded ((float) i * 2.2f), 4.0f + (float) i);
    }
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff9d3a3).withAlpha (sel ? 0.95f : 0.82f), r.getX(), r.getY(),
                                             juce::Colour (0xfff2ad62).withAlpha (sel ? 0.9f : 0.7f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (colours::amber.withAlpha (sel ? 1.0f : 0.75f));
    g.drawRoundedRectangle (r, 3.0f, sel ? 1.6f : 1.0f);
}

float PitchEditor::displayPitchAt (const editor::Note& n, double t) const
{
    const double srcT = n.srcStart + (t - n.start) / juce::jmax (1.0e-6, n.end - n.start) * (n.srcEnd - n.srcStart);
    const float curve = editor::AudioAnalysis::pitchAt (model.analysis(), srcT);
    if (curve <= 0.0f) return 0.0f;
    const float trend = (float) (n.driftCentsPerSec * (srcT - n.srcStart) * 0.01);
    const float dev = curve - n.origPitch - trend * n.drift;
    return n.targetPitch() + dev * n.modulation;
}

void PitchEditor::drawNotes (juce::Graphics& g)
{
    auto r = roll();
    g.saveState();
    g.reduceClipRegion (r.toNearestInt());
    const float semi = r.getHeight() / (pitchHi - pitchLo);

    for (const auto& n : notes)
    {
        const float x0 = xForTime (n.start), x1 = xForTime (n.end);
        if (x1 < r.getX() || x0 > r.getRight()) continue;
        const float y = yForPitch (n.targetPitch());
        drawBlob (g, { x0, y - semi * 0.62f, juce::jmax (3.0f, x1 - x0), semi * 1.24f }, selected.contains (n.id), n.muted);
    }
    // pitch curve (edited), continuous across adjacent notes
    juce::Path curve;
    bool penDown = false;
    float lastX = 0.0f, lastY = 0.0f;
    for (const auto& n : notes)
    {
        if (n.muted) { penDown = false; continue; }
        const float x0 = juce::jmax (r.getX(), xForTime (n.start)), x1 = juce::jmin (r.getRight(), xForTime (n.end));
        for (float x = x0; x <= x1; x += 1.5f)
        {
            const float pm = displayPitchAt (n, timeForX (x));
            if (pm <= 0.0f) { penDown = false; continue; }
            const float y = yForPitch (pm);
            if (! penDown)
            {
                if (lastX > 0.0f && x - lastX < 14.0f) { curve.startNewSubPath (lastX, lastY); curve.lineTo (x, y); }
                else curve.startNewSubPath (x, y);
                penDown = true;
            }
            else curve.lineTo (x, y);
            lastX = x; lastY = y;
        }
        penDown = false;
    }
    g.setColour (juce::Colour (0xff2a2622));
    g.strokePath (curve, juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // handles at note boundaries
    for (const auto& n : notes)
    {
        if (n.muted) continue;
        for (double t : { n.start + 0.004, n.end - 0.004 })
        {
            const float pm = displayPitchAt (n, t);
            const float x = xForTime (t), y = yForPitch (pm > 0.0f ? pm : n.targetPitch());
            g.setColour (juce::Colours::white);
            g.fillEllipse (x - 3.6f, y - 3.6f, 7.2f, 7.2f);
            g.setColour (juce::Colours::black.withAlpha (0.15f));
            g.drawEllipse (x - 3.6f, y - 3.6f, 7.2f, 7.2f, 0.8f);
        }
    }
    g.restoreState();
}

void PitchEditor::drawLive (juce::Graphics& g)
{
    auto r = roll();
    g.saveState();
    g.reduceClipRegion (r.toNearestInt());
    const float semi = r.getHeight() / (pitchHi - pitchLo);
    auto xAt = [&r] (int i) { return r.getX() + (float) i / (float) (kLivePoints - 1) * r.getWidth(); };

    bool any = false;
    // target blobs: runs of equal targets
    int runStart = -1; float runTarget = 0.0f;
    for (int i = 0; i <= kLivePoints; ++i)
    {
        const float t = i < kLivePoints ? live[(size_t) ((liveWrite + i) % kLivePoints)].target : 0.0f;
        if (runStart >= 0 && (t != runTarget || i == kLivePoints))
        {
            if (i - runStart > 3)
            {
                const float y = yForPitch (runTarget);
                drawBlob (g, { xAt (runStart), y - semi * 0.62f, xAt (i - 1) - xAt (runStart), semi * 1.24f }, false, false);
                any = true;
            }
            runStart = -1;
        }
        if (runStart < 0 && t > 0.0f) { runStart = i; runTarget = t; }
    }
    juce::Path curve; bool pen = false;
    for (int i = 0; i < kLivePoints; ++i)
    {
        const float d = live[(size_t) ((liveWrite + i) % kLivePoints)].detected;
        if (d <= 0.0f) { pen = false; continue; }
        const float x = xAt (i), y = yForPitch (d);
        if (! pen) { curve.startNewSubPath (x, y); pen = true; } else curve.lineTo (x, y);
    }
    g.setColour (juce::Colour (0xff2a2622));
    g.strokePath (curve, juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.restoreState();

    if (! any)
    {
        g.setColour (colours::textMuted);
        g.setFont (font (14.0f, false, 0.03f));
        g.drawFittedText ("Sing or play into VOCYRA to see the live pitch.\nArm TRANSFER on the EDITOR page and start the host to capture a take for note editing.",
                          r.reduced (40.0f).toNearestInt(), juce::Justification::centred, 3);
    }
}

// ============================================================================ interaction
PitchEditor::Hit PitchEditor::hitNote (juce::Point<float> p) const
{
    const float semi = roll().getHeight() / (pitchHi - pitchLo);
    for (auto it = notes.rbegin(); it != notes.rend(); ++it)
    {
        const float x0 = xForTime (it->start), x1 = xForTime (it->end), y = yForPitch (it->targetPitch());
        juce::Rectangle<float> rr (x0, y - semi * 0.7f, x1 - x0, semi * 1.4f);
        if (! rr.expanded (4.0f, 2.0f).contains (p)) continue;
        Hit h; h.id = it->id;
        h.part = p.x < x0 + 6.0f ? Hit::Start : (p.x > x1 - 6.0f ? Hit::End : Hit::Body);
        return h;
    }
    return {};
}

void PitchEditor::mouseMove (const juce::MouseEvent& e)
{
    if (tool != Tool::Select) return;
    const auto h = hitNote (e.position);
    setMouseCursor (h.part == Hit::Start || h.part == Hit::End ? juce::MouseCursor::LeftRightResizeCursor
                    : h.part == Hit::Body ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void PitchEditor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    dragStart = e.position;
    dragPitchAccum = 0.0f; dragTimeAccum = 0.0;
    dragHit = hitNote (e.position);
    marqueeActive = false;
    if (! model.hasAudio()) return;

    if (tool == Tool::Scissors)
    {
        if (dragHit.id >= 0) model.splitNote (dragHit.id, timeForX (e.position.x));
        return;
    }
    if (dragHit.id < 0)
    {
        if (! e.mods.isShiftDown()) selected.clearQuick();
        marqueeActive = true;
        marquee = { e.position, e.position };
    }
    else
    {
        if (e.mods.isShiftDown() || e.mods.isCommandDown())
        {
            if (selected.contains (dragHit.id)) selected.removeFirstMatchingValue (dragHit.id); else selected.add (dragHit.id);
        }
        else if (! selected.contains (dragHit.id)) { selected.clearQuick(); selected.add (dragHit.id); }
        model.beginGesture ("Edit notes");
        dragOrig.clear();
        for (const auto& n : notes) if (selected.contains (n.id)) dragOrig[n.id] = n;
    }
    if (onSelectionChanged) onSelectionChanged();
    repaint();
}

void PitchEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (! model.hasAudio()) return;
    if (marqueeActive)
    {
        marquee = juce::Rectangle<float> (dragStart, e.position);
        selected.clearQuick();
        const float semi = roll().getHeight() / (pitchHi - pitchLo);
        for (const auto& n : notes)
        {
            juce::Rectangle<float> rr (xForTime (n.start), yForPitch (n.targetPitch()) - semi * 0.6f, xForTime (n.end) - xForTime (n.start), semi * 1.2f);
            if (rr.intersects (marquee)) selected.add (n.id);
        }
        if (onSelectionChanged) onSelectionChanged();
        repaint();
        return;
    }
    if (dragHit.id < 0) return;

    const float dy = pitchForY (e.position.y) - pitchForY (dragStart.y);
    const double dt = timeForX (e.position.x) - timeForX (dragStart.x);
    const bool fine = e.mods.isAltDown();

    for (const auto& [id, o] : dragOrig)
    {
        switch (tool)
        {
            case Tool::Select:
                if (dragHit.part == Hit::Body)
                {
                    const float semis = fine ? dy : std::round (dy);
                    model.setNoteValue (id, editor::NoteEditorModel::pOffset, o.pitchOffset + semis);
                    if (std::abs (e.position.x - dragStart.x) > 6.0f || e.mods.isCtrlDown())
                    {
                        model.setNoteValue (id, editor::NoteEditorModel::pStart, juce::jmax (0.0, o.start + dt));
                        model.setNoteValue (id, editor::NoteEditorModel::pEnd, juce::jmax (0.01, o.end + dt));
                    }
                }
                else if (id == dragHit.id)
                {
                    if (dragHit.part == Hit::Start) model.setStartEnd (id, o.start + dt, o.end);
                    else                            model.setStartEnd (id, o.start, o.end + dt);
                }
                break;
            case Tool::Pencil:      // modulation / vibrato amount: up = more, down = flatter
                model.setNoteValue (id, editor::NoteEditorModel::pMod, juce::jlimit (0.0, 2.0, (double) o.modulation + dy * 0.15));
                model.setNoteValue (id, editor::NoteEditorModel::pDrift, juce::jlimit (0.0, 1.0, (double) o.drift - dy * 0.1));
                break;
            case Tool::Transition:  // horizontal drag sets the glide into the note
                model.setNoteValue (id, editor::NoteEditorModel::pTransition, juce::jlimit (0.0, 400.0, (double) o.transitionMs + dt * 1000.0));
                break;
            case Tool::Formant:
                model.setNoteValue (id, editor::NoteEditorModel::pFormant, juce::jlimit (-12.0, 12.0, (double) o.formant + dy));
                break;
            default: break;
        }
    }
    notes = model.notes();
    repaint();
}

void PitchEditor::mouseUp (const juce::MouseEvent&)
{
    marqueeActive = false;
    dragOrig.clear();
    repaint();
}

void PitchEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto h = hitNote (e.position);
    if (h.id < 0) return;
    // snap the note to the nearest scale degree
    model.beginGesture ("Snap to scale");
    const int key = proc.params.idx (proc.params.h ("vp_key"));
    const uint16_t mask = dsp::scaleMask (proc.params.idx (proc.params.h ("vp_scale")), proc.params.idx (proc.params.h ("vp_customMask")));
    model.quantizePitch ({ h.id }, key, mask, 1.0f);
}

void PitchEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        const double anchor = timeForX (e.position.x);
        const double f = std::pow (0.85, w.deltaY * 4.0);
        viewLen = juce::jlimit (0.5, 120.0, viewLen * f);
        viewStart = juce::jmax (0.0, anchor - (anchor - viewStart) * f);
    }
    else if (e.mods.isShiftDown())
    {
        const float d = w.deltaY * 6.0f;
        pitchLo = juce::jlimit (12.0f, 100.0f, pitchLo + d); pitchHi = pitchLo + 28.5f;
    }
    else viewStart = juce::jmax (0.0, viewStart - (w.deltaX != 0.0f ? w.deltaX : w.deltaY) * viewLen * 0.25);
    repaint();
}

bool PitchEditor::keyPressed (const juce::KeyPress& k)
{
    auto& um = model.getUndoManager();
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) { um.undo(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)
        || k == juce::KeyPress ('y', juce::ModifierKeys::commandModifier, 0)) { um.redo(); return true; }
    if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
    {
        selected.clearQuick(); for (const auto& n : notes) selected.add (n.id);
        if (onSelectionChanged) onSelectionChanged();
        repaint(); return true;
    }
    if (selected.isEmpty()) return false;
    if (k.isKeyCode (juce::KeyPress::deleteKey) || k.isKeyCode (juce::KeyPress::backspaceKey))
    {
        model.beginGesture ("Delete notes"); model.deleteNotes (selected); return true;
    }
    if (k.isKeyCode (juce::KeyPress::upKey) || k.isKeyCode (juce::KeyPress::downKey))
    {
        model.beginGesture ("Transpose");
        model.offsetPitch (selected, (k.isKeyCode (juce::KeyPress::upKey) ? 1.0f : -1.0f) * (k.getModifiers().isShiftDown() ? 12.0f : 1.0f));
        return true;
    }
    if (k.getTextCharacter() == 'q')
    {
        model.beginGesture ("Quantize pitch");
        const int key = proc.params.idx (proc.params.h ("vp_key"));
        const uint16_t mask = dsp::scaleMask (proc.params.idx (proc.params.h ("vp_scale")), proc.params.idx (proc.params.h ("vp_customMask")));
        model.quantizePitch (selected, key, mask, proc.params.get (proc.params.h ("vp_strength")) * 0.01f);
        return true;
    }
    return false;
}
}
