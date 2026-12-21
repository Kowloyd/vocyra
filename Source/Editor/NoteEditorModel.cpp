#include "NoteEditorModel.h"
#include "../DSP/Scales.h"

namespace vocyra::editor
{
const juce::Identifier NoteEditorModel::nNote { "N" }, NoteEditorModel::pStart { "start" }, NoteEditorModel::pEnd { "end" },
    NoteEditorModel::pSrcStart { "srcStart" }, NoteEditorModel::pSrcEnd { "srcEnd" }, NoteEditorModel::pPitch { "pitch" },
    NoteEditorModel::pOffset { "offset" }, NoteEditorModel::pDrift { "drift" }, NoteEditorModel::pMod { "mod" },
    NoteEditorModel::pFormant { "formant" }, NoteEditorModel::pTransition { "transition" }, NoteEditorModel::pGain { "gain" },
    NoteEditorModel::pMuted { "muted" }, NoteEditorModel::pId { "id" }, NoteEditorModel::pVibC { "vibC" },
    NoteEditorModel::pVibHz { "vibHz" }, NoteEditorModel::pDriftCps { "driftCps" }, NoteEditorModel::pFormHz { "formHz" };

namespace { constexpr double kMaxCaptureSeconds = 240.0; }

NoteEditorModel::NoteEditorModel()
{
    tree.addListener (this);
    startTimerHz (30);
}

NoteEditorModel::~NoteEditorModel()
{
    stopTimer();
    cancel = true;
    pool.removeAllJobs (true, 4000);
    tree.removeListener (this);
}

// ============================================================================ audio thread
void NoteEditorModel::prepare (double sr)
{
    sampleRate = sr;
    const size_t needed = (size_t) (kMaxCaptureSeconds * sr);
    if (captureBuf.size() < needed) captureBuf.assign (needed, 0.0f);   // called from prepareToPlay, not the audio callback
}

void NoteEditorModel::captureBlock (const float* mono, int n, bool hostPlaying, double hostSeconds) noexcept
{
    if (captureReady.load()) return;
    const int have = capturedSamples.load (std::memory_order_relaxed);
    if (! armed.load (std::memory_order_relaxed))
    {
        if (have > 0) captureReady.store (true);
        return;
    }
    if (! hostPlaying || captureBuf.empty()) return;
    if (have == 0) captureHostStart.store (hostSeconds);
    const int room = (int) captureBuf.size() - have;
    const int k = juce::jmin (room, n);
    std::copy (mono, mono + k, captureBuf.begin() + have);
    capturedSamples.store (have + k, std::memory_order_release);
}

bool NoteEditorModel::playbackBlock (float* out, int n, bool hostPlaying, double hostSeconds, bool orig) const noexcept
{
    const auto* r = rendered.get();
    if (r == nullptr || ! hostPlaying) return false;
    const auto& buf = orig ? r->original : r->edited;
    const int len = buf.getNumSamples();
    if (len == 0) return false;
    const double ratio = r->sampleRate / sampleRate;
    const double pos0 = (hostSeconds - r->hostStartSeconds) * r->sampleRate;
    const float* d = buf.getReadPointer (0);
    for (int i = 0; i < n; ++i)
    {
        const double p = pos0 + i * ratio;
        const int ip = (int) std::floor (p);
        if (ip < 0 || ip + 1 >= len) { out[i] = 0.0f; continue; }
        const float f = (float) (p - ip);
        out[i] = d[ip] + f * (d[ip + 1] - d[ip]);
    }
    playbackPositionSec.store ((float) (pos0 / r->sampleRate));
    return pos0 < len && pos0 + n * ratio > 0.0;
}

// ============================================================================ message thread
void NoteEditorModel::setArmed (bool shouldCapture)
{
    if (shouldCapture && ! captureReady.load()) capturedSamples.store (0);
    armed.store (shouldCapture);
    sendChangeMessage();
}

bool NoteEditorModel::importAudioFile (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr) return false;
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (kMaxCaptureSeconds * reader->sampleRate));
    juce::AudioBuffer<float> tmp ((int) reader->numChannels, len);
    reader->read (&tmp, 0, len, 0, true, true);

    cancel = true; pool.removeAllJobs (true, 4000); cancel = false;
    original.setSize (1, len);
    original.clear();
    for (int c = 0; c < tmp.getNumChannels(); ++c) original.addFrom (0, 0, tmp, c, 0, len, 1.0f / (float) tmp.getNumChannels());
    srcRate = reader->sampleRate;
    hostStartSec = 0.0;
    takeId = juce::Uuid().toString();
    saveTake();
    startAnalysis (false);
    return true;
}

