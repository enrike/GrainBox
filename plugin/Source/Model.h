// GrainBox — model (message thread): the two spaces and their boxes, the sample library, the selection, sessions
// and the bridge to the engine. Lives in the AudioProcessor, so it survives closing the editor (docs/DESIGN.md §5).
//
// A box's position IS its parameters' normalised values (decision 16): the host parameter of a used axis has a
// range whose 0..1 is the box coordinate, so dragging a box is a parameter gesture and automation moves the box.
// The three unused axes (Red X, Blue Y, Green X) are plain state.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>

#include <optional>
#include <set>

#include "dsp/GrainEngine.h"
#include "SampleRecorder.h"
#include "ixi/look/BackImage.h"
#include "ixi/session/SessionStore.h"

namespace grainbox
{

// ---------------------------------------------------------------- boxes (docs/DESIGN.md §3, legend order)
struct BoxDef
{
    const char* name;          // "Orange"
    juce::uint32 rgb;          // the original's colour
    juce::uint8 alpha;         // the original's alpha (255 or 122)
    int xParam, yParam;        // Param, or -1 for an unused axis
    float defX[NUM_SPACES], defY[NUM_SPACES];   // default layout (A, B)
    int original;              // index in the original's envelope view
};

inline constexpr BoxDef kBoxes[NUM_BOXES] = {
    { "Orange",      0xff8c00, 255, Dur,             TrigRate,       { 0.48f, 0.48f }, { 0.50f, 0.50f }, 0 },
    { "Pale orange", 0xcd7800, 122, DurRandWidth,    DurRandFreq,    { 0.05f, 0.05f }, { 0.17f, 0.30f }, 5 },
    { "Red",         0xe13436, 255, -1,              Rate,           { 0.33f, 0.40f }, { 0.75f, 0.75f }, 1 },
    { "Pale red",    0xcd3436, 122, RateRandWidth,   RateRandFreq,   { 0.10f, 0.10f }, { 0.20f, 0.18f }, 9 },
    { "Blue",        0x46649b, 255, Centre,          -1,             { 0.35f, 0.70f }, { 0.20f, 0.20f }, 2 },
    { "Pale blue",   0x46649b, 122, CentreRandWidth, CentreRandFreq, { 0.03f, 0.03f }, { 0.25f, 0.18f }, 4 },
    { "Yellow",      0xeeee00, 255, Pan,             Amp,            { 0.40f, 0.40f }, { 0.45f, 0.42f }, 3 },
    { "Green",       0x469b64, 255, -1,              RevVol,         { 0.50f, 0.50f }, { 0.10f, 0.10f }, 6 },
    { "Violet",      0x7f418a, 122, CombDelay,       CombDecay,      { 0.20f, 0.20f }, { 0.15f, 0.13f }, 7 },
    { "Teal",        0x2e8b7f, 122, ApDelay,         ApDecay,        { 0.30f, 0.30f }, { 0.10f, 0.10f }, 8 },
};
// dotted lines: each box and the box that randomises it; Green and the two reverb boxes (the original's connect)
inline constexpr int kConnections[5][2] = { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 7, 8 }, { 7, 9 } };
inline constexpr const char* kSpaceNames[NUM_SPACES] = { "A", "B" };

juce::Colour boxColour (int box);                 // with the original's alpha
inline int boxKey (int space, int box) { return space * NUM_BOXES + box; }
inline int keySpace (int key) { return key / NUM_BOXES; }
inline int keyBox (int key) { return key % NUM_BOXES; }

// ---------------------------------------------------------------- parameters (automatable, APVTS)
juce::String paramId (int space, int param);      // "a_dur"
juce::String clipStartId (int space);             // "a_clipStart"
juce::String clipEndId (int space);
juce::String onId (int space);                    // "a_on"
juce::String pitchGridId (int space);             // "a_pitchGrid"
juce::String scaleId (int space);                 // "a_scale"
float defaultParamValue (int space, int param);   // from the default layout
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
juce::String formatValue (int param, float value);
juce::String formatDb (float db);

