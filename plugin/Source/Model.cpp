// GrainBox — model. SPDX-License-Identifier: GPL-3.0-or-later
#include "Model.h"

#include <cmath>

namespace grainbox
{

using namespace juce;

static constexpr auto relaxed = std::memory_order_relaxed;
static const char* SESSION_APP_ID = "GrainBox";
static constexpr int SESSION_VERSION = 1;
static const String DOT = String::fromUTF8 (" \xc2\xb7 ");

// ================================================================ boxes and parameters
Colour boxColour (int box)
{
    const auto& d = kBoxes[box];
    return Colour ((uint8) (d.rgb >> 16), (uint8) (d.rgb >> 8), (uint8) d.rgb, d.alpha);
}

String paramId (int space, int param) { return String (space == 0 ? "a_" : "b_") + kParamSpecs[param].id; }
String clipStartId (int space) { return space == 0 ? "a_clipStart" : "b_clipStart"; }
String clipEndId (int space) { return space == 0 ? "a_clipEnd" : "b_clipEnd"; }
String onId (int space) { return space == 0 ? "a_on" : "b_on"; }
String pitchGridId (int space) { return space == 0 ? "a_pitchGrid" : "b_pitchGrid"; }
String scaleId (int space) { return space == 0 ? "a_scale" : "b_scale"; }

// the box and axis that set a parameter
static std::pair<int, bool> axisOf (int param)
{
    for (int b = 0; b < NUM_BOXES; ++b)
    {
        if (kBoxes[b].xParam == param) return { b, false };
        if (kBoxes[b].yParam == param) return { b, true };
    }
    jassertfalse;
    return { 0, false };
}

float defaultParamValue (int space, int param)
{
    const auto [box, yAxis] = axisOf (param);
    return mapParam (param, yAxis ? kBoxes[box].defY[space] : kBoxes[box].defX[space]);
}

String formatValue (int param, float v)
{
    const String unit = kParamSpecs[param].unit;
    if (param == Rate)  return (v > 0.0049f ? "+" : "") + String (v, 2);
    if (param == Amp)   return String (v, 3);
    if (unit == "%")    return String ((int) std::lround (v * 100.0f)) + " %";
    if (unit == "x")    return String::fromUTF8 ("\xc3\x97 ") + String (v, 2);
    if (unit == "s")    return (v < 1.0f ? String (v, 3) : String (v, 2)) + " s";
    if (unit == "/s")   return String (v, 2) + " /s";
    if (unit == "Hz")   return String (v, 2) + " Hz";
    return String (v, 2);
}

String formatDb (float db)
{
    if (db <= MIN_DB) return String::fromUTF8 ("-\xe2\x88\x9e dB");
    return (db > 0 ? "+" : "") + String (db, 1) + " dB";
}

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        const String prefix = String (kSpaceNames[s]) + " ";
        for (int p = 0; p < kNumParams; ++p)
        {
            const auto& spec = kParamSpecs[p];
            // normalised value == box coordinate: the range converts with the original's warp
            NormalisableRange<float> range (spec.min, spec.max,
                [p] (float, float, float n) { return mapParam (p, n); },
                [p] (float, float, float v) { return unmapParam (p, v); },
                [] (float lo, float hi, float v) { return jlimit (lo, hi, v); });
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { paramId (s, p), 1 }, prefix + spec.name, range,
                defaultParamValue (s, p),
                AudioParameterFloatAttributes().withStringFromValueFunction ([p] (float v, int) { return formatValue (p, v); })));
        }
        auto pct = AudioParameterFloatAttributes().withLabel ("%")
                       .withStringFromValueFunction ([] (float v, int) { return String (v * 100.0f, 1); });
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { clipStartId (s), 1 }, prefix + "Region start",
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.0f, pct));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { clipEndId (s), 1 }, prefix + "Region end",
                                                           NormalisableRange<float> (0.0f, 1.0f), 1.0f, pct));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { onId (s), 1 }, prefix + "On", true));
        // the pitch grid of the space (decision 23): same choices as the other apps' "pitchGrid" / "scale"
        StringArray grids, scales;
        for (auto* n : ixi::kPitchGridNames) grids.add (n);
        for (const auto& sc : ixi::kScales) scales.add (sc.name);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pitchGridId (s), 1 }, prefix + "Pitch grid", grids, 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { scaleId (s), 1 }, prefix + "Scale", scales,
                                                            ixi::kDefaultScale));
    }
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "play", 1 }, "Play", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "masterVolume", 1 }, "Master volume",
        NormalisableRange<float> (MIN_DB, MAX_DB, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return v <= MIN_DB ? String ("-inf") : String (v, 1); })));
    return layout;
}

static String colourToHex (Colour c) { return "#" + c.toDisplayString (false).toLowerCase(); }
static Colour hexToColour (const String& s, Colour fallback)
{
    auto t = s.trim().toLowerCase();
    if (t.startsWithChar ('#')) t = t.substring (1);
    if (t.length() != 6 || ! t.containsOnly ("0123456789abcdef")) return fallback;
    return Colour::fromString ("ff" + t);
}

static double num (const var& v, double lo, double hi, double fallback)
{
    if (! (v.isDouble() || v.isInt() || v.isInt64() || v.isBool())) return fallback;
    const double n = (double) v;
    return std::isfinite (n) ? jlimit (lo, hi, n) : fallback;
}

// ================================================================ Model
Model::Model (GrainEngine& e, AudioProcessorValueTreeState& a) : engine (e), apvts (a)
{
    formats.registerBasicFormats();
    for (int s = MAX_SAMPLES - 1; s >= 0; --s) freeSampleSlots.push_back (s);
    for (int s = 0; s < NUM_SPACES; ++s)
        for (int b = 0; b < NUM_BOXES; ++b)
        {
            unused[s][b][0] = kBoxes[b].defX[s];
            unused[s][b][1] = kBoxes[b].defY[s];
        }
    store.snapshot = [this] { return toSessionJson(); };
    store.apply = [this] (const var& data, const File& f) { return applySessionJson (data, f); };
    store.looksValid = [] (const var& v) { return v["spaces"].isArray(); };
    startTimerHz (15);
}