juce::File NoteEditorModel::cacheFileFor (const juce::String& uuid) const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("VOCYRA").getChildFile ("Takes").getChildFile (uuid + ".flac");
}

void NoteEditorModel::saveTake()
{
    takeFile = cacheFileFor (takeId);
    takeFile.getParentDirectory().createDirectory();
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::FileOutputStream> os (takeFile.createOutputStream());
    if (os == nullptr) return;
    // 24-bit FLAC is lossless for the editing workflow; JUCE's writer handles the float->int conversion
    std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os.get(), srcRate, 1, 24, {}, 0));
    if (w == nullptr) return;
    os.release();
    w->writeFromAudioSampleBuffer (original, 0, original.getNumSamples());
}

void NoteEditorModel::startAnalysis (bool keepNotes)
{
    keepNotesOnAnalysis = keepNotes;
    busy = true;
    auto src = std::make_shared<juce::AudioBuffer<float>> (original);
    const double rate = srcRate;
    pool.addJob ([this, src, rate]
    {
        auto a = std::make_unique<Analysis> (AudioAnalysis::run (src->getReadPointer (0), src->getNumSamples(), rate, cancel));
        const juce::ScopedLock sl (pendingLock);
        pendingAnalysis = std::move (a);
    });
    sendChangeMessage();
}

void NoteEditorModel::startRender()
{
    if (! current.valid || original.getNumSamples() == 0) return;
    renderDirty = false;
    busy = true;
    auto src = std::make_shared<juce::AudioBuffer<float>> (original);
    auto ns = notes();
    auto an = std::make_shared<Analysis> (current);
    const double hs = hostStartSec, rate = srcRate;
    const float timing = timingStrength.load();
    pool.addJob ([this, src, ns, an, hs, rate, timing]
    {
        auto r = std::make_unique<RenderedAudio>();
        OfflineRenderer::Settings s;
        s.timingStrength = timing;
        OfflineRenderer::render (src->getReadPointer (0), src->getNumSamples(), *an, ns, s, r->edited, cancel);
        r->original = *src;
        r->sampleRate = rate;
        r->hostStartSeconds = hs;
        const juce::ScopedLock sl (pendingLock);
        pendingRender = std::move (r);
    });
}

void NoteEditorModel::timerCallback()
{
    // capture finished on the audio thread
    if (captureReady.load())
    {
        const int len = capturedSamples.load();
        cancel = true; pool.removeAllJobs (true, 4000); cancel = false;
        original.setSize (1, len);
        original.copyFrom (0, 0, captureBuf.data(), len);
        srcRate = sampleRate;
        hostStartSec = captureHostStart.load();
        capturedSamples.store (0);
        captureReady.store (false);
        takeId = juce::Uuid().toString();
        saveTake();
        startAnalysis (false);
    }

    std::unique_ptr<Analysis> a;
    std::unique_ptr<RenderedAudio> r;
    {
        const juce::ScopedLock sl (pendingLock);
        a = std::move (pendingAnalysis);
        r = std::move (pendingRender);
    }
    if (a != nullptr)
    {
        current = std::move (*a);
        if (keepNotesOnAnalysis && tree.getNumChildren() > 0) current.notes = notes();
        else
        {
            undo.clearUndoHistory();
            notesToTree (current.notes);
        }
        nextId = 1;
        for (auto& n : current.notes) nextId = juce::jmax (nextId, n.id + 1);
        busy = false;
        startRender();
        sendChangeMessage();
    }
    if (r != nullptr)
    {
        rendered.publish (std::move (r));
        busy = pool.getNumJobs() > 0;
        sendChangeMessage();
    }
    if (renderDirty && pool.getNumJobs() == 0) startRender();
    rendered.collect();
}

// ============================================================================ tree <-> notes
juce::ValueTree NoteEditorModel::toTree (const Note& n)
{
    juce::ValueTree t (nNote);
    t.setProperty (pId, n.id, nullptr);
    t.setProperty (pSrcStart, n.srcStart, nullptr); t.setProperty (pSrcEnd, n.srcEnd, nullptr);
    t.setProperty (pStart, n.start, nullptr);       t.setProperty (pEnd, n.end, nullptr);
    t.setProperty (pPitch, n.origPitch, nullptr);   t.setProperty (pOffset, n.pitchOffset, nullptr);
    t.setProperty (pDrift, n.drift, nullptr);       t.setProperty (pMod, n.modulation, nullptr);
    t.setProperty (pFormant, n.formant, nullptr);   t.setProperty (pTransition, n.transitionMs, nullptr);
    t.setProperty (pGain, n.gainDb, nullptr);       t.setProperty (pMuted, n.muted, nullptr);
    t.setProperty (pVibC, n.vibratoCents, nullptr); t.setProperty (pVibHz, n.vibratoHz, nullptr);
    t.setProperty (pDriftCps, n.driftCentsPerSec, nullptr); t.setProperty (pFormHz, n.formantHz, nullptr);
    return t;
}