constexpr int MAX_SAMPLE_MINUTES = 30;            // longer files are refused (guide §6: a damaged header can claim hours)
constexpr int NUM_PEAKS = 512;                     // waveform overview of a sample (field and Region)
// the field colour of each half: A white, B a little darker so the two spaces read apart (decision 24)
inline const juce::Colour DEFAULT_BACKGROUND[NUM_SPACES] = { juce::Colour (0xffffffff), juce::Colour (0xffe2e8f0) };

struct SampleRef { juce::String name, path; };

struct SampleItem
{
    int id = 0;
    juce::String name, path;
    double duration = 0;
    std::unique_ptr<SampleData> data;
    std::vector<float> peaks;                      // NUM_PEAKS, 0..1
    int engineSlot = -1;
};

class Model : private juce::Timer
{
public:
    Model (GrainEngine& engine, juce::AudioProcessorValueTreeState& apvts);
    ~Model() override;

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void boxesChanged() {}          // moved (by the user; host automation is read at the redraw)
        virtual void selectionChanged() {}      // also the active space
        virtual void spacesChanged() {}         // sample, On / Off, region
        virtual void libraryChanged() {}
        virtual void settingsChanged() {}
        virtual void sessionsChanged() {}
        virtual void recorderChanged() {}
        virtual void toast (const juce::String&, bool /*isError*/) {}
    };
    void addListener (Listener* l) { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }

    // ---- data ----
    std::vector<std::unique_ptr<SampleItem>> library;
    std::array<int, NUM_SPACES> spaceSampleId {};              // 0 = none
    std::array<std::optional<SampleRef>, NUM_SPACES> pending;  // sample of a session not loaded yet
    std::set<int> selected;                                    // box keys (both spaces)
    int activeSpace = 0;
    std::array<juce::Colour, NUM_SPACES> background { DEFAULT_BACKGROUND[0], DEFAULT_BACKGROUND[1] };

    // background image (guide §3 "Background image"), one per space (decision 31): only seen, never controls the sound.
    // Linked by the sessions and the plugin state, like the samples; read and scaled off the message and audio threads.
    struct SpaceImage
    {
        juce::String name, path;       // the path stays when the file is not there, so that saving again keeps the link
        juce::String data;             // only from sessions that carry a copy (data URL, no path): written back as it was
        juce::String id;               // which picture it is (link and date of the file, or hash of the copy); empty = no image
        float amount = ixi::BackImage::kDefaultAmount;   // mixed with the background colour, 0 … 1
        bool crop = false;             // Fit: Stretch (default) | Crop
        juce::Image image;             // invalid while it is read, or not found
        float brightness = 1.0f, cover = 1.0f;           // of the picture, for the ink on top
        bool has() const { return id.isNotEmpty(); }
        bool valid() const { return image.isValid(); }
    };
    std::array<SpaceImage, NUM_SPACES> images;
    bool isLoadingImage() const { return imageJobs > 0; }
    /** A PNG or JPG for a space, read in the background: a toast when done (an error when it cannot be read: the image there stays). */
    void loadImageFile (int space, const juce::File& file);
    void removeImage (int space);
    void setImageAmount (int space, float amount);
    void setImageCrop (int space, bool crop);
    /** The space reads as dark (colour and image together): white ink on it. */
    bool isSpaceDark (int space) const;
    bool guidesVisible = true;
    bool grainMarks = true;
    // cards that fold (guide §3): SAMPLING, SESSIONS, SETTINGS; the first time only SETTINGS is open. Plugin state only.
    enum FoldCard { FoldSpace, FoldSampling, FoldSessions, FoldSettings, NumFoldCards };
    static constexpr std::array<bool, NumFoldCards> CARDS_OPEN_AT_FIRST { true, false, false, true };
    std::array<bool, NumFoldCards> cardOpen = CARDS_OPEN_AT_FIRST;
    juce::StringArray cardOrder;                            // of the user; empty = the app's (decision 43)
    std::atomic<float> cpuLoad { 0.0f };                       // 0..1, set by the processor

    static bool isBuiltIn (const juce::String& path);   // the sound inside the app: "builtin:amiu"
    SampleItem* getSample (int id);
    const SampleItem* getSample (int id) const;
    const SampleItem* spaceSample (int space) const { return getSample (spaceSampleId[(size_t) space]); }
    juce::String spaceSampleName (int space) const;

    // ---- parameters ----
    juce::RangedAudioParameter* parameter (const juce::String& id) const { return apvts.getParameter (id); }
    float param (const juce::String& id) const;
    float spaceParam (int space, int p) const { return param (paramId (space, p)); }
    void setParam (const juce::String& id, float value);   // with a gesture, as a user edit

    // ---- boxes ----
    juce::Point<float> boxPos (int space, int box) const;   // 0..1, y up
    juce::String axisText (int space, int box, bool yAxis) const;   // "Grain duration 0.110 s", {} for an unused axis
    void beginBoxDrag (const std::set<int>& keys);
    void moveBoxes (const std::vector<std::pair<int, juce::Point<float>>>& positions);   // key -> new x, y (clamped)
    void endBoxDrag();
    void nudgeSelected (float dx, float dy);
    void resetBoxes();                                      // the default layout (parameters with gestures)

    void selectOnly (int key);
    void toggleSelected (int key);
    void setSelection (std::set<int> keys);
    void selectAllInActiveSpace();
    void clearSelection();
    void setActiveSpace (int space);
    void selectBoxInActiveSpace (int box);

    // ---- spaces ----
    bool isSpaceOn (int space) const { return param (onId (space)) >= 0.5f; }
    void setSpaceOn (int space, bool on);
    void toggleSpaceOn (int space);
    ixi::PitchGrid pitchGrid (int space) const;            // of the Red box's rate axis (decision 23)
    int scaleIndex (int space) const;
    void setPitchGrid (int space, ixi::PitchGrid g);
    void setScale (int space, int scale);
    /** Where a dragged box's y lands: the Red box on its space's pitch grid (heightPx: the half's box range). */
    float snapBoxY (int space, int box, float y, float heightPx) const;
    void setSpaceSample (int space, int sampleId);
    bool hasSound (int space) const { return spaceSample (space) != nullptr || pending[(size_t) space].has_value(); }
    void copySpace (int from, int to, bool all);             // the sound and its region; all: also the boxes and the grid (decision 37)
    std::pair<float, float> region (int space) const;
    void setRegion (int space, float start, float end);      // in a gesture opened by the caller, or plain

    // ---- play ----
    bool isPlaying() const { return param ("play") >= 0.5f; }
    void setPlaying (bool on) { setParam ("play", on ? 1.0f : 0.0f); }
    void togglePlay() { setPlaying (! isPlaying()); }

    // ---- engine read-back (UI) ----
    int grainsInUse() const;
    int engineGrains (int space) const { return engine.status.grains[(size_t) space].load (std::memory_order_relaxed); }
    void takePeaks (float& l, float& r);
    bool popGrainEvent (GrainEvent& e) { return engine.events.pop (e); }

    // ---- library ----
    void importAudioFiles (const juce::Array<juce::File>& files, int targetSpace = -1);
    void deleteSample (int sampleId);
    void deleteAllSamples();
    bool isLoading() const { return loadingJobs > 0; }

    // ---- SAMPLING card (SampleRecorder.h) ----
    SampleRecorder recorder;
    RecSource recSource() const { return (RecSource) recorder.source.load(); }
    void setRecSource (RecSource s);
    float recThresholdDb() const { return recorder.thresholdDb.load(); }
    void setRecThresholdDb (float db);
    float recGainDb (RecSource s) const { return recorder.gainDb[(int) s].load(); }
    void setRecGainDb (RecSource s, float db);
    bool isRecorderActive() const { return recorder.getState() != SampleRecorder::State::Idle; }
    void toggleRecorder();
    void startRecorder();
    void stopRecorder();
    bool stopRecorderIfRateChanged();
    bool isLimiterOn() const { return param ("limiter") >= 0.5f; }
    std::function<float()> takeLimiterDb;          // how much the limiter has turned down since the last call, 0 or less (set by the processor; only the panel asks)
    juce::File recordingsDir;                      // empty = Music/GrainBox/recordings (tests use another)
    juce::File recordingsFolder() const;
    juce::File nextRecordingFile() const;

    // ---- sessions (ixi::SessionStore) and plugin state ----
    ixi::SessionStore store { "GrainBox" };
    juce::var toSessionJson() const;
    bool applySessionJson (const juce::var& data, const juce::File& sessionFile);
    juce::String selectSession (int index);        // applies a stored session; returns the toast message (an error: store.messageIsError)
    juce::String lastSessionNote;
    juce::String currentSampleName() const;        // for the suggested session file name
    void newSession();
    void resetToDefault();
    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree& v);

    void notifyBoxes()     { listeners.call ([] (Listener& l) { l.boxesChanged(); }); }
    void notifySelection() { listeners.call ([] (Listener& l) { l.selectionChanged(); }); }
    void notifySpaces()    { listeners.call ([] (Listener& l) { l.spacesChanged(); }); }
    void notifySettings()  { listeners.call ([] (Listener& l) { l.settingsChanged(); }); }
    void notifySessions()  { listeners.call ([] (Listener& l) { l.sessionsChanged(); }); }
    void notifyRecorder()  { listeners.call ([] (Listener& l) { l.recorderChanged(); }); }
    void notifyToast (const juce::String& s, bool isError = false) { listeners.call ([&s, isError] (Listener& l) { l.toast (s, isError); }); }

    juce::AudioFormatManager formats;