Model::~Model()
{
    stopTimer();
    recorder.stop();
    loader.removeAllJobs (true, 5000);
}

SampleItem* Model::getSample (int id)
{
    if (id <= 0) return nullptr;
    for (auto& s : library) if (s->id == id) return s.get();
    return nullptr;
}

const SampleItem* Model::getSample (int id) const
{
    if (id <= 0) return nullptr;
    for (auto& s : library) if (s->id == id) return s.get();
    return nullptr;
}

String Model::spaceSampleName (int space) const
{
    if (const auto* s = spaceSample (space)) return s->name;
    if (const auto& p = pending[(size_t) space]) return p->name.upToLastOccurrenceOf (".", false, false) + " (missing)";
    return {};
}

// ---------------------------------------------------------------- parameters
float Model::param (const juce::String& id) const
{
    if (auto* v = apvts.getRawParameterValue (id)) return v->load();
    jassertfalse;
    return 0.0f;
}

void Model::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

// ---------------------------------------------------------------- boxes
Point<float> Model::boxPos (int space, int box) const
{
    const auto& d = kBoxes[box];
    auto axis = [&] (int prm, int i)
    {
        if (prm < 0) return unused[space][box][i];
        return apvts.getParameter (paramId (space, prm))->getValue();
    };
    return { axis (d.xParam, 0), axis (d.yParam, 1) };
}

String Model::axisText (int space, int box, bool yAxis) const
{
    const int prm = yAxis ? kBoxes[box].yParam : kBoxes[box].xParam;
    if (prm < 0) return {};
    return String (kParamSpecs[prm].name) + "  " + formatValue (prm, spaceParam (space, prm));
}

void Model::setAxis (int space, int box, bool yAxis, float v, bool notifyHost)
{
    v = jlimit (0.0f, 1.0f, v);
    const int prm = yAxis ? kBoxes[box].yParam : kBoxes[box].xParam;
    if (prm < 0) { unused[space][box][yAxis ? 1 : 0] = v; return; }
    auto* p = apvts.getParameter (paramId (space, prm));
    if (notifyHost) p->setValueNotifyingHost (v);
    else p->setValue (v);
}

void Model::beginBoxDrag (const std::set<int>& keys)
{
    endBoxDrag();
    for (int k : keys)
        for (int prm : { kBoxes[keyBox (k)].xParam, kBoxes[keyBox (k)].yParam })
            if (prm >= 0)
            {
                auto* p = apvts.getParameter (paramId (keySpace (k), prm));
                p->beginChangeGesture();
                gesture.push_back (p);
            }
}

void Model::endBoxDrag()
{
    for (auto* p : gesture) p->endChangeGesture();
    gesture.clear();
}

void Model::moveBoxes (const std::vector<std::pair<int, Point<float>>>& positions)
{
    for (auto& [key, pt] : positions)
    {
        if (key < 0 || key >= NUM_SPACES * NUM_BOXES) continue;
        setAxis (keySpace (key), keyBox (key), false, pt.x, true);
        setAxis (keySpace (key), keyBox (key), true, pt.y, true);
    }
    notifyBoxes();
}

void Model::nudgeSelected (float dx, float dy)
{
    std::vector<std::pair<int, Point<float>>> pos;
    for (int k : selected)
    {
        const int s = keySpace (k), b = keyBox (k);
        const auto p = boxPos (s, b);
        float y = p.y + dy;
        // on a pitch grid the arrows step the Red box to the next grid rate up or down
        if (kBoxes[b].yParam == Rate && std::abs (dy) > 0.0f && pitchGrid (s) != ixi::PitchGrid::Off)
            y = unmapParam (Rate, (float) nextGridRate (pitchGrid (s), scaleIndex (s), spaceParam (s, Rate), dy > 0 ? 1 : -1));
        pos.push_back ({ k, { p.x + dx, y } });
    }
    if (pos.empty()) return;
    beginBoxDrag (selected);
    moveBoxes (pos);
    endBoxDrag();
}

// ---------------------------------------------------------------- pitch grid (decision 23)
ixi::PitchGrid Model::pitchGrid (int space) const { return ixi::pitchGridFromIndex ((int) std::lround (param (pitchGridId (space)))); }
int Model::scaleIndex (int space) const { return ixi::clampScale ((int) std::lround (param (scaleId (space)))); }
void Model::setPitchGrid (int space, ixi::PitchGrid g) { setParam (pitchGridId (space), (float) (int) g); notifySpaces(); }
void Model::setScale (int space, int scale) { setParam (scaleId (space), (float) ixi::clampScale (scale)); notifySpaces(); }

float Model::snapBoxY (int space, int box, float y, float heightPx) const
{
    const auto grid = pitchGrid (space);
    if (kBoxes[box].yParam != Rate || grid == ixi::PitchGrid::Off) return y;
    const double rate = mapParam (Rate, jlimit (0.0f, 1.0f, y));
    // Cents: the step of the ruler drawn there (10 or 50 cents, centsStepAt)
    const double pxPerRate = heightPx / (double) (kParamSpecs[Rate].max - kParamSpecs[Rate].min);
    const double r = snapRate (grid, scaleIndex (space), rate, centsStepAt (std::abs (rate), pxPerRate));
    return jlimit (0.0f, 1.0f, unmapParam (Rate, (float) r));
}

void Model::resetBoxes()
{
    for (int s = 0; s < NUM_SPACES; ++s)
        for (int b = 0; b < NUM_BOXES; ++b)
        {
            unused[s][b][0] = kBoxes[b].defX[s];
            unused[s][b][1] = kBoxes[b].defY[s];
        }
    for (int s = 0; s < NUM_SPACES; ++s)
        for (int p = 0; p < kNumParams; ++p)
            setParam (paramId (s, p), defaultParamValue (s, p));
    notifyBoxes();
}

void Model::selectOnly (int key)
{
    if (key < 0 || key >= NUM_SPACES * NUM_BOXES) return;
    activeSpace = keySpace (key);
    selected = { key };
    notifySelection();
}

