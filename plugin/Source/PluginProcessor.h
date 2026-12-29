// GrainBox — AudioProcessor: parameters, the engine, the model, WAV recording and the plugin state.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>

#include "dsp/GrainEngine.h"
#include "Model.h"
#include "ixi/snippets/TimedMessageLock.h"
#include "ixi/source/Limiter.h"

class GrainBoxProcessor : public juce::AudioProcessor,
                          private juce::AsyncUpdater,
                          private juce::Timer
{
public:
    GrainBoxProcessor();
    ~GrainBoxProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    // Host bypass = silence (guide §6): JUCE's default leaves the input in the buffer, so with the input bus on
    // (SAMPLING) a bypass would pass the input to the output.
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { b.clear(); m.clear(); }
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "GrainBox"; }
    bool acceptsMidi() const override { return true; }     // no MIDI (decision 15): kept so hosts see an instrument
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- Rec WAV (top bar) ----
    bool startRecording (juce::File& fileOut, juce::String& error);
    /** Stops Rec WAV; returns false if nothing was written (the engine was not running), and then the file is
        deleted (a WAV header alone is not a recording). */
    bool stopRecording();
    bool isRecording() const { return recording.load(); }
    double recordingSeconds() const;
    juce::File recordDir;
    float cpuLoad() const { return (float) loadMeasurer.getLoadAsProportion(); }                    // empty = Music/GrainBox (tests use another)

    // Declared first so that it is released after every other member (see TimedMessageLock.h)
    std::unique_ptr<ixi::TimedMessageLock> destructionLock;

    grainbox::GrainEngine engine;
    ixi::Limiter limiter;                    // at the output (guide §6)
    juce::AudioProcessorValueTreeState apvts;
    grainbox::Model model { engine, apvts };

private:
    static BusesProperties makeBuses();

    void writeState (juce::MemoryBlock&);
    void readState (const void* data, int size);
    void refreshStateCache();
    void handleAsyncUpdate() override;
    void forgetPendingState (juce::uint32 applied);
    void timerCallback() override { endRecordingsOfAnotherRate(); refreshStateCache(); }
    juce::CriticalSection stateCacheLock;
    juce::MemoryBlock stateCache, pendingState;
    bool hasPendingState = false;
    juce::uint32 stateCounter = 0;           // one more with every setState, also under stateCacheLock

    std::atomic<float>* pPlay = nullptr;
    std::atomic<float>* pMaster = nullptr;
    std::atomic<float>* pLimiter = nullptr;
    grainbox::Params engineParams;           // audio thread: a value that is not a number leaves the last one
    struct SpacePtrs
    {
        std::array<std::atomic<float>*, grainbox::kNumParams> v {};
        std::atomic<float>* clipStart = nullptr;
        std::atomic<float>* clipEnd = nullptr;
        std::atomic<float>* on = nullptr;
        std::atomic<float>* pitchGrid = nullptr;
        std::atomic<float>* scale = nullptr;
    };
    std::array<SpacePtrs, grainbox::NUM_SPACES> pSpace {};
    juce::AudioProcessLoadMeasurer loadMeasurer;

    void endRecordingsOfAnotherRate();       // SAMPLING and Rec WAV (guide §6); message thread
    std::atomic<double> currentSampleRate { 44100.0 }, recordingRate { 44100.0 };
    juce::AudioBuffer<float> monoScratch;

    juce::TimeSliceThread writerThread { "GrainBox recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    juce::SpinLock writerLock;
    std::atomic<bool> recording { false };
    std::atomic<juce::int64> recordedSamples { 0 };   // frames written to the WAV
    juce::File recordFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrainBoxProcessor)
};
