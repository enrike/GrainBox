// GrainBox — model. SPDX-License-Identifier: GPL-3.0-or-later
#include "Model.h"

#include <BinaryData.h>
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
    const float r = std::round (db * 10.0f) / 10.0f;   // first round, then the sign: 1e-17 is not "+0.0"
    return (r > 0 ? "+" : "") + String (exactlyEqual (r, 0.0f) ? 0.0f : r, 1) + " dB";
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
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "limiter", 1 }, "Limiter", true));   // last: the order of the others stays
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
    // the four presets (guide §5 "Presets"): sessions without samples, each space keeps its sound
    store.addPreset ("1 Calm.json",    BinaryData::_1_Calm_json,    BinaryData::_1_Calm_jsonSize);
    store.addPreset ("2 Rhythm.json",  BinaryData::_2_Rhythm_json,  BinaryData::_2_Rhythm_jsonSize);
    store.addPreset ("3 Melody.json",  BinaryData::_3_Melody_json,  BinaryData::_3_Melody_jsonSize);
    store.addPreset ("4 Extreme.json", BinaryData::_4_Extreme_json, BinaryData::_4_Extreme_jsonSize);
    // the first start sounds; a saved state then brings its own library
    if (auto* item = addBuiltInSound())
        for (int s = 0; s < NUM_SPACES; ++s) { spaceSampleId[(size_t) s] = item->id; pushSpaceSample (s); }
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

void Model::copySpace (int from, int to, bool all)
{
    if (from == to || from < 0 || to < 0 || from >= NUM_SPACES || to >= NUM_SPACES) return;
    const bool sound = hasSound (from);
    if (! sound && ! all) return;
    auto copyParam = [this] (const String& a, const String& b)
    {
        auto* p = apvts.getParameter (b);
        p->beginChangeGesture();
        p->setValueNotifyingHost (apvts.getParameter (a)->getValue());
        p->endChangeGesture();
    };
    if (sound)   // without one the other space keeps its own
    {
        spaceSampleId[(size_t) to] = spaceSampleId[(size_t) from];
        pending[(size_t) to] = pending[(size_t) from];
        copyParam (clipStartId (from), clipStartId (to));
        copyParam (clipEndId (from), clipEndId (to));
        pushSpaceSample (to);
    }
    if (all)   // the boxes are the space's settings; On / Off, background and image stay
    {
        for (int p = 0; p < kNumParams; ++p) copyParam (paramId (from, p), paramId (to, p));
        for (int b = 0; b < NUM_BOXES; ++b)
            for (int i = 0; i < 2; ++i) unused[to][b][i] = unused[from][b][i];
        copyParam (pitchGridId (from), pitchGridId (to));
        copyParam (scaleId (from), scaleId (to));
        notifyBoxes();
    }
    notifySpaces();
    const String a = String ("pace ") + kSpaceNames[from], b = String (" copied to space ") + kSpaceNames[to] + ".";
    notifyToast (all ? "S" + a + b : "Sound of s" + a + " (" + spaceSampleName (from) + ")" + b);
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
    if (files.isEmpty()) { notifyToast ("No valid audio files found.", true); return; }
    struct NaturalSort { static int compareElements (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName()); } };
    NaturalSort sorter;
    files.sort (sorter);
    loadFilesAsync (files, LoadKind::User, targetSpace);
}