void Model::toggleSelected (int key)
{
    if (key < 0 || key >= NUM_SPACES * NUM_BOXES) return;
    if (selected.count (key)) selected.erase (key);
    else { selected.insert (key); activeSpace = keySpace (key); }
    notifySelection();
}

void Model::setSelection (std::set<int> keys)
{
    std::set<int> valid;
    for (int k : keys) if (k >= 0 && k < NUM_SPACES * NUM_BOXES) valid.insert (k);
    if (valid == selected) return;
    selected = std::move (valid);
    notifySelection();
}

void Model::selectAllInActiveSpace()
{
    std::set<int> all;
    for (int b = 0; b < NUM_BOXES; ++b) all.insert (boxKey (activeSpace, b));
    setSelection (all);
}

void Model::clearSelection() { setSelection ({}); }

void Model::setActiveSpace (int space)
{
    space = jlimit (0, NUM_SPACES - 1, space);
    if (space == activeSpace) return;
    activeSpace = space;
    notifySelection();
    notifySpaces();
}

void Model::selectBoxInActiveSpace (int box)
{
    if (box >= 0 && box < NUM_BOXES) selectOnly (boxKey (activeSpace, box));
}

// ---------------------------------------------------------------- spaces
void Model::setSpaceOn (int space, bool on)
{
    setParam (onId (space), on ? 1.0f : 0.0f);
    notifySpaces();
}

void Model::toggleSpaceOn (int space) { setSpaceOn (space, ! isSpaceOn (space)); }

void Model::pushSpaceSample (int space)
{
    const auto* item = spaceSample (space);
    engine.spaceSample[(size_t) space].store (item != nullptr ? item->engineSlot : -1, std::memory_order_release);
}

void Model::setSpaceSample (int space, int sampleId)
{
    if (getSample (sampleId) == nullptr) return;
    spaceSampleId[(size_t) space] = sampleId;
    pending[(size_t) space].reset();
    pushSpaceSample (space);
    notifySpaces();
}

std::pair<float, float> Model::region (int space) const
{
    const float s = param (clipStartId (space)), e = param (clipEndId (space));
    if (e - s < MIN_REGION) return { std::min (s, 1.0f - MIN_REGION), std::min (s, 1.0f - MIN_REGION) + MIN_REGION };
    return { s, e };
}

void Model::setRegion (int space, float start, float end)
{
    start = jlimit (0.0f, 1.0f - MIN_REGION, start);
    end = jlimit (start + MIN_REGION, 1.0f, end);
    auto* ps = apvts.getParameter (clipStartId (space));
    auto* pe = apvts.getParameter (clipEndId (space));
    ps->setValueNotifyingHost (ps->convertTo0to1 (start));
    pe->setValueNotifyingHost (pe->convertTo0to1 (end));
    notifySpaces();
}

// ---------------------------------------------------------------- engine read-back
int Model::grainsInUse() const
{
    int n = 0;
    for (auto& g : engine.status.grains) n += g.load (relaxed);
    return n;
}

void Model::takePeaks (float& l, float& r)
{
    l = engine.status.peakL.exchange (0.0f, relaxed);
    r = engine.status.peakR.exchange (0.0f, relaxed);
}

void Model::timerCallback()
{
    if (recorder.reachedLimit() && isRecorderActive())
    {
        stopRecorder();
        notifyToast ("Recording stopped at the " + String ((int) kRecMaxSeconds) + " s limit.");
    }
    if (! graveyard.empty())
    {
        const auto frames = engine.status.frames.load (std::memory_order_acquire);
        if (frames > graveyardFrames + 4096 && engine.status.retiredRefs.load (std::memory_order_acquire) == 0)
            graveyard.clear();
    }
}

// ---------------------------------------------------------------- library
static bool isAudioFile (const File& f) { return f.hasFileExtension ("wav;mp3;ogg;flac;aiff;aif;m4a;aac;opus;webm"); }

void Model::importAudioFiles (const Array<File>& in, int targetSpace)
{
    Array<File> files;
    for (auto& f : in) if (f.existsAsFile() && isAudioFile (f)) files.add (f);
    if (files.isEmpty()) { notifyToast ("No valid audio files found."); return; }
    struct NaturalSort { static int compareElements (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName()); } };
    NaturalSort sorter;
    files.sort (sorter);
    loadFilesAsync (files, LoadKind::User, targetSpace);
}