Note NoteEditorModel::fromTree (const juce::ValueTree& t)
{
    Note n;
    n.id = t[pId]; n.srcStart = t[pSrcStart]; n.srcEnd = t[pSrcEnd]; n.start = t[pStart]; n.end = t[pEnd];
    n.origPitch = (float) (double) t[pPitch]; n.pitchOffset = (float) (double) t[pOffset];
    n.drift = (float) (double) t[pDrift]; n.modulation = (float) (double) t.getProperty (pMod, 1.0);
    n.formant = (float) (double) t[pFormant]; n.transitionMs = (float) (double) t.getProperty (pTransition, 40.0);
    n.gainDb = (float) (double) t[pGain]; n.muted = t[pMuted];
    n.vibratoCents = (float) (double) t[pVibC]; n.vibratoHz = (float) (double) t[pVibHz];
    n.driftCentsPerSec = (float) (double) t[pDriftCps]; n.formantHz = (float) (double) t[pFormHz];
    return n;
}

void NoteEditorModel::notesToTree (const std::vector<Note>& ns)
{
    tree.removeAllChildren (nullptr);
    for (const auto& n : ns) tree.appendChild (toTree (n), nullptr);
}

std::vector<Note> NoteEditorModel::notes() const
{
    std::vector<Note> v;
    v.reserve ((size_t) tree.getNumChildren());
    for (const auto& c : tree) v.push_back (fromTree (c));
    std::sort (v.begin(), v.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    return v;
}

juce::ValueTree NoteEditorModel::findNote (int id) const
{
    for (const auto& c : tree) if ((int) c[pId] == id) return c;
    return {};
}

// ============================================================================ edits
void NoteEditorModel::setNoteValue (int id, const juce::Identifier& prop, double value)
{
    if (auto t = findNote (id); t.isValid()) t.setProperty (prop, value, &undo);
}

void NoteEditorModel::offsetPitch (const juce::Array<int>& ids, float semis)
{
    for (int id : ids)
        if (auto t = findNote (id); t.isValid())
            t.setProperty (pOffset, (double) t[pOffset] + semis, &undo);
}

void NoteEditorModel::moveTime (const juce::Array<int>& ids, double seconds)
{
    for (int id : ids)
        if (auto t = findNote (id); t.isValid())
        {
            t.setProperty (pStart, juce::jmax (0.0, (double) t[pStart] + seconds), &undo);
            t.setProperty (pEnd, juce::jmax (0.01, (double) t[pEnd] + seconds), &undo);
        }
}

void NoteEditorModel::setStartEnd (int id, double s, double e)
{
    if (auto t = findNote (id); t.isValid())
    {
        t.setProperty (pStart, juce::jmax (0.0, juce::jmin (s, e - 0.01)), &undo);
        t.setProperty (pEnd, juce::jmax (s + 0.01, e), &undo);
    }
}

void NoteEditorModel::splitNote (int id, double at)
{
    auto ns = notes();
    for (int i = 0; i < (int) ns.size(); ++i)
        if (ns[(size_t) i].id == id)
        {
            if (AudioAnalysis::split (ns, i, at, nextId))
            {
                undo.beginNewTransaction ("Split note");
                findNote (id).copyPropertiesFrom (toTree (ns[(size_t) i]), &undo);
                tree.appendChild (toTree (ns[(size_t) i + 1]), &undo);
            }
            return;
        }
}

void NoteEditorModel::joinWithNext (int id)
{
    auto ns = notes();
    for (int i = 0; i + 1 < (int) ns.size(); ++i)
        if (ns[(size_t) i].id == id)
        {
            const int otherId = ns[(size_t) i + 1].id;
            if (AudioAnalysis::join (ns, i))
            {
                undo.beginNewTransaction ("Join notes");
                findNote (id).copyPropertiesFrom (toTree (ns[(size_t) i]), &undo);
                tree.removeChild (findNote (otherId), &undo);
            }
            return;
        }
}

void NoteEditorModel::deleteNotes (const juce::Array<int>& ids)
{
    for (int id : ids) setNoteValue (id, pMuted, 1.0);
}

void NoteEditorModel::quantizePitch (const juce::Array<int>& ids, int key, uint16_t mask, float strength)
{
    for (int id : ids)
        if (auto t = findNote (id); t.isValid())
        {
            const float cur = (float) (double) t[pPitch] + (float) (double) t[pOffset];
            const int q = dsp::quantizeToScale (cur, key, mask);
            t.setProperty (pOffset, (double) t[pOffset] + ((float) q - cur) * strength, &undo);
        }
}

void NoteEditorModel::quantizeTime (const juce::Array<int>& ids, double bpm, double gridBeats, float strength)
{
    const double grid = gridBeats * 60.0 / juce::jmax (20.0, bpm);
    for (int id : ids)
        if (auto t = findNote (id); t.isValid())
        {
            // grid is relative to the host timeline: the take started at hostStartSec
            const double s = (double) t[pStart], e = (double) t[pEnd];
            const double abs = s + hostStartSec;
            const double q = std::round (abs / grid) * grid - hostStartSec;
            const double d = (q - s) * strength;
            t.setProperty (pStart, s + d, &undo);
            t.setProperty (pEnd, e + d, &undo);
        }
}

void NoteEditorModel::autoCorrect (int key, uint16_t mask, float strength, float drift)
{
    undo.beginNewTransaction ("Auto-correct pitch");
    juce::Array<int> all;
    for (const auto& c : tree) all.add (c[pId]);
    quantizePitch (all, key, mask, strength);
    for (int id : all) setNoteValue (id, pDrift, drift);
}

void NoteEditorModel::resetEdits (const juce::Array<int>& ids)
{
    for (int id : ids)
        if (auto t = findNote (id); t.isValid())
        {
            t.setProperty (pOffset, 0.0, &undo); t.setProperty (pDrift, 0.0, &undo); t.setProperty (pMod, 1.0, &undo);
            t.setProperty (pFormant, 0.0, &undo); t.setProperty (pGain, 0.0, &undo); t.setProperty (pMuted, false, &undo);
            t.setProperty (pStart, t[pSrcStart], &undo); t.setProperty (pEnd, t[pSrcEnd], &undo);
        }
}

bool NoteEditorModel::exportMidi (const juce::File& f, double bpm) const
{
    juce::MidiMessageSequence seq;
    const double ticksPerSec = 960.0 * bpm / 60.0;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) (60000000.0 / bpm)), 0.0);
    for (const auto& n : notes())
    {
        if (n.muted) continue;
        const int note = juce::jlimit (0, 127, (int) std::lround (n.targetPitch()));
        const float vel = juce::jlimit (0.1f, 1.0f, 0.8f * dbToGain (n.gainDb));
        seq.addEvent (juce::MidiMessage::noteOn (1, note, vel), (n.start + hostStartSec) * ticksPerSec);
        seq.addEvent (juce::MidiMessage::noteOff (1, note), (n.end + hostStartSec) * ticksPerSec);
    }
    seq.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (960);
    mf.addTrack (seq);
    f.deleteFile();
    juce::FileOutputStream os (f);
    return os.openedOk() && mf.writeTo (os);
}