/** The sound and its waveform; nullptr if it cannot be read or stop() says so. It may throw std::bad_alloc. */
static std::unique_ptr<SampleItem> decodeSample (AudioFormatReader& reader, const std::function<bool()>& stop)
{
    const int len = (int) reader.lengthInSamples;
    const int nch = std::min (2, (int) reader.numChannels);
    auto item = std::make_unique<SampleItem>();
    item->duration = len / reader.sampleRate;
    auto d = std::make_unique<SampleData>();
    d->len = len;
    d->sr = reader.sampleRate;
    // read in chunks of 1M frames, mixed to mono on the way (decision 10): no whole-file stereo buffer
    d->mono.assign ((size_t) len, 0.0f);
    AudioBuffer<float> chunk (nch, std::min (len, 1 << 20));
    for (int pos = 0; pos < len; pos += chunk.getNumSamples())
    {
        if (stop()) return nullptr;
        const int m = std::min (chunk.getNumSamples(), len - pos);
        if (! reader.read (&chunk, 0, m, pos, true, nch > 1)) return nullptr;
        const float* l = chunk.getReadPointer (0);
        const float* r = chunk.getReadPointer (nch > 1 ? 1 : 0);
        float* out = d->mono.data() + pos;
        if (nch > 1) for (int i = 0; i < m; ++i) out[i] = 0.5f * (l[i] + r[i]);
        else std::copy (l, l + m, out);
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
    return item;
}

// ---------------------------------------------------------------- the sound inside the app (guide §4, decision 42)
static const char* const BUILT_IN_NAME = "amiu";       // written in the sessions: do not change it after a release
static const char* const BUILT_IN_PREFIX = "builtin:";

bool Model::isBuiltIn (const String& path) { return path == String (BUILT_IN_PREFIX) + BUILT_IN_NAME; }

/** The name kept in the sessions: the file's, or the sound's own when it is inside the app. */
static String fileNameOf (const SampleItem& s) { return Model::isBuiltIn (s.path) ? s.name : File (s.path).getFileName(); }

SampleItem* Model::addBuiltInSound()
{
    for (auto& it : library) if (isBuiltIn (it->path)) return it.get();
    if (freeSampleSlots.empty()) return nullptr;
    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (std::make_unique<MemoryInputStream> (BinaryData::amiu_aif, (size_t) BinaryData::amiu_aifSize, false)));
    if (reader == nullptr) return nullptr;
    std::unique_ptr<SampleItem> item;
    try { item = decodeSample (*reader, [] { return false; }); } catch (const std::bad_alloc&) {}
    if (item == nullptr) return nullptr;
    item->name = BUILT_IN_NAME;
    item->path = String (BUILT_IN_PREFIX) + BUILT_IN_NAME;
    item->id = nextSampleId++;
    item->engineSlot = freeSampleSlots.back();
    freeSampleSlots.pop_back();
    engine.samples[(size_t) item->engineSlot].store (item->data.get(), std::memory_order_release);
    library.push_back (std::move (item));
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    return library.back().get();
}

void Model::removeBuiltInSound()
{
    const auto it = std::find_if (library.begin(), library.end(), [] (auto& s) { return isBuiltIn (s->path); });
    if (it == library.end()) return;
    for (int s = 0; s < NUM_SPACES; ++s) if (spaceSampleId[(size_t) s] == (*it)->id) spaceSampleId[(size_t) s] = 0;
    engine.samples[(size_t) (*it)->engineSlot].store (nullptr, std::memory_order_release);
    for (int s = 0; s < NUM_SPACES; ++s) pushSpaceSample (s);
    freeSampleSlots.push_back ((*it)->engineSlot);
    retire (std::move (*it));
    library.erase (it);
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
}

void Model::loadFilesAsync (Array<File> files, LoadKind kind, int targetSpace)
{
    WeakReference<Model> weak (this);
    auto* fmt = &formats;
    ++loadingJobs;
    loader.addJob ([weak, files, kind, fmt, targetSpace]
    {
        auto items = std::make_shared<std::vector<std::unique_ptr<SampleItem>>>();
        auto problems = std::make_shared<StringArray>();
        // the processor is going away (removeAllJobs): stop between files and chunks
        auto exiting = [] { auto* job = ThreadPoolJob::getCurrentThreadPoolJob(); return job != nullptr && job->shouldExit(); };
        for (auto& f : files)
        {
            if (exiting()) return;
            std::unique_ptr<AudioFormatReader> reader (fmt->createReaderFor (f));
            if (reader == nullptr || reader->lengthInSamples < 2 || reader->sampleRate <= 0)
            {
                problems->add (f.getFileName() + " could not be read");
                continue;
            }
            // a damaged header (FLAC, Ogg) can claim hours, and the whole file is decoded to float: refuse long files
            if ((double) reader->lengthInSamples > MAX_SAMPLE_MINUTES * 60.0 * std::min (reader->sampleRate, 192000.0))
            {
                problems->add (f.getFileName() + " is longer than " + String (MAX_SAMPLE_MINUTES) + " minutes");
                continue;
            }
            std::unique_ptr<SampleItem> item;
            try { item = decodeSample (*reader, exiting); }
            catch (const std::bad_alloc&)   // an exception on the loader thread would end the app or the host
            {
                problems->add (f.getFileName() + ": not enough memory");
                continue;
            }
            if (item == nullptr)
            {
                if (exiting()) return;
                problems->add (f.getFileName() + " could not be read");
                continue;
            }
            item->name = f.getFileNameWithoutExtension();
            item->path = f.getFullPathName();
            items->push_back (std::move (item));
        }
        MessageManager::callAsync ([weak, items, problems, kind, targetSpace]
        {
            if (auto* m = weak.get()) m->onFilesLoaded (std::move (*items), kind, targetSpace, *problems);
        });
    });
}