void Model::loadFilesAsync (Array<File> files, LoadKind kind, int targetSpace)
{
    WeakReference<Model> weak (this);
    auto* fmt = &formats;
    ++loadingJobs;
    loader.addJob ([weak, files, kind, fmt, targetSpace]
    {
        auto items = std::make_shared<std::vector<std::unique_ptr<SampleItem>>>();
        auto refused = std::make_shared<StringArray>();     // too long, or no memory for them
        // the processor is going away (removeAllJobs): stop between files and chunks
        auto exiting = [] { auto* job = ThreadPoolJob::getCurrentThreadPoolJob(); return job != nullptr && job->shouldExit(); };
        for (auto& f : files)
        {
            if (exiting()) return;
            std::unique_ptr<AudioFormatReader> reader (fmt->createReaderFor (f));
            if (reader == nullptr || reader->lengthInSamples < 2 || reader->sampleRate <= 0) continue;
            // a damaged header (FLAC, Ogg) can claim hours, and the whole file is decoded to float: refuse long files
            if ((double) reader->lengthInSamples > MAX_SAMPLE_MINUTES * 60.0 * std::min (reader->sampleRate, 192000.0))
            {
                refused->add (f.getFileName());
                continue;
            }
            const int len = (int) reader->lengthInSamples;
            const int nch = std::min (2, (int) reader->numChannels);
            auto item = std::make_unique<SampleItem>();
            item->name = f.getFileNameWithoutExtension();
            item->path = f.getFullPathName();
            item->duration = len / reader->sampleRate;
            auto d = std::make_unique<SampleData>();
            d->len = len;
            d->sr = reader->sampleRate;
            try
            {
                // read in chunks of 1M frames, mixed to mono on the way (decision 10): no whole-file stereo buffer
                d->mono.assign ((size_t) len, 0.0f);
                AudioBuffer<float> chunk (nch, std::min (len, 1 << 20));
                bool ok = true;
                for (int pos = 0; pos < len && ok; pos += chunk.getNumSamples())
                {
                    if (exiting()) return;
                    const int m = std::min (chunk.getNumSamples(), len - pos);
                    ok = reader->read (&chunk, 0, m, pos, true, nch > 1);
                    const float* l = chunk.getReadPointer (0);
                    const float* r = chunk.getReadPointer (nch > 1 ? 1 : 0);
                    float* out = d->mono.data() + pos;
                    if (nch > 1) for (int i = 0; i < m; ++i) out[i] = 0.5f * (l[i] + r[i]);
                    else std::copy (l, l + m, out);
                }
                if (! ok) continue;
            }
            catch (const std::bad_alloc&)   // an exception on the loader thread would end the app or the host
            {
                refused->add (f.getFileName());
                continue;
            }
            item->peaks.assign (NUM_PEAKS, 0.0f);
            float top = 0.0f;
            for (int i = 0; i < NUM_PEAKS; ++i)
            {
                float mx = 0;
                const int a = (int) ((int64) i * len / NUM_PEAKS), e = std::max (a + 1, (int) ((int64) (i + 1) * len / NUM_PEAKS));
                for (int j = a; j < std::min (len, e); ++j) mx = std::max (mx, std::abs (d->mono[(size_t) j]));
                item->peaks[(size_t) i] = mx;
                top = std::max (top, mx);
            }
            if (top > 0.001f) for (auto& p : item->peaks) p = std::min (1.0f, p / top);   // the waveform fills its height
            item->data = std::move (d);
            items->push_back (std::move (item));
        }
        MessageManager::callAsync ([weak, items, refused, kind, targetSpace]
        {
            auto* m = weak.get();
            if (m == nullptr) return;
            m->onFilesLoaded (std::move (*items), kind, targetSpace);
            if (! refused->isEmpty())
                m->notifyToast ("Too long (over " + String (MAX_SAMPLE_MINUTES) + " minutes) or no memory for it, not loaded: "
                                + refused->joinIntoString (", "));
        });
    });
}

void Model::onFilesLoaded (std::vector<std::unique_ptr<SampleItem>> items, LoadKind kind, int targetSpace)
{
    loadingJobs = std::max (0, loadingJobs - 1);
    if (items.empty())
    {
        if (kind != LoadKind::Restore) notifyToast ("Could not decode any audio file.");
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
        return;
    }
    std::vector<SampleItem*> added;
    int full = 0;
    for (auto& it : items)
    {
        // the same file again: replace the old copy (it may have changed on disk, e.g. a recording)
        for (auto& old : library)
            if (old->path == it->path)
            {
                it->id = old->id;
                it->engineSlot = old->engineSlot;
                engine.samples[(size_t) it->engineSlot].store (it->data.get(), std::memory_order_release);
                std::swap (old, it);
                retire (std::move (it));
                added.push_back (old.get());
                break;
            }
        if (it == nullptr) continue;
        if (freeSampleSlots.empty()) { ++full; continue; }
        it->id = nextSampleId++;
        it->engineSlot = freeSampleSlots.back();
        freeSampleSlots.pop_back();
        engine.samples[(size_t) it->engineSlot].store (it->data.get(), std::memory_order_release);
        added.push_back (it.get());
        library.push_back (std::move (it));
    }
    const int relinked = relinkPending();
    if (kind == LoadKind::Restore)
    {
        for (int s = 0; s < NUM_SPACES; ++s) pushSpaceSample (s);
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
        notifySpaces();
        return;
    }
    if (added.empty()) { notifyToast ("The library is full (" + String (MAX_SAMPLES) + " samples)."); return; }

    // the first one goes to the target space (the half it was dropped on, else the active space); a space with no
    // sound takes the next one loaded (or the same one), so both spaces sound after the first load
    const int target = targetSpace >= 0 ? targetSpace : activeSpace;
    auto* first = added.front();
    spaceSampleId[(size_t) target] = first->id;
    pending[(size_t) target].reset();
    StringArray filled { kSpaceNames[target] };
    size_t next = 1;
    for (int s = 0; s < NUM_SPACES; ++s)
        if (s != target && spaceSample (s) == nullptr && ! pending[(size_t) s])
        {
            auto* item = next < added.size() ? added[next++] : first;
            spaceSampleId[(size_t) s] = item->id;
            filled.add (kSpaceNames[s]);
        }
    for (int s = 0; s < NUM_SPACES; ++s) pushSpaceSample (s);
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    notifySpaces();
    const int n = (int) added.size();
    String msg = kind == LoadKind::Recording ? "Recorded \"" + first->name + "\" (" + String (first->duration, 2) + " s)"
                                             : n == 1 ? "Loaded \"" + first->name + "\" (" + String (first->duration, 2) + " s)"
                                                      : "Loaded " + String (n) + " samples";
    msg << DOT << "in space " << filled.joinIntoString (" and ");
    if (relinked > 0) msg << DOT << relinked << " space" << (relinked == 1 ? "" : "s") << " linked";
    if (full > 0) msg << DOT << "library full, " << full << " not loaded";
    notifyToast (msg + ".");
}

SampleItem* Model::findSample (const SampleRef& ref)
{
    for (auto& s : library) if (ref.path.isNotEmpty() && s->path == ref.path) return s.get();
    for (auto& s : library)
        if (ref.name.isNotEmpty() && (File (s->path).getFileName().equalsIgnoreCase (ref.name) || s->name.equalsIgnoreCase (ref.name)))
            return s.get();
    return nullptr;
}

int Model::relinkPending()
{
    int count = 0;
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        auto& p = pending[(size_t) s];
        if (! p) continue;
        if (auto* item = findSample (*p)) { spaceSampleId[(size_t) s] = item->id; p.reset(); pushSpaceSample (s); ++count; }
    }
    return count;
}