// ============================================================================ state
juce::ValueTree NoteEditorModel::saveState() const
{
    juce::ValueTree v (ids::editor);
    v.setProperty ("take", takeId, nullptr);
    v.setProperty ("file", takeFile.getFullPathName(), nullptr);
    v.setProperty ("hostStart", hostStartSec, nullptr);
    v.appendChild (tree.createCopy(), nullptr);
    return v;
}

void NoteEditorModel::loadState (const juce::ValueTree& v)
{
    missingAsset = {};
    if (! v.isValid() || v.getProperty ("take").toString().isEmpty()) return;
    takeId = v["take"].toString();
    hostStartSec = v["hostStart"];
    juce::File f (v["file"].toString());
    if (! f.existsAsFile()) f = cacheFileFor (takeId);

    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr)
    {
        missingAsset = f.getFullPathName();   // shown by the GUI as a missing-take warning; edits are kept
        notesToTree ({});
        if (auto t = v.getChildWithName ("NOTES"); t.isValid()) for (const auto& c : t) tree.appendChild (c.createCopy(), nullptr);
        sendChangeMessage();
        return;
    }
    takeFile = f;
    cancel = true; pool.removeAllJobs (true, 4000); cancel = false;
    original.setSize (1, (int) reader->lengthInSamples);
    reader->read (&original, 0, (int) reader->lengthInSamples, 0, true, false);
    srcRate = reader->sampleRate;

    tree.removeAllChildren (nullptr);
    if (auto t = v.getChildWithName ("NOTES"); t.isValid()) for (const auto& c : t) tree.appendChild (c.createCopy(), nullptr);
    undo.clearUndoHistory();
    startAnalysis (true);
}
}
