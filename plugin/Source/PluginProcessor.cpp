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
    currentSampleRate = sampleRate;
    monoScratch.setSize (2, std::max (1, samplesPerBlock) * 2, false, true, false);
    engine.prepare (sampleRate);
    loadMeasurer.reset (sampleRate, std::max (1, samplesPerBlock));
    model.recorder.prepare (sampleRate, samplesPerBlock);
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

    grainbox::Params p;
    constexpr auto relaxed = std::memory_order_relaxed;
    p.masterDb = pMaster->load (relaxed);
    p.play = pPlay->load (relaxed) >= 0.5f;
    for (int s = 0; s < grainbox::NUM_SPACES; ++s)
    {
        const auto& src = pSpace[(size_t) s];
        auto& dst = p.space[s];
        for (int k = 0; k < grainbox::kNumParams; ++k) dst.v[k] = src.v[(size_t) k]->load (relaxed);
        dst.clipStart = src.clipStart->load (relaxed);
        dst.clipEnd = src.clipEnd->load (relaxed);
        dst.on = src.on->load (relaxed) >= 0.5f;
        dst.pitchGrid = (int) std::lround (src.pitchGrid->load (relaxed));
        dst.scale = ixi::clampScale ((int) std::lround (src.scale->load (relaxed)));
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
    model.recorder.process (L, R, n);

    if (recording.load (std::memory_order_relaxed))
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
    WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, AudioFormatWriterOptions {}
                                                   .withSampleRate (currentSampleRate)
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

double GrainBoxProcessor::recordingSeconds() const { return (double) recordedSamples.load() / currentSampleRate; }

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
        { const ScopedLock sl (stateCacheLock); hasPendingState = false; pendingState.reset(); }
        readState (data, sizeInBytes);
        refreshStateCache();
        return;
    }
    { const ScopedLock sl (stateCacheLock); pendingState.replaceAll (data, (size_t) sizeInBytes); hasPendingState = true; }
    triggerAsyncUpdate();
}

void GrainBoxProcessor::handleAsyncUpdate()
{
    MemoryBlock mb;
    {
        const ScopedLock sl (stateCacheLock);
        if (hasPendingState) { mb = std::move (pendingState); pendingState.reset(); hasPendingState = false; }
    }
    if (mb.getSize() > 0) readState (mb.getData(), (int) mb.getSize());
    refreshStateCache();
}

AudioProcessorEditor* GrainBoxProcessor::createEditor() { return new GrainBoxEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GrainBoxProcessor(); }
