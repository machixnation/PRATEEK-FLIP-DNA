# Technical Architecture — PRATEEK FLIP DNA (ONE-CLICK FLIPPER PRO)

## Threading & Real-Time Ownership Model

Strict separation across four execution domains guarantees zero audio dropouts, zero audio-thread heap allocations, and zero data races:

1. **Real-Time Audio Thread (`MainProcessor::processBlock`)**:
   - Reads immutable `SampleData`, `SliceBank`, and `FlipPattern` snapshots via `RealtimeSnapshotChannel<T>::getForAudioThread()` (16-slot atomic index ring buffer — wait-free, no mutexes, no `shared_ptr` refcount mutation or destruction on the audio thread).
   - Reads all automatable parameters via `APVTS::getRawParameterValue(...)` atomic floats.
   - Drains UI virtual keyboard triggers from a lock-free `juce::AbstractFifo`.
   - Drives pre-allocated `VoiceManager` (`std::array<SliceVoice, 32>`) and pre-allocated `EffectsProcessor`.
2. **Background Worker Thread Pool (`juce::ThreadPool`, 2 threads)**:
   - Decodes audio files (`SampleLoader`) with cooperative cancellation (`std::atomic<bool>`).
   - Runs full DSP analysis (`SampleAnalyzer`: `TransientDetector`, `TempoDetector`, `KeyDetector`).
   - Pre-renders independent time-stretched / pitch-shifted slice audio (`PitchShiftProcessor::renderSlice`) so real-time voices play shifted/stretched audio without STFT latency spikes.
3. **Message / UI Thread (`MainEditor` + 30 Hz `Timer`)**:
   - Observes atomic `uiStateVersion`, `activeSliceMask`, `primaryPlayheadSample`, and `currentPlayheadBeat`.
   - Invokes non-blocking mutations on `MainProcessor`, which publish fresh immutable snapshots to the audio thread.
4. **Offline Rendering & Export (`AudioRenderer` & `ExportManager`)**:
   - Instantiates an isolated `VoiceManager` + `EffectsProcessor` graph using the exact same DSP code as real-time playback, running `HighQuality` (4096-pt) phase-locked stretching and sample-accurate event scheduling to produce bit-exact 16/24/32-bit WAV and SMF `.mid` exports.

## Component Communication Graph

```
[File Drag / Browser] -> SampleLoader (Worker) -> SampleAnalyzer (Transient/Tempo/Key)
                                                        |
                                                        v
                                              SampleBufferManager
                                        (Wait-Free Immutable Snapshots)
                                          /             |             \
                                         v              v              v
                                   SliceManager    FlipEngine     VoiceManager (Audio Thread)
                                    (5 Modes)    (Style+Rhythm)        |
                                         |              |              v
                                         |              +---> MidiPatternGenerator
                                         |              |     (SMF Export & Live Seq)
                                         v              v              |
                                 PitchShiftProcessor   AudioRenderer   v
                                 TimeStretchProcessor  ExportManager  EffectsProcessor
                                                                       |
                                                                       v
                                                                 DAW Audio Out
```

## Flip Engine 10-Step Algorithm (`src/flip/FlipEngine.cpp`)

1. **Slice Analysis**: Each slice is scored for RMS energy, attack sharpness, percussiveness, zero-crossing spectral centroid, dominant pitch class, silence flag, and overall musical `usefulnessScore`.
2. **Pool Categorization**: Useful non-muted slices are classified into `anchors`, `melodic`, `fills`, and `usable` pools; a cohesive 3–8 slice core palette is selected per flip.
3. **Style-Driven Rhythm Generation**: `RhythmGenerator` creates a 4-bar A–B–A'–C rhythmic skeleton from `StyleEngine` probability matrices, applying authentic swing, rests, stutters/ratchets, half/double-time scaling, and microtiming humanization.
4. **Motif Memory**: Bar 1 establishes the call motif (`bar1SliceMemory` / `bar1PitchMemory`), Bar 2 creates response contrast, Bar 3 echoes Bar 1 with controlled variation, and Bar 4 builds a turnaround fill.
5. **Lock Preservation**: Locked slices (`LOCK CHOPS`), locked timing (`LOCK RHYTHM`), and locked pitch contours (`LOCK MELODY`) are respected non-destructively.
6. **Scale-Aware Pitch Contouring**: Musical intervals drawn from each style's pitch vocabulary are quantized to the target scale (or chromatic when overridden) and stored solely in `PatternEvent::pitchOffsetSemitones`.
7. **Trigger Separation**: `PatternEvent::triggerMidiNote` strictly equals `36 + sliceIndex` and is never altered by pitch shifting.
8. **Expressive Articulation**: Per-event reverse chops, filter cutoff motion (e.g. House Bar-4 sweeps, Lo-Fi ghost damping), and stereo pan movement are applied proportionally to `Intensity`.
9. **Deterministic Reproducibility**: All choices use `DeterministicRng` (`SplitMix64` + `xoshiro256**`) seeded by the visible 6-digit seed.
10. **History & A/B**: Every generated, mutated, or edited flip is pushed onto a 64-entry undo/redo history stack with favorite tagging and dual A/B comparison slots.