void Model::retire (std::unique_ptr<SampleItem> item)
{
    if (item == nullptr) return;
    item->data->retired.store (true, std::memory_order_release);
    graveyard.push_back (std::move (item));
    graveyardFrames = engine.status.frames.load (std::memory_order_acquire);
}

void Model::deleteSample (int sampleId)
{
    auto it = std::find_if (library.begin(), library.end(), [sampleId] (auto& s) { return s->id == sampleId; });
    if (it == library.end()) return;
    const String name = (*it)->name;
    // a space that used it takes the next one in the library (or the previous one), or none (DESIGN §5)
    const auto idx = (size_t) std::distance (library.begin(), it);
    int replacement = 0;
    if (idx + 1 < library.size()) replacement = library[idx + 1]->id;
    else if (idx > 0) replacement = library[idx - 1]->id;
    for (int s = 0; s < NUM_SPACES; ++s)
        if (spaceSampleId[(size_t) s] == sampleId) spaceSampleId[(size_t) s] = replacement;
    engine.samples[(size_t) (*it)->engineSlot].store (nullptr, std::memory_order_release);
    for (int s = 0; s < NUM_SPACES; ++s) pushSpaceSample (s);
    freeSampleSlots.push_back ((*it)->engineSlot);
    retire (std::move (*it));
    library.erase (it);
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    notifySpaces();
    notifyToast ("Deleted \"" + name + "\" from the library.");
}

void Model::deleteAllSamples()
{
    const int count = (int) library.size();
    if (count == 0) return;
    for (int s = 0; s < NUM_SPACES; ++s) { spaceSampleId[(size_t) s] = 0; pushSpaceSample (s); }
    for (auto& it : library)
    {
        engine.samples[(size_t) it->engineSlot].store (nullptr, std::memory_order_release);
        freeSampleSlots.push_back (it->engineSlot);
        retire (std::move (it));
    }
    library.clear();
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    notifySpaces();
    notifyToast ("Deleted " + String (count) + " sample" + (count == 1 ? "" : "s") + " from the library.");
}

// ---------------------------------------------------------------- SAMPLING card
File Model::recordingsFolder() const
{
    if (recordingsDir != File()) return recordingsDir;
    return File::getSpecialLocation (File::userMusicDirectory).getChildFile ("GrainBox").getChildFile ("recordings");
}

File Model::nextRecordingFile() const
{
    int highest = 0;
    for (const auto& f : recordingsFolder().findChildFiles (File::findFiles, false, "rec-*.wav"))
        highest = std::max (highest, f.getFileNameWithoutExtension().fromFirstOccurrenceOf ("rec-", false, false).getIntValue());
    return recordingsFolder().getChildFile ("rec-" + String (highest + 1).paddedLeft ('0', 3) + ".wav").getNonexistentSibling();
}

void Model::setRecSource (RecSource s)
{
    if (isRecorderActive()) return;
    recorder.source = jlimit (0, kNumRecSources - 1, (int) s);
    notifyRecorder();
}

void Model::setRecThresholdDb (float db)
{
    recorder.thresholdDb = jlimit (kRecThresholdOff, 0.0f, db);
    notifyRecorder();
}

void Model::setRecGainDb (RecSource s, float db)
{
    recorder.gainDb[jlimit (0, kNumRecSources - 1, (int) s)] = jlimit (kRecGainMinDb, kRecGainMaxDb, db);
    notifyRecorder();
}

void Model::toggleRecorder()
{
    if (isRecorderActive()) stopRecorder(); else startRecorder();
}

void Model::startRecorder()
{
    const auto src = recSource();
    if (src != RecSource::Output && recorder.numInputs() == 0)
    {
        const String msg ("No audio input: enable one in Options > Audio/MIDI Settings (in a plugin, give GrainBox an input in the host)");
        if (src != RecSource::InputPlusOutput) { notifyToast (msg + ", or record the GrainBox output."); return; }
        notifyToast (msg + ": recording the GrainBox output only.");
    }
    String error;
    if (! recorder.start (nextRecordingFile(), error)) { notifyToast ("Cannot record: " + error); return; }
    notifyRecorder();
}

void Model::stopRecorder()
{
    const bool wasWaiting = recorder.getState() == SampleRecorder::State::Waiting;
    const File f = recorder.stop();
    notifyRecorder();
    if (f.existsAsFile()) loadFilesAsync ({ f }, LoadKind::Recording, activeSpace);
    else if (wasWaiting) notifyToast ("Nothing recorded: the signal never reached the Start at level.");
}

// ---------------------------------------------------------------- sessions
String Model::currentSampleName() const
{
    for (int s = 0; s < NUM_SPACES; ++s)
        if (const auto* item = spaceSample (s)) return File (item->path).getFileName();
    return library.empty() ? String() : File (library.front()->path).getFileName();
}