private:
    void timerCallback() override;
    void defaultSettings();                        // new session and reset to default
    enum class LoadKind { Restore, User, Recording };
    void loadFilesAsync (juce::Array<juce::File> files, LoadKind kind, int targetSpace);
    void onFilesLoaded (std::vector<std::unique_ptr<SampleItem>> items, LoadKind kind, int targetSpace, const juce::StringArray& problems);
    SampleItem* findSample (const SampleRef& ref);
    SampleItem* addBuiltInSound();                 // the one there is, or a new one; nullptr: no room
    void removeBuiltInSound();
    int relinkPending();
    void retire (std::unique_ptr<SampleItem> item);
    void pushSpaceSample (int space);
    void setAxis (int space, int box, bool yAxis, float v, bool notifyHost);
    void applyLook (const juce::var& session, const juce::File& sessionFile, bool keepImages);
    void readImage (int space, std::function<ixi::BackImage::Picture()> read, std::function<void (ixi::BackImage::Picture)> done);
    void setImage (int space, const ixi::BackImage::Picture&);
    juce::var imageToJson (int space) const;
    void imageFromJson (int space, const juce::var&, const juce::File& sessionFile);

    GrainEngine& engine;
    juce::AudioProcessorValueTreeState& apvts;
    juce::ListenerList<Listener> listeners;

    float unused[NUM_SPACES][NUM_BOXES][2] {};     // positions of the unused axes (state)
    std::vector<juce::RangedAudioParameter*> gesture;   // parameters of the current box drag
    int nextSampleId = 1;
    std::vector<int> freeSampleSlots;
    bool restoringState = false;
    int loadingJobs = 0;
    bool recordingCut = false;                     // the recording being loaded ended because the sample rate changed
    std::array<int, NUM_SPACES> imageRequest {};   // only the last request of each space counts
    int imageJobs = 0;
    juce::StringArray missingImages;               // of the session being applied
    bool lastSessionMisses = false;                // a sample or an image not found
    bool lastSessionSilent = false;                // a preset with no sound in either space: the next one loaded goes to both

    // retired samples: freed once no grain uses them (status.retiredRefs == 0 after a few blocks)
    std::vector<std::unique_ptr<SampleItem>> graveyard;
    int64_t graveyardFrames = 0;

    juce::ThreadPool loader { juce::ThreadPoolOptions {}.withNumberOfThreads (1).withThreadName ("GrainBox loader") };

    JUCE_DECLARE_WEAK_REFERENCEABLE (Model)
    JUCE_DECLARE_NON_COPYABLE (Model)
};

} // namespace grainbox
