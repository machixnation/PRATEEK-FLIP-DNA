#pragma once

#include "../core/Types.h"
#include "../audio/SampleLoader.h"
#include "../audio/SampleBufferManager.h"
#include "../analysis/SampleAnalyzer.h"
#include "../analysis/HarmonicMidiEngine.h"
#include "../slicing/SliceManager.h"
#include "../dsp/PitchShiftProcessor.h"
#include "../dsp/EffectsProcessor.h"
#include "../synth/VoiceManager.h"
#include "../synth/ChordAuditionSynth.h"
#include "../flip/FlipEngine.h"
#include "../midi/MidiPatternGenerator.h"
#include "../export/ExportManager.h"
#include "../state/ParameterLayout.h"
#include "../state/PresetManager.h"
#include "../state/StateManager.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <mutex>

namespace flipdna
{

class MainProcessor : public juce::AudioProcessor,
                      private juce::AsyncUpdater
{
public:
    MainProcessor();
    ~MainProcessor() override;

    // JUCE AudioProcessor lifecycle
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override { return "PRATEEK FLIP DNA"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Sample Loading & Analysis API (non-blocking async + sync for tests) ---
    void loadSampleFileAsync (const juce::File& file);
    bool loadSampleFileSync (const juce::File& file);
    void loadSampleSnapshotSync (SampleSnapshotPtr sample);
    void loadBuiltInDemoSample();
    bool isAnalyzing() const noexcept { return analyzingFlag.load (std::memory_order_relaxed); }
    juce::String getLastError() const;

    // --- Overrides for BPM & Key ---
    void setBpmOverride (double bpm);
    void clearBpmOverride();
    double getSampleBpm() const noexcept;
    double getEffectiveBpm() const noexcept;
    bool hasBpmOverride() const noexcept { return bpmOverrideActive.load (std::memory_order_relaxed); }

    void setKeyOverride (int rootPitchClass, MusicalMode mode);
    void clearKeyOverride();
    int getDetectedKeyRoot() const noexcept;
    MusicalMode getDetectedKeyMode() const noexcept;
    float getDetectedKeyConfidence() const noexcept;

    // --- Slicing & Per-Slice Editing ---
    void reSliceCurrentSample();
    void addManualSliceMarker (int samplePosition);
    void moveSliceMarker (int sliceIndex, int newStartSample);
    void deleteSliceMarker (int sliceIndex);
    void updateSlice (int sliceIndex, const Slice& updatedSlice, bool triggerStretchRender = true);
    void triggerStretchPreRenderAsync();
    int getSelectedSliceIndex() const noexcept { return selectedSliceIndex.load (std::memory_order_relaxed); }
    void setSelectedSliceIndex (int idx) noexcept { selectedSliceIndex.store (std::max (0, idx), std::memory_order_relaxed); }

    // --- ONE-CLICK FLIP API ---
    void triggerFlip (bool generateNewSeed = true);
    void triggerMutate();
    void triggerSurpriseMe();
    void setSeed (uint64_t newSeed);
    uint64_t getSeed() const noexcept { return currentSeed.load (std::memory_order_relaxed); }
    void randomizeSeed();

    bool canUndoFlip() const;
    bool canRedoFlip() const;
    void undoFlip();
    void redoFlip();
    void jumpToHistoryIndex (int index);
    std::vector<FlipSnapshot> getFlipHistory() const;
    int getFlipHistoryIndex() const;

    void toggleFavoriteFlip();
    bool isCurrentFlipFavorite() const;

    void switchABSlot (int slotIndex); // 0 = A, 1 = B
    int getActiveABSlot() const;

    // Pattern interactive step toggle / editing from PatternSequencerComponent
    void togglePatternStep (int sliceIndex, double startBeat, double durationBeats = 0.25);

    // --- Audition & Transport ---
    void setAuditionPlaying (bool shouldPlay);
    bool isAuditionPlaying() const noexcept { return auditionPlaying.load (std::memory_order_relaxed); }
    double getCurrentPlayheadBeat() const noexcept { return currentPlayheadBeat.load (std::memory_order_relaxed); }
    int getActiveWaveformPlayheadSample() const noexcept { return voiceManager.getPrimaryPlayheadSample(); }
    uint64_t getActiveSliceMask() const noexcept { return voiceManager.getActiveSliceMask(); }
    float getCompressorGR() const noexcept { return effectsProcessor.getCompressorGainReductionDb(); }

    // Virtual keyboard / UI note triggers (lock-free FIFO -> audio thread)
    void triggerUiNoteOn (int midiNote, float velocity = 0.9f);
    void triggerUiNoteOff (int midiNote);
    void setUiPitchBend (float normMinusOneToPlusOne) noexcept { uiPitchBend.store (normMinusOneToPlusOne, std::memory_order_relaxed); }
    void setUiModWheel (float normZeroToOne) noexcept { uiModWheel.store (normZeroToOne, std::memory_order_relaxed); }

    // MIDI Learn
    void startMidiLearn (const juce::String& paramId);
    void cancelMidiLearn();
    juce::String getMidiLearnTarget() const;

    // --- Export API ---
    EffectsParams buildCurrentEffectsParams (double bpm) const;
    AudioExportOptions buildDefaultExportOptions() const;
    juce::File prepareAudioDragOut (const AudioExportOptions* customOpts = nullptr) const;
    juce::File prepareMidiDragOut() const;
    bool exportAudioToFile (const juce::File& file, const AudioExportOptions& opts) const;
    int exportSlicesToDirectory (const juce::File& dir, const AudioExportOptions& opts) const;
    bool exportMidiToFile (const juce::File& file) const;

    // --- Sample Audio-to-MIDI & Chord Suggestions API ---
    std::shared_ptr<const HarmonicAnalysisOutput> getHarmonicAnalysis() const;
    void refreshChordSuggestions();
    void auditionChord (const std::vector<int>& midiNotes);
    void auditionChordProgression (int progressionIndex);
    void auditionSampleMidi();
    void stopChordAudition();
    bool isChordAuditionPlaying() const noexcept { return chordAuditionSynth.isPlaying(); }
    juce::File prepareSampleMidiDragOut() const;
    juce::File prepareChordProgressionDragOut (int progressionIndex) const;
    bool exportSampleMidiToFile (const juce::File& file) const;
    bool exportChordProgressionToFile (int progressionIndex, const juce::File& file) const;

    // --- Thread-safe Snapshot & APVTS Access ---
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    SampleSnapshotPtr getSampleSnapshot() const { return bufferManager.getSampleSnapshot(); }
    SliceBankSnapshotPtr getSlicesSnapshot() const { return bufferManager.getSlicesSnapshot(); }
    FlipPatternSnapshotPtr getPatternSnapshot() const { return bufferManager.getPatternSnapshot(); }
    uint64_t getUiStateVersion() const noexcept { return uiStateVersion.load (std::memory_order_relaxed); }

    const PresetManager& getPresetManager() const noexcept { return presetManager; }

private:
    void handleAsyncUpdate() override;
    void bumpUiVersion() noexcept { uiStateVersion.fetch_add (1, std::memory_order_relaxed); }
    FlipRequest buildFlipRequest() const;
    double computeGlobalTimeStretchRatio (const SampleData& sample, double targetBpm) const;
    float computeEffectiveGlobalPitch (const SampleData& sample) const;
    void applyAnalyzedSample (SampleSnapshotPtr analyzedSample, bool generateInitialFlip);
    void drainUiMidiInto (juce::MidiBuffer& target);

    juce::AudioProcessorValueTreeState apvts;
    SampleLoader sampleLoader;
    SampleBufferManager bufferManager;
    SampleAnalyzer sampleAnalyzer;
    HarmonicMidiEngine harmonicMidiEngine;
    SliceManager sliceManager;
    PitchShiftProcessor pitchShiftProcessor;
    TimeStretchProcessor masterStretchProcessor;
    VoiceManager voiceManager;
    ChordAuditionSynth chordAuditionSynth;
    EffectsProcessor effectsProcessor;
    ExportManager exportManager;
    PresetManager presetManager;

    mutable std::mutex engineMutex;
    FlipEngine flipEngine;
    std::shared_ptr<const HarmonicAnalysisOutput> harmonicAnalysisRaw;
    std::shared_ptr<const HarmonicAnalysisOutput> harmonicAnalysis;
    juce::String lastErrorMessage;

    // Background worker pool for sample loading, analysis, and master sample warping
    juce::ThreadPool workerPool { 2 };
    std::shared_ptr<std::atomic<bool>> activeJobCancel;
    std::atomic<bool> analyzingFlag { false };

    // Audio-thread playback state (never locked)
    double currentSampleRate = 44100.0;
    std::atomic<double> lastHostBpm { 90.0 };
    std::atomic<bool> hostBpmReceived { false };
    std::atomic<double> lastWarpedTargetBpm { 0.0 };
    double internalBeatPos = 0.0;
    bool wasHostPlaying = false;
    bool wasAuditionPlaying = false;
    double originalAuditionSamplePos = 0.0;
    uint64_t lastAudioSampleRev = 0;
    uint64_t lastAudioSliceRev = 0;
    std::vector<ScheduledBlockEvent> scratchBlockEvents;
    juce::MidiBuffer generatedOutMidi;

    // UI -> Audio lock-free MIDI queue
    struct UiMidiEvent
    {
        int note = 36;
        float velocity = 0.9f;
        bool isNoteOn = true;
    };
    static constexpr int kMidiQueueCapacity = 128;
    juce::AbstractFifo uiMidiFifo { kMidiQueueCapacity };
    std::array<UiMidiEvent, kMidiQueueCapacity> uiMidiQueue {};

    // Atomic state parameters / readouts
    std::atomic<uint64_t> currentSeed { 429187ULL };
    std::atomic<int> selectedSliceIndex { 0 };
    std::atomic<bool> auditionPlaying { false };
    std::atomic<double> currentPlayheadBeat { 0.0 };
    std::atomic<float> uiPitchBend { 0.0f };
    std::atomic<float> uiModWheel { 0.0f };
    std::atomic<uint64_t> uiStateVersion { 1 };

    std::atomic<bool> bpmOverrideActive { false };
    std::atomic<double> bpmOverrideValue { 90.0 };
    std::atomic<bool> keyOverrideActive { false };
    std::atomic<int> keyOverrideRoot { 0 };
    std::atomic<int> keyOverrideMode { static_cast<int> (MusicalMode::Minor) };

    // MIDI Learn CC -> parameter ID map
    mutable std::mutex midiLearnMutex;
    juce::String midiLearnPendingParam;
    std::array<juce::String, 128> ccToParamMap;

    int currentProgramIndex = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainProcessor)
};

} // namespace flipdna
