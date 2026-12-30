# PRATEEK FLIP DNA (ONE-CLICK FLIPPER PRO)

Professional Sample-Flipping VST3 / AU / Standalone Instrument built with JUCE 8 and Modern C++20.

> **LOAD SAMPLE. CHOOSE STYLE. PRESS FLIP. HEAR SOMETHING MUSICAL. DRAG AUDIO OR MIDI INTO THE DAW.**

---

## Core Capabilities

- **Intelligent Sample Analysis**:
  - Supported formats: **WAV, AIFF, FLAC, MP3** (decoded asynchronously on a background worker thread).
  - STFT Spectral Flux + High-Frequency Content (HFC) transient & onset detection.
  - Harmonic vs. Percussive Separation (HPSS 2D spectrogram median filtering).
  - Autocorrelation + harmonic comb-filter BPM detection, beat/downbeat alignment, and multi-bar phrase-boundary detection.
  - 4096-point FFT Harmonic Pitch Class Profile (HPCP / chromagram) key & Major/Minor mode estimation with honest uncertainty confidence scores and full manual overrides.
- **5 Auto-Chop Modes**: `Transient`, `Grid` (`1/4`, `1/8`, `1/16`, `1/32`, `1/8T`, `1/16T`), `Smart` (transient-to-grid magnetic snapping), `Musical Phrase`, and `Manual` (drag markers, double-click add, right-click delete/lock).
- **One-Click Flip Engine & 8 Production Styles**:
  - `Boom Bap`, `Trap`, `Lo-Fi`, `House`, `Soul Flip`, `Jazz Flip`, `R&B`, `Experimental` — each with genuinely distinct groove templates, bar A-B-A'-C call-and-response phrasing, swing, microtiming, harmonic pitch vocabularies, stutters, reverses, and filter motion.
  - Deterministic cross-platform `xoshiro256**` PRNG driven by editable 6-digit seeds.
  - Creative controls: `FLIP`, `MUTATE`, `SURPRISE`, `UNDO`, `REDO`, `HISTORY`, `FAVORITE`, `A/B` comparison, `LOCK CHOPS`, `LOCK RHYTHM`, `LOCK MELODY`, `HUMANIZE`, `AUTO FADE`, `ORIGINAL / FLIPPED` instant comparison.
- **Independent Pitch Shifting & Time Stretching**:
  - Built-in **Phase-Locked STFT Phase Vocoder** (Laroche-Dolson identity phase locking, transient phase reset, cepstral spectral-envelope formant preservation) with `Realtime` (1024-pt) and `HighQuality` (4096-pt) modes.
  - Optional compile-time **Rubber Band Library** backend (`-DFLIPDNA_USE_RUBBERBAND=ON`; see [docs/LICENSING.md](docs/LICENSING.md)).
- **Playable Polyphonic MIDI Instrument & Pattern Export**:
  - Chromatic slice mapping starting at MIDI note 36 (`C1`), up to 32 voices, choke groups, pitch bend, mod wheel, MIDI learn, virtual piano keyboard with active slice illumination.
  - Strict separation of `triggerMidiNote` (slice identity) and `pitchOffsetSemitones` (pitch transformation metadata).
  - Offline WAV export (`16-bit`, `24-bit`, `32-bit float`, selectable sample rate, optional tail, peak normalization, individual slice export) and SMF `.mid` export — plus direct **AUDIO** & **MIDI** external drag-and-drop into any DAW.
- **Compact Mastering & Character FX Chain**:
  - Master Filter (LP/HP/BP + drive), 2x-oversampled Tape (saturation, wow, flutter, hiss), Dynamics (compressor, transient shaper, transparent output limiter), Space (stereo reverb, tempo-synced ping-pong delay, M/S stereo width).

---

## Build Instructions

### Prerequisites
- **CMake 3.22+**
- **C++20 compiler**:
  - Windows: Visual Studio 2022 (MSVC)
  - macOS: Xcode 15+ (Universal `arm64;x86_64`)
  - Linux: GCC 12+ / Clang 16+, plus JUCE system packages (`libasound2-dev`, `libfreetype-dev`, `libfontconfig-dev`, `libx11-dev`, `libxrandr-dev`, `libxinerama-dev`, `libxcursor-dev`, `libxcomposite-dev`, `libcurl4-openssl-dev`)
- JUCE 8.0.8 is fetched automatically via CMake `FetchContent` unless placed in `third_party/JUCE`.

### Configure & Build

```bash
# Default build (Self-contained Phase-Locked Phase Vocoder, VST3 + Standalone + AU on macOS)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j

# Optional: enable Rubber Band backend (requires librubberband + GPLv2 or commercial Rubber Band license)
cmake -B build -DCMAKE_BUILD_TYPE=Release -DFLIPDNA_USE_RUBBERBAND=ON
cmake --build build --config Release -j
```

### Run Automated Test Suite

```bash
ctest --test-dir build --output-on-failure
```

---

## Plugin Installation Locations

- **Windows VST3**: `C:\Program Files\Common Files\VST3\PRATEEK FLIP DNA.vst3`
- **macOS VST3**: `/Library/Audio/Plug-Ins/VST3/PRATEEK FLIP DNA.vst3`
- **macOS AU**: `/Library/Audio/Plug-Ins/Components/PRATEEK FLIP DNA.component`
- **Linux VST3**: `~/.vst3/PRATEEK FLIP DNA.vst3`

---

## Plugin Validation

Validate compiled binaries with Steinberg `validator` (VST3), Apple `auval` (AU), or Tracktion `pluginval`:

```bash
# macOS AU validation
auval -v aumu Fldn Prtk

# Cross-platform pluginval (strictness 5+)
pluginval --validate-in-process --strictness-level 5 "/path/to/PRATEEK FLIP DNA.vst3"
```