void Model::onFilesLoaded (std::vector<std::unique_ptr<SampleItem>> items, LoadKind kind, int targetSpace, const StringArray& problems)
{
    loadingJobs = std::max (0, loadingJobs - 1);
    if (items.empty())
    {
        if (! problems.isEmpty()) notifyToast ("Not loaded: " + problems.joinIntoString (", ") + ".", true);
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
        if (! problems.isEmpty()) notifyToast ("Not loaded: " + problems.joinIntoString (", ") + ".", true);
        for (int s = 0; s < NUM_SPACES; ++s) pushSpaceSample (s);
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
        notifySpaces();
        return;
    }
    if (added.empty()) { notifyToast ("The library is full (" + String (MAX_SAMPLES) + " samples).", true); return; }

    // the first one goes to the target space (the half it was dropped on, else the active space); a space with no
    // sound takes the next one loaded (or the same one), so both spaces sound after the first load
    const int target = targetSpace >= 0 ? targetSpace : activeSpace;
    auto* first = added.front();
    spaceSampleId[(size_t) target] = first->id;
    pending[(size_t) target].reset();
    StringArray filled { kSpaceNames[target] };
    size_t next = 1;
    for (int s = 0; s < NUM_SPACES; ++s)
        if (s != target && spaceSample (s) == nullptr && (! pending[(size_t) s] || lastSessionSilent))   // after a silent preset, to both
        {
            pending[(size_t) s].reset();
            auto* item = next < added.size() ? added[next++] : first;
            spaceSampleId[(size_t) s] = item->id;
            filled.add (kSpaceNames[s]);
        }
    lastSessionSilent = false;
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
    if (! problems.isEmpty()) msg << DOT << "not loaded: " << problems.joinIntoString (", ");
    const bool cut = kind == LoadKind::Recording && std::exchange (recordingCut, false);
    if (cut) msg = "Sampling stopped: the sample rate changed. " + msg;
    notifyToast (msg + ".", cut || full > 0 || ! problems.isEmpty());
}

SampleItem* Model::findSample (const SampleRef& ref)
{
    for (auto& s : library) if (ref.path.isNotEmpty() && s->path == ref.path) return s.get();
    // by its name only when the file is not there: another computer's rec-001.wav is not this one's
    if (File::isAbsolutePath (ref.path) && File (ref.path).existsAsFile()) return nullptr;
    for (auto& s : library)
        if (ref.name.isNotEmpty() && (fileNameOf (*s).equalsIgnoreCase (ref.name) || s->name.equalsIgnoreCase (ref.name)))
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
        if (src != RecSource::InputPlusOutput) { notifyToast (msg + ", or record the GrainBox output.", true); return; }
        notifyToast (msg + ": recording the GrainBox output only.");
    }
    String error;
    if (! recorder.start (nextRecordingFile(), error)) { notifyToast ("Cannot record: " + error, true); return; }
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

bool Model::stopRecorderIfRateChanged()
{
    if (! recorder.rateChanged()) return false;
    const File f = recorder.stop();
    notifyRecorder();
    notifyToast ("Sampling stopped: the sample rate changed.", true);
    if (f.existsAsFile()) { recordingCut = true; loadFilesAsync ({ f }, LoadKind::Recording, activeSpace); }   // it says so again when it is in the library
    return true;
}