var Model::toSessionJson() const
{
    auto r4 = [] (double v) { return std::round (v * 10000.0) / 10000.0; };
    auto root = std::make_unique<DynamicObject>();
    root->setProperty ("app", SESSION_APP_ID);
    root->setProperty ("version", SESSION_VERSION);
    root->setProperty ("savedAt", Time::getCurrentTime().toISO8601 (true));

    // the whole library (also unused samples) + the samples of spaces still waiting for theirs
    Array<var> samples;
    StringArray paths;
    auto addPath = [&] (const String& path, const String& name)
    {
        if (path.isEmpty() || paths.contains (path)) return;
        paths.add (path);
        auto o = std::make_unique<DynamicObject>();
        o->setProperty ("path", path);
        o->setProperty ("name", name);
        samples.add (var (o.release()));
    };
    for (auto& s : library) addPath (s->path, File (s->path).getFileName());
    for (auto& p : pending) if (p) addPath (p->path, p->name);
    root->setProperty ("samples", samples);
    // SessionStore::resolveSamples reads "activeSample": the sample of space A
    int active = 0;
    if (const auto* a = spaceSample (0)) active = std::max (0, paths.indexOf (a->path));
    root->setProperty ("activeSample", active);

    Array<var> spaces;
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        auto o = std::make_unique<DynamicObject>();
        int idx = -1;
        if (const auto* item = spaceSample (s)) idx = paths.indexOf (item->path);
        else if (const auto& p = pending[(size_t) s]) idx = paths.indexOf (p->path);
        o->setProperty ("name", kSpaceNames[s]);
        o->setProperty ("sample", idx);
        o->setProperty ("on", isSpaceOn (s));
        const auto [cs, ce] = region (s);
        auto clip = std::make_unique<DynamicObject>();
        clip->setProperty ("start", r4 (cs));
        clip->setProperty ("end", r4 (ce));
        o->setProperty ("clip", var (clip.release()));
        Array<var> boxes;
        for (int b = 0; b < NUM_BOXES; ++b)
        {
            const auto p = boxPos (s, b);
            auto bo = std::make_unique<DynamicObject>();
            bo->setProperty ("name", kBoxes[b].name);
            bo->setProperty ("x", r4 (p.x));
            bo->setProperty ("y", r4 (p.y));
            boxes.add (var (bo.release()));
        }
        o->setProperty ("boxes", boxes);
        o->setProperty ("backgroundColor", colourToHex (background[(size_t) s]));
        if (const auto& im = images[(size_t) s]; im.has())
        {
            auto io = std::make_unique<DynamicObject>();
            io->setProperty ("name", im.name);
            io->setProperty ("id", im.id);
            io->setProperty ("amount", r4 (im.amount));
            io->setProperty ("fit", im.crop ? "crop" : "stretch");
            io->setProperty ("data", im.data);
            o->setProperty ("image", var (io.release()));
        }
        o->setProperty ("pitchGrid", ixi::kPitchGridIds[(int) pitchGrid (s)]);
        o->setProperty ("scale", ixi::kScales[scaleIndex (s)].id);
        spaces.add (var (o.release()));
    }
    root->setProperty ("spaces", spaces);
    root->setProperty ("activeSpace", kSpaceNames[activeSpace]);
    root->setProperty ("guides", guidesVisible);
    root->setProperty ("grainMarks", grainMarks);
    root->setProperty ("masterVol", std::round (param ("masterVolume") * 10.0f) / 10.0f);
    return var (root.release());
}

// ---------------------------------------------------------------- background image (decision 31)
String Model::imageToDataUrl (const Image& src)
{
    if (! src.isValid()) return {};
    // transparent pixels need PNG; JPEG otherwise (smaller)
    bool transparent = false;
    if (src.hasAlphaChannel())
    {
        const Image::BitmapData bd (src, Image::BitmapData::readOnly);
        for (int y = 0; y < bd.height && ! transparent; y += 2)
            for (int x = 0; x < bd.width; x += 2)
                if (bd.getPixelColour (x, y).getAlpha() < 255) { transparent = true; break; }
    }
    int side = std::min (1600, std::max (src.getWidth(), src.getHeight()));
    for (;;)
    {
        const float k = (float) side / (float) std::max (src.getWidth(), src.getHeight());
        const Image img = k < 1.0f ? src.rescaled (std::max (1, roundToInt (src.getWidth() * k)), std::max (1, roundToInt (src.getHeight() * k)),
                                                    Graphics::highResamplingQuality)
                                   : src;
        MemoryOutputStream mo;
        bool ok;
        if (transparent) { PNGImageFormat png; ok = png.writeImageToStream (img, mo); }
        else { JPEGImageFormat jpg; jpg.setQuality (0.82f); ok = jpg.writeImageToStream (img.convertedToFormat (Image::RGB), mo); }
        if (! ok) return {};
        String url = String (transparent ? "data:image/png;base64," : "data:image/jpeg;base64,") + Base64::toBase64 (mo.getData(), mo.getDataSize());
        if (url.length() <= 600000 || side <= 64) return url;
        side = (int) (side * 0.8f);   // smaller until it fits
    }
}

Image Model::dataUrlToImage (const String& url)
{
    const int comma = url.indexOfChar (',');
    if (! url.startsWith ("data:image/") || comma < 0) return {};
    MemoryOutputStream mo;
    if (! Base64::convertFromBase64 (mo, url.substring (comma + 1))) return {};
    return ImageFileFormat::loadFrom (mo.getData(), mo.getDataSize());
}

static String imageId (const String& data) { return String::toHexString (data.hashCode64()); }

bool Model::loadImageFile (int space, const File& file)
{
    if (! isPositiveAndBelow (space, NUM_SPACES)) return false;
    const Image src = file.hasFileExtension ("png;jpg;jpeg") ? ImageFileFormat::loadFrom (file) : Image();
    const String data = imageToDataUrl (src);
    const Image img = dataUrlToImage (data);
    if (! img.isValid())
    {
        notifyToast ("Cannot read the image " + file.getFileName() + (images[(size_t) space].has() ? ": the one there stays." : "."));
        return false;
    }
    auto& im = images[(size_t) space];
    if (! im.has()) { im.amount = DEFAULT_IMAGE_AMOUNT; im.crop = false; }
    im.name = file.getFileName();
    im.data = data;
    im.id = imageId (data);
    im.image = img;
    notifySettings();
    notifyToast ("Space " + String (kSpaceNames[space]) + " image: " + im.name + ".");
    return true;
}

void Model::removeImage (int space)
{
    if (! isPositiveAndBelow (space, NUM_SPACES)) return;
    images[(size_t) space] = {};
    notifySettings();
}

void Model::setImageAmount (int space, float amount)
{
    if (! isPositiveAndBelow (space, NUM_SPACES)) return;
    images[(size_t) space].amount = jlimit (0.0f, 1.0f, amount);
    notifySettings();
}

void Model::setImageCrop (int space, bool crop)
{
    if (! isPositiveAndBelow (space, NUM_SPACES)) return;
    images[(size_t) space].crop = crop;
    notifySettings();
}

