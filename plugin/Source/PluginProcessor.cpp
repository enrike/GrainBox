// GrainBox — AudioProcessor. SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

// Audio input only for the SAMPLING card (never sent to the output). The Standalone opens the sound card's
// inputs; in a plugin the input bus starts disabled and the host enables it when it can feed an instrument.
// The AU (an instrument, aumu) gets no input: auval and most AU hosts expect none. Same as Lauki.
AudioProcessor::BusesProperties GrainBoxProcessor::makeBuses()
{
    auto buses = BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true);
    const auto wrapper = PluginHostType::getPluginLoadedAs();
    if (wrapper == AudioProcessor::wrapperType_AudioUnit) return buses;
    return buses.withInput ("Input", AudioChannelSet::stereo(), wrapper == AudioProcessor::wrapperType_Standalone);
}

GrainBoxProcessor::GrainBoxProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "PARAMS", grainbox::createParameterLayout())
{
    pPlay = apvts.getRawParameterValue ("play");
    pMaster = apvts.getRawParameterValue ("masterVolume");
    pLimiter = apvts.getRawParameterValue ("limiter");
    model.takeLimiterDb = [this] { return limiter.takeReductionDb(); };
    for (int s = 0; s < grainbox::NUM_SPACES; ++s)
    {
        auto& sp = pSpace[(size_t) s];
        for (int p = 0; p < grainbox::kNumParams; ++p) sp.v[(size_t) p] = apvts.getRawParameterValue (grainbox::paramId (s, p));
        sp.clipStart = apvts.getRawParameterValue (grainbox::clipStartId (s));
        sp.clipEnd = apvts.getRawParameterValue (grainbox::clipEndId (s));
        sp.on = apvts.getRawParameterValue (grainbox::onId (s));
        sp.pitchGrid = apvts.getRawParameterValue (grainbox::pitchGridId (s));
        sp.scale = apvts.getRawParameterValue (grainbox::scaleId (s));
    }
    writerThread.startThread();
    if (auto* mm = MessageManager::getInstanceWithoutCreating(); mm != nullptr && mm->isThisTheMessageThread())
        refreshStateCache();
    else
        triggerAsyncUpdate();
    startTimer (1000);
}

GrainBoxProcessor::~GrainBoxProcessor()
{
    destructionLock = ixi::TimedMessageLock::ifNeeded();
    stopTimer();
    cancelPendingUpdate();
    stopRecording();
    writerThread.stopThread (2000);
}

void GrainBoxProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sampleRate = sampleRate > 0 ? sampleRate : 44100.0;   // as the recorder does
    const bool another = ! exactlyEqual (currentSampleRate.exchange (sampleRate), sampleRate);
    monoScratch.setSize (2, std::max (1, samplesPerBlock) * 2, false, true, false);
    engine.prepare (sampleRate);
    limiter.prepare (sampleRate);
    setLatencySamples (ixi::Limiter::latency (sampleRate));   // the same with the limiter off
    loadMeasurer.reset (sampleRate, std::max (1, samplesPerBlock));
    model.recorder.prepare (sampleRate, samplesPerBlock);
    if (another && (recording.load() || model.recorder.rateChanged())) triggerAsyncUpdate();   // maybe not the message thread
}

bool GrainBoxProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    return (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono())
        && (in.isDisabled() || in == AudioChannelSet::stereo() || in == AudioChannelSet::mono());
}

void GrainBoxProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const AudioProcessLoadMeasurer::ScopedTimer timer (loadMeasurer, n);
    model.recorder.captureInput (buffer, getTotalNumInputChannels(), n);   // the input is never sent to the output
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, n);
    midi.clear();

    // a parameter that is not a number would stay in the engine's glides for ever (guide §10): the last good value stays
    auto& p = engineParams;
    auto read = [] (const std::atomic<float>* v, float& to) { const float x = v->load (std::memory_order_relaxed); if (std::isfinite (x)) to = x; };
    auto on = [&read] (const std::atomic<float>* v, bool was) { float x = was ? 1.0f : 0.0f; read (v, x); return x >= 0.5f; };
    auto index = [&read] (const std::atomic<float>* v, int was) { auto x = (float) was; read (v, x); return (int) std::lround (x); };
    read (pMaster, p.masterDb);
    p.play = on (pPlay, p.play);
    for (int s = 0; s < grainbox::NUM_SPACES; ++s)
    {
        const auto& src = pSpace[(size_t) s];
        auto& dst = p.space[s];
        for (int k = 0; k < grainbox::kNumParams; ++k) read (src.v[(size_t) k], dst.v[k]);
        read (src.clipStart, dst.clipStart);
        read (src.clipEnd, dst.clipEnd);
        dst.on = on (src.on, dst.on);
        dst.pitchGrid = index (src.pitchGrid, dst.pitchGrid);
        dst.scale = ixi::clampScale (index (src.scale, dst.scale));
    }

    // the output channels come from the output bus, not the buffer (it has max (in, out) channels): a mono output
    // with a stereo input gets the mono downmix on channel 0, the one the host hears (guide §6)
    const int numOut = jlimit (1, 2, std::min (buffer.getNumChannels(), getTotalNumOutputChannels()));
    float* L = buffer.getWritePointer (0);
    float* R = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R != nullptr)
        engine.process (L, R, n, p);
    else
    {
        if (monoScratch.getNumSamples() < n) { buffer.clear(); return; }   // bigger block than announced: no allocation here
        float* sL = monoScratch.getWritePointer (0);
        float* sR = monoScratch.getWritePointer (1);
        engine.process (sL, sR, n, p);
        for (int i = 0; i < n; ++i) L[i] = 0.5f * (sL[i] + sR[i]);
    }
    // a file with absurd values (1e30): the limiter's running sum has not the precision to hold them, and they came out at +100 dB
    for (auto* x : { L, R }) if (x != nullptr) FloatVectorOperations::clip (x, x, -1000.0f, 1000.0f, n);
    limiter.on.store (pLimiter->load (std::memory_order_relaxed) >= 0.5f, std::memory_order_relaxed);
    limiter.process (L, R, n);   // after Vol, before the meters, SAMPLING and Rec WAV
    engine.meter (L, R, n);
    model.recorder.process (L, R, n);

    // a file goes on only at the rate of its header, or it would play at another pitch
    if (recording.load (std::memory_order_relaxed) && exactlyEqual (recordingRate.load (std::memory_order_relaxed), currentSampleRate.load (std::memory_order_relaxed)))
    {
        const SpinLock::ScopedTryLockType lock (writerLock);
        if (lock.isLocked() && threadedWriter != nullptr)
        {
            const float* chans[2] = { L, R != nullptr ? R : L };
            if (threadedWriter->write (chans, n)) recordedSamples.fetch_add (n, std::memory_order_relaxed);
        }
    }
}

// ---------------------------------------------------------------- Rec WAV
bool GrainBoxProcessor::startRecording (File& fileOut, String& error)
{
    stopRecording();
    auto dir = recordDir != File() ? recordDir : File::getSpecialLocation (File::userMusicDirectory).getChildFile ("GrainBox");
    if (! dir.createDirectory()) { error = "Cannot create " + dir.getFullPathName(); return false; }
    fileOut = dir.getChildFile ("grainbox_" + Time::getCurrentTime().formatted ("%Y_%m_%d_%H_%M_%S") + ".wav").getNonexistentSibling();
    std::unique_ptr<OutputStream> stream = std::make_unique<FileOutputStream> (fileOut);
    if (static_cast<FileOutputStream*> (stream.get())->failedToOpen()) { error = "Cannot write " + fileOut.getFullPathName(); return false; }
    const double rate = currentSampleRate.load();
    WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, AudioFormatWriterOptions {}
                                                   .withSampleRate (rate)
                                                   .withNumChannels (2)
                                                   .withBitsPerSample (24));
    if (writer == nullptr) { error = "Cannot create the WAV writer"; return false; }
    auto tw = std::make_unique<AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, 65536);
    {
        const SpinLock::ScopedLockType lock (writerLock);
        threadedWriter = std::move (tw);
    }
    recordedSamples = 0;
    recordFile = fileOut;
    recordingRate = rate;
    recording = true;
    return true;
}