// ---------------------------------------------------------------- sessions
String Model::currentSampleName() const
{
    for (int s = 0; s < NUM_SPACES; ++s)
        if (const auto* item = spaceSample (s)) return fileNameOf (*item);
    return library.empty() ? String() : fileNameOf (*library.front());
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
    for (auto& s : library) addPath (s->path, fileNameOf (*s));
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
        if (images[(size_t) s].has()) o->setProperty ("image", imageToJson (s));
        o->setProperty ("pitchGrid", ixi::kPitchGridIds[(int) pitchGrid (s)]);
        o->setProperty ("scale", ixi::kScales[scaleIndex (s)].id);
        spaces.add (var (o.release()));
    }
    root->setProperty ("spaces", spaces);
    root->setProperty ("activeSpace", kSpaceNames[activeSpace]);
    root->setProperty ("guides", guidesVisible);
    root->setProperty ("grainMarks", grainMarks);
    root->setProperty ("masterVol", std::round (param ("masterVolume") * 10.0f) / 10.0f);
    root->setProperty ("limiter", isLimiterOn());
    return var (root.release());
}

// ---------------------------------------------------------------- background image (guide §3, decision 31)
bool Model::isSpaceDark (int space) const
{
    const auto& im = images[(size_t) space];
    const float mix = im.valid() ? im.amount * im.cover : 0.0f;
    return background[(size_t) space].getPerceivedBrightness() * (1.0f - mix) + im.brightness * mix < 0.5f;
}

/** Decoding and scaling are slow: on the loader's thread. Only the last request of each space counts. */
void Model::readImage (int space, std::function<ixi::BackImage::Picture()> read, std::function<void (ixi::BackImage::Picture)> done)
{
    WeakReference<Model> weak (this);
    const int request = ++imageRequest[(size_t) space];
    ++imageJobs;
    loader.addJob ([weak, space, request, read, done]
    {
        auto picture = read();
        MessageManager::callAsync ([weak, space, request, done, picture]
        {
            auto* m = weak.get();
            if (m == nullptr) return;
            --m->imageJobs;
            if (request == m->imageRequest[(size_t) space]) done (picture);
        });
    });
}

/** Changes when the file does, so that a corrected score is read again. */
static String linkId (const File& f) { return f.getFullPathName() + "|" + String (f.getLastModificationTime().toMilliseconds()); }
/** The same for the copy inside a session. */
static String copyId (const String& data) { return "i" + String::toHexString (data.hashCode64()); }

void Model::setImage (int space, const ixi::BackImage::Picture& p)
{
    auto& im = images[(size_t) space];
    im.image = p.image;
    im.brightness = p.brightness;
    im.cover = p.cover;
    notifySettings();
}

void Model::loadImageFile (int space, const File& file)
{
    if (! isPositiveAndBelow (space, NUM_SPACES)) return;
    readImage (space, [file] { return ixi::BackImage::load (file); },
               [this, space, file] (ixi::BackImage::Picture p)
               {
                   auto& im = images[(size_t) space];
                   if (! p.ok())
                   {
                       notifyToast ("Could not read \"" + file.getFileName() + "\" as an image (PNG or JPG)"
                                    + String (im.valid() ? ": the image of space " + String (kSpaceNames[space]) + " stays." : "."), true);
                       return;
                   }
                   im.name = file.getFileName();
                   im.path = file.getFullPathName();
                   im.data = {};
                   im.id = linkId (file);
                   setImage (space, p);
                   notifyToast ("Background image of space " + String (kSpaceNames[space]) + ": \"" + im.name + "\". Amount and Fit are in SETTINGS.");
               });
}

void Model::removeImage (int space)
{
    if (! isPositiveAndBelow (space, NUM_SPACES)) return;
    ++imageRequest[(size_t) space];   // one still being read does not come back
    images[(size_t) space] = {};
    notifySettings();
}

var Model::imageToJson (int space) const
{
    const auto& im = images[(size_t) space];
    auto* o = new DynamicObject();
    var v (o);
    if (im.data.isEmpty()) o->setProperty ("path", im.path);
    o->setProperty ("name", im.name);
    o->setProperty ("amount", std::round (im.amount * 10000.0) / 10000.0);
    o->setProperty ("fit", im.crop ? "crop" : "stretch");
    if (im.data.isNotEmpty()) o->setProperty ("data", im.data);
    return v;
}