void Model::applyLook (const var& g)
{
    // v0.1.0 sessions had one field colour (top level) for both halves; now each space has its own (decision 24)
    const auto spacesVar = g["spaces"];
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        const var sp = spacesVar.isArray() && s < spacesVar.size() ? spacesVar[s] : var();
        const String hex = sp["backgroundColor"].isString() ? sp["backgroundColor"].toString() : g["backgroundColor"].toString();
        background[(size_t) s] = hexToColour (hex, DEFAULT_BACKGROUND[s]);
        // the space's image: decoded again only when it is another one
        const var iv = sp["image"];
        auto& im = images[(size_t) s];
        const String data = iv["data"].toString();
        if (! iv.isObject() || data.isEmpty()) { im = {}; continue; }
        const String id = iv["id"].isString() ? iv["id"].toString() : imageId (data);
        if (id != im.id || ! im.has())
        {
            im.image = dataUrlToImage (data);
            if (! im.has()) { im = {}; continue; }
        }
        im.name = iv["name"].toString();
        im.id = id;
        im.data = data;
        im.amount = (float) num (iv["amount"], 0.0, 1.0, DEFAULT_IMAGE_AMOUNT);
        im.crop = iv["fit"].toString() == "crop";
    }
    guidesVisible = g["guides"].isVoid() || (bool) g["guides"];
    grainMarks = g["grainMarks"].isVoid() || (bool) g["grainMarks"];
}

bool Model::applySessionJson (const var& data, const File& sessionFile)
{
    if (! data.isObject()) return false;
    if (data["app"].isString() && ! data["app"].toString().equalsIgnoreCase (SESSION_APP_ID)) return false;
    const auto spacesVar = data["spaces"];
    const auto* spaces = spacesVar.getArray();
    if (spaces == nullptr) return false;
    // in the plugin state the parameters (boxes, regions, On, volume) come from the APVTS part
    const bool setParams = ! restoringState;
    applyLook (data);
    if (setParams) setParam ("masterVolume", (float) num (data["masterVol"], MIN_DB, MAX_DB, 0));

    // sample index -> a library item, or a file to load, or missing
    Array<File> toLoad;
    StringArray missing;
    std::vector<SampleRef> refs;
    const auto samplesVar = data["samples"];
    if (const auto* sa = samplesVar.getArray())
        for (const auto& s : *sa)
        {
            SampleRef ref { s["name"].toString(), s["path"].toString() };
            if (ref.name.isEmpty()) ref.name = ref.path.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false);
            File f;
            if (File::isAbsolutePath (ref.path) && File (ref.path).existsAsFile()) f = File (ref.path);
            else if (sessionFile != File() && ref.name.isNotEmpty() && sessionFile.getSiblingFile (ref.name).existsAsFile())
                f = sessionFile.getSiblingFile (ref.name);   // moved together with the session file
            if (f != File()) ref.path = f.getFullPathName();
            bool loaded = false;
            for (auto& it : library) loaded |= it->path == ref.path;
            if (! loaded)
            {
                if (f != File()) { if (! toLoad.contains (f)) toLoad.add (f); }
                else if (ref.name.isNotEmpty()) missing.addIfNotAlreadyThere (ref.name);
            }
            refs.push_back (ref);
        }

    for (int s = 0; s < NUM_SPACES; ++s)
    {
        const var sp = s < spaces->size() ? (*spaces)[s] : var();
        spaceSampleId[(size_t) s] = 0;
        pending[(size_t) s].reset();
        const int idx = (int) num (sp["sample"], -1, 1e6, -1);
        if (idx >= 0 && idx < (int) refs.size())
        {
            if (auto* item = findSample (refs[(size_t) idx])) spaceSampleId[(size_t) s] = item->id;
            else pending[(size_t) s] = refs[(size_t) idx];
        }
        pushSpaceSample (s);
        const auto boxesVar = sp["boxes"];
        const auto* boxes = boxesVar.getArray();
        for (int b = 0; b < NUM_BOXES; ++b)
        {
            // by name (legend order as the fallback); a missing box goes to its default place
            var bv;
            if (boxes != nullptr)
            {
                for (const auto& v : *boxes) if (v["name"].toString() == kBoxes[b].name) bv = v;
                if (bv.isVoid() && b < boxes->size() && ! (*boxes)[b]["name"].isString()) bv = (*boxes)[b];
            }
            const float x = (float) num (bv["x"], 0, 1, kBoxes[b].defX[s]);
            const float y = (float) num (bv["y"], 0, 1, kBoxes[b].defY[s]);
            for (int axis = 0; axis < 2; ++axis)
            {
                const int prm = axis == 0 ? kBoxes[b].xParam : kBoxes[b].yParam;
                const float v = axis == 0 ? x : y;
                if (prm < 0) unused[s][b][axis] = v;
                else if (setParams)
                {
                    auto* p = apvts.getParameter (paramId (s, prm));
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (v);
                    p->endChangeGesture();
                }
            }
        }
        if (setParams)
        {
            const float cs = (float) num (sp["clip"]["start"], 0, 1, 0), ce = (float) num (sp["clip"]["end"], 0, 1, 1);
            if (ce - cs >= MIN_REGION) { setParam (clipStartId (s), cs); setParam (clipEndId (s), ce); }
            else { setParam (clipStartId (s), 0); setParam (clipEndId (s), 1); }
            setParam (onId (s), sp["on"].isVoid() || (bool) sp["on"] ? 1.0f : 0.0f);
            int grid = 0, scale = ixi::kDefaultScale;
            for (int i = 0; i < ixi::kNumPitchGrids; ++i) if (sp["pitchGrid"].toString() == ixi::kPitchGridIds[i]) grid = i;
            for (int i = 0; i < ixi::kNumScales; ++i) if (sp["scale"].toString() == ixi::kScales[i].id) scale = i;
            setParam (pitchGridId (s), (float) grid);
            setParam (scaleId (s), (float) scale);
        }
    }
    activeSpace = data["activeSpace"].toString() == "B" ? 1 : 0;
    selected.clear();

    if (! toLoad.isEmpty()) loadFilesAsync (toLoad, LoadKind::Restore, -1);
    notifyBoxes();
    notifySelection();
    notifySpaces();
    notifySettings();
    String note;
    if (! toLoad.isEmpty()) note << "loading " << toLoad.size() << " sample" << (toLoad.size() == 1 ? "" : "s");
    if (! missing.isEmpty()) note << (note.isEmpty() ? "" : DOT) << "missing: " << missing.joinIntoString (", ")
                                  << " (load them and the spaces link automatically)";
    lastSessionNote = note;
    return true;
}