bool GrainBoxProcessor::stopRecording()
{
    recording = false;
    std::unique_ptr<AudioFormatWriter::ThreadedWriter> old;
    {
        const SpinLock::ScopedLockType lock (writerLock);
        old = std::move (threadedWriter);
    }
    if (old == nullptr) return false;
    old.reset();   // flushes and closes the file
    if (recordedSamples.load() > 0) return true;
    recordFile.deleteFile();   // nothing was written: only a header (JUCE's is ~100 bytes, not 44)
    return false;
}

double GrainBoxProcessor::recordingSeconds() const { return (double) recordedSamples.load() / recordingRate.load(); }

void GrainBoxProcessor::endRecordingsOfAnotherRate()
{
    model.stopRecorderIfRateChanged();
    if (! recording.load() || exactlyEqual (recordingRate.load(), currentSampleRate.load())) return;
    const auto name = recordFile.getFileName();
    model.notifyToast (stopRecording() ? "Rec WAV stopped: the sample rate changed. Saved: " + name : String ("Rec WAV stopped: the sample rate changed."), true);
}

// ---------------------------------------------------------------- state (ixi-juce-guide §6, TimedMessageLock.h)
void GrainBoxProcessor::writeState (MemoryBlock& destData)
{
    ValueTree root ("GRAINBOXSTATE");
    root.setProperty ("version", 1, nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (model.toValueTree(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void GrainBoxProcessor::readState (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto root = ValueTree::fromXml (*xml);
    if (! root.hasType ("GRAINBOXSTATE")) return;
    auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    auto m = root.getChildWithName ("MODEL");
    if (m.isValid()) model.fromValueTree (m);
}

void GrainBoxProcessor::refreshStateCache()
{
    MemoryBlock mb;
    writeState (mb);
    const ScopedLock sl (stateCacheLock);
    stateCache = std::move (mb);
}

void GrainBoxProcessor::getStateInformation (MemoryBlock& destData)
{
    const auto mm = ixi::TimedMessageLock::ifNeeded();
    if (mm == nullptr || mm->isLocked())
    {
        {
            const ScopedLock sl (stateCacheLock);
            if (hasPendingState) { destData = pendingState; return; }
        }
        writeState (destData);
        return;
    }
    const ScopedLock sl (stateCacheLock);
    destData = hasPendingState ? pendingState : stateCache;
}

void GrainBoxProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto mm = ixi::TimedMessageLock::ifNeeded();
    if (mm == nullptr || mm->isLocked())
    {
        uint32 mine;
        {   // pending while it is applied, here too: another thread that asks meanwhile must not get the old cache
            const ScopedLock sl (stateCacheLock);
            mine = ++stateCounter; pendingState.replaceAll (data, (size_t) sizeInBytes); hasPendingState = true;
        }
        readState (data, sizeInBytes);
        refreshStateCache();
        forgetPendingState (mine);
        return;
    }
    { const ScopedLock sl (stateCacheLock); ++stateCounter; pendingState.replaceAll (data, (size_t) sizeInBytes); hasPendingState = true; }
    triggerAsyncUpdate();
}

void GrainBoxProcessor::handleAsyncUpdate()
{
    endRecordingsOfAnotherRate();
    MemoryBlock mb;
    uint32 mine = 0;
    bool pending = false;
    {
        const ScopedLock sl (stateCacheLock);
        pending = hasPendingState;
        if (pending) { mb = pendingState; mine = stateCounter; }   // a copy: until the cache is new, getState needs it
    }
    if (pending) readState (mb.getData(), (int) mb.getSize());
    refreshStateCache();                                           // also asked for by a constructor off the message thread
    if (pending) forgetPendingState (mine);
}

void GrainBoxProcessor::forgetPendingState (uint32 applied)      // only after refreshStateCache()
{
    const ScopedLock sl (stateCacheLock);
    if (applied != stateCounter) return;                           // another state came meanwhile, with its own async update
    hasPendingState = false;
    pendingState.reset();
}

AudioProcessorEditor* GrainBoxProcessor::createEditor() { return new GrainBoxEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GrainBoxProcessor(); }