void Model::imageFromJson (int space, const var& v, const File& sessionFile)
{
    ++imageRequest[(size_t) space];
    auto& im = images[(size_t) space];
    String name;
    const File file = ixi::SessionStore::resolveFile (v, sessionFile, name);
    const String path = v["path"].toString(), data = path.isEmpty() ? v["data"].toString() : String();
    if (! v.isObject() || (name.isEmpty() && data.isEmpty())) { im = {}; return; }

    const bool found = data.isNotEmpty() || file != File();
    const String id = data.isNotEmpty() ? copyId (data) : found ? linkId (file) : "missing|" + path + "|" + name;
    if (im.id != id) im.image = {};
    im.id = id;
    im.name = name;
    im.path = data.isEmpty() && found ? file.getFullPathName() : path;
    im.data = data;
    im.amount = (float) num (v["amount"], 0, 1, ixi::BackImage::kDefaultAmount);
    im.crop = v["fit"].toString() == "crop";
    if (! found) { missingImages.addIfNotAlreadyThere (name); return; }   // the plain colour; the link stays
    if (im.valid()) return;
    readImage (space, [data, file] { return data.isNotEmpty() ? ixi::BackImage::unpack (data) : ixi::BackImage::load (file); },
               [this, space, name] (ixi::BackImage::Picture p)
               {
                   if (p.ok()) setImage (space, p);
                   else notifyToast ("Could not read the background image \"" + name + "\".", true);
               });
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

void Model::applyLook (const var& g, const File& sessionFile, bool keepImages)
{
    // v0.1.0 sessions had one field colour (top level) for both halves; now each space has its own (decision 24)
    const auto spacesVar = g["spaces"];
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        const var sp = spacesVar.isArray() && s < spacesVar.size() ? spacesVar[s] : var();
        const String hex = sp["backgroundColor"].isString() ? sp["backgroundColor"].toString() : g["backgroundColor"].toString();
        background[(size_t) s] = hexToColour (hex, DEFAULT_BACKGROUND[s]);
        // a preset without an image leaves the user's (guide §5)
        if (! keepImages || sp.hasProperty ("image")) imageFromJson (s, sp["image"], sessionFile);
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
    // without the `samples` key (a preset; saved sessions always write it) each space keeps its sound and its image
    const bool keepSounds = ! data.hasProperty ("samples");
    missingImages.clear();
    applyLook (data, sessionFile, keepSounds);
    if (setParams)
    {
        setParam ("masterVolume", (float) num (data["masterVol"], MIN_DB, MAX_DB, 0));
        setParam ("limiter", data["limiter"].isVoid() || (bool) data["limiter"] ? 1.0f : 0.0f);   // older sessions and the presets: on
    }

    // sample index -> a library item, or a file to load, or missing
    Array<File> toLoad;
    StringArray missing;
    std::vector<SampleRef> refs;
    const auto samplesVar = data["samples"];
    if (const auto* sa = samplesVar.getArray())
        for (const auto& s : *sa)
        {
            SampleRef ref { s["name"].toString(), s["path"].toString() };
            if (isBuiltIn (ref.path) && addBuiltInSound() != nullptr) { refs.push_back (ref); continue; }
            const File f = ixi::SessionStore::resolveFile (s, sessionFile, ref.name);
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
        if (! keepSounds)
        {
            spaceSampleId[(size_t) s] = 0;
            pending[(size_t) s].reset();
        }
        const int idx = keepSounds ? -1 : (int) num (sp["sample"], -1, 1e6, -1);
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
    if (keepSounds)   // a space without a sound takes the other one's, or the first of the library
        for (int s = 0; s < NUM_SPACES; ++s)
            if (spaceSample (s) == nullptr && ! pending[(size_t) s] && ! library.empty())
            {
                const auto* other = spaceSample (1 - s);
                spaceSampleId[(size_t) s] = other != nullptr ? other->id : library.front()->id;
                pushSpaceSample (s);
            }
    lastSessionSilent = keepSounds && loadingJobs == 0 && spaceSample (0) == nullptr && spaceSample (1) == nullptr;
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
    if (! missingImages.isEmpty())
    {
        const String names = missingImages.joinIntoString (", ");
        note << (note.isEmpty() ? "" : DOT) << "background image not found: " << names;
        if (restoringState) notifyToast ("Background image not found: " + names + ".", true);
    }
    lastSessionNote = note;
    lastSessionMisses = ! missing.isEmpty() || ! missingImages.isEmpty();
    return true;
}

String Model::selectSession (int index)
{
    lastSessionNote = {};
    lastSessionMisses = false;
    bool preset = false;
    {
        const ScopedLock sl (store.lock);
        const auto it = store.sessions.find (store.keyAt (index));
        preset = it != store.sessions.end() && it->second.preset;
    }
    String msg = store.select (index);
    if (lastSessionMisses) store.messageIsError = true;   // told by the note below
    if (preset && msg.startsWith ("Session ")) msg = "Preset " + msg.fromFirstOccurrenceOf (" ", false, false);
    if (preset && lastSessionSilent) msg << " Load a sample to hear it.";
    if (lastSessionNote.isNotEmpty()) msg = msg.upToLastOccurrenceOf (".", false, false) + DOT + lastSessionNote + ".";
    notifySessions();
    return msg;
}

void Model::newSession()
{
    // boxes in the default layout, regions on the whole sounds and the default settings, as in the other apps;
    // the library and play stay (DESIGN §6)
    resetBoxes();
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        setParam (clipStartId (s), 0.0f);
        setParam (clipEndId (s), 1.0f);
    }
    defaultSettings();
    selected.clear();
    lastSessionSilent = false;
    {
        const ScopedLock sl (store.lock);
        store.selected = {};
    }
    notifyBoxes();
    notifySelection();
    notifySpaces();
    notifySettings();
    notifySessions();
    notifyToast ("New session: boxes in the default layout, whole sounds, default settings (samples kept).");
}

void Model::defaultSettings()
{
    setParam ("masterVolume", 0.0f);
    setParam ("limiter", 1.0f);
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        setParam (onId (s), 1.0f);
        setParam (pitchGridId (s), 0.0f);
        setParam (scaleId (s), (float) ixi::kDefaultScale);
        background[(size_t) s] = DEFAULT_BACKGROUND[s];
        removeImage (s);
    }
    guidesVisible = true;
    grainMarks = true;
}