String Model::selectSession (int index)
{
    lastSessionNote = {};
    String msg = store.select (index);
    if (lastSessionNote.isNotEmpty()) msg = msg.upToLastOccurrenceOf (".", false, false) + DOT + lastSessionNote + ".";
    notifySessions();
    return msg;
}

void Model::newSession()
{
    // boxes in the default layout, regions on the whole sounds, both spaces on; the library, the settings and
    // play stay (DESIGN §6)
    resetBoxes();
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        setParam (clipStartId (s), 0.0f);
        setParam (clipEndId (s), 1.0f);
        setParam (onId (s), 1.0f);
    }
    selected.clear();
    {
        const ScopedLock sl (store.lock);
        store.selected = {};
    }
    notifyBoxes();
    notifySelection();
    notifySpaces();
    notifySessions();
    notifyToast ("New session: boxes in the default layout, whole sounds, both spaces on (samples kept).");
}

void Model::resetToDefault()
{
    setParam ("masterVolume", 0.0f);
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        setParam (onId (s), 1.0f);
        setParam (pitchGridId (s), 0.0f);
        setParam (scaleId (s), (float) ixi::kDefaultScale);
        background[(size_t) s] = DEFAULT_BACKGROUND[s];
        images[(size_t) s] = {};
    }
    guidesVisible = true;
    grainMarks = true;
    notifySettings();
    notifySpaces();
    notifyToast ("Reset to default: every setting (boxes, samples and sessions kept).");
}

// ---------------------------------------------------------------- plugin state
ValueTree Model::toValueTree() const
{
    ValueTree v ("MODEL");
    v.setProperty ("recSource", kRecSourceIds[(int) recSource()], nullptr);
    v.setProperty ("recThreshold", recThresholdDb(), nullptr);
    v.setProperty ("openSampling", cardOpen[FoldSampling], nullptr);
    v.setProperty ("openSessions", cardOpen[FoldSessions], nullptr);
    v.setProperty ("openSettings", cardOpen[FoldSettings], nullptr);
    for (int i = 0; i < kNumRecSources; ++i)
        v.setProperty ("recGain_" + String (kRecSourceIds[i]), recGainDb ((RecSource) i), nullptr);
    v.setProperty ("session", JSON::toString (toSessionJson(), true), nullptr);
    store.toState (v);
    // each background image once in the state, by its id, however many sessions of the list use it (guide §3)
    auto pool = std::make_unique<DynamicObject>();
    auto strip = [&pool] (var session)
    {
        if (const auto* spaces = session["spaces"].getArray())
            for (auto& sp : *spaces)
                if (auto* io = sp["image"].getDynamicObject(); io != nullptr && io->getProperty ("data").toString().isNotEmpty())
                {
                    const String id = io->getProperty ("id").toString();
                    if (! pool->hasProperty (id)) pool->setProperty (id, io->getProperty ("data"));
                    io->removeProperty ("data");
                }
    };
    {
        const var current = JSON::parse (v["session"].toString());
        strip (current);
        v.setProperty ("session", JSON::toString (current, true), nullptr);
        const var list = JSON::parse (v["sessions"].toString());
        if (const auto* items = list.getArray())
            for (auto& item : *items) strip (item["data"]);
        v.setProperty ("sessions", JSON::toString (list, true), nullptr);
    }
    if (! pool->getProperties().isEmpty()) v.setProperty ("images", JSON::toString (var (pool.release()), true), nullptr);
    return v;
}

// puts the pooled image data back into the sessions of a plugin state
static void restoreImageData (ValueTree& v)
{
    const var pool = JSON::parse (v["images"].toString());
    if (! pool.isObject()) return;
    auto fill = [&pool] (var session)
    {
        if (const auto* spaces = session["spaces"].getArray())
            for (auto& sp : *spaces)
                if (auto* io = sp["image"].getDynamicObject(); io != nullptr && ! io->hasProperty ("data"))
                    io->setProperty ("data", pool[Identifier (io->getProperty ("id").toString())]);
    };
    const var current = JSON::parse (v["session"].toString());
    fill (current);
    v.setProperty ("session", JSON::toString (current, true), nullptr);
    const var list = JSON::parse (v["sessions"].toString());
    if (const auto* items = list.getArray())
        for (auto& item : *items) fill (item["data"]);
    if (v.hasProperty ("sessions")) v.setProperty ("sessions", JSON::toString (list, true), nullptr);
}

void Model::fromValueTree (const ValueTree& state)
{
    if (! state.hasType ("MODEL")) return;
    ValueTree v = state.createCopy();
    restoreImageData (v);
    if (! isRecorderActive())
    {
        const String id = v.getProperty ("recSource", kRecSourceIds[(int) RecSource::Input12]).toString();
        for (int i = 0; i < kNumRecSources; ++i) if (id == kRecSourceIds[i]) recorder.source = i;
    }
    recorder.thresholdDb = jlimit (kRecThresholdOff, 0.0f, (float) (double) v.getProperty ("recThreshold", kRecThresholdOff));
    cardOpen[FoldSampling] = (bool) v.getProperty ("openSampling", false);
    cardOpen[FoldSessions] = (bool) v.getProperty ("openSessions", false);
    cardOpen[FoldSettings] = (bool) v.getProperty ("openSettings", true);
    for (int i = 0; i < kNumRecSources; ++i)
        recorder.gainDb[i] = jlimit (kRecGainMinDb, kRecGainMaxDb,
                                     (float) (double) v.getProperty ("recGain_" + String (kRecSourceIds[i]), defaultRecGainDb (i)));
    notifyRecorder();
    store.fromState (v);
    notifySessions();
    const var data = JSON::parse (v.getProperty ("session").toString());
    if (data.isObject() && data["spaces"].isArray())
    {
        restoringState = true;
        applySessionJson (data, {});
        restoringState = false;
    }
}

} // namespace grainbox