void Model::resetToDefault()
{
    defaultSettings();
    cardOpen = CARDS_OPEN_AT_FIRST;   // the panel too; `new session` leaves it as it is (guide §3)
    cardOrder.clear();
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
    v.setProperty ("openSpace", cardOpen[FoldSpace], nullptr);
    v.setProperty ("openSampling", cardOpen[FoldSampling], nullptr);
    v.setProperty ("openSessions", cardOpen[FoldSessions], nullptr);
    v.setProperty ("openSettings", cardOpen[FoldSettings], nullptr);
    if (! cardOrder.isEmpty()) v.setProperty ("cardOrder", cardOrder.joinIntoString (","), nullptr);
    for (int i = 0; i < kNumRecSources; ++i)
        v.setProperty ("recGain_" + String (kRecSourceIds[i]), recGainDb ((RecSource) i), nullptr);
    v.setProperty ("session", JSON::toString (toSessionJson(), true), nullptr);
    store.toState (v);
    return v;
}

// states saved before the images were linked keep their copies apart, once each (`images`, by id): back into their sessions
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
    cardOpen[FoldSpace] = (bool) v.getProperty ("openSpace", true);
    cardOpen[FoldSampling] = (bool) v.getProperty ("openSampling", false);
    cardOpen[FoldSessions] = (bool) v.getProperty ("openSessions", false);
    cardOpen[FoldSettings] = (bool) v.getProperty ("openSettings", true);
    cardOrder = StringArray::fromTokens (v["cardOrder"].toString(), ",", "");
    for (int i = 0; i < kNumRecSources; ++i)
        recorder.gainDb[i] = jlimit (kRecGainMinDb, kRecGainMaxDb,
                                     (float) (double) v.getProperty ("recGain_" + String (kRecSourceIds[i]), defaultRecGainDb (i)));
    notifyRecorder();
    store.fromState (v);
    notifySessions();
    const var data = JSON::parse (v.getProperty ("session").toString());
    if (data.isObject() && data["spaces"].isArray())
    {
        // the sound inside the app is only for the first start: a state without it (deleted, or older) does not get it
        bool hasBuiltIn = false;
        if (const auto* sa = data["samples"].getArray()) for (const auto& e : *sa) hasBuiltIn |= isBuiltIn (e["path"].toString());
        if (! hasBuiltIn) removeBuiltInSound();
        restoringState = true;
        applySessionJson (data, {});
        restoringState = false;
    }
}

} // namespace grainbox
