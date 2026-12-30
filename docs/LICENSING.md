# Third-Party Dependencies & Licensing

PRATEEK FLIP DNA (ONE-CLICK FLIPPER PRO) documents all third-party libraries explicitly so commercial distribution obligations remain transparent.

## Required Framework

| Library | Version | License | Usage |
|---|---|---|---|
| **JUCE** | 8.0.8 | JUCE 8 Commercial / AGPLv3 | Plugin wrapper (VST3/AU/Standalone), audio I/O, FFT, SVF, reverb, UI rendering. Commercial distribution requires a valid JUCE 8 license or AGPLv3 compliance. |
| **VST3 SDK** (bundled via JUCE) | 3.7+ | Steinberg VST3 License / GPLv3 | VST3 plugin format support. |
| **CoreAudio / AudioUnit SDK** (macOS) | System | Apple SDK License | macOS AU plugin builds. |

## Pitch-Shifting & Time-Stretching DSP

- **Default Backend (`FLIPDNA_USE_RUBBERBAND=OFF`)**:
  - **Built-in Phase-Locked STFT Phase Vocoder** (`src/dsp/TimeStretchProcessor.cpp`) written cleanly in modern C++20 on top of `juce::dsp::FFT` with Laroche-Dolson identity phase locking, transient phase reset, and cepstral spectral-envelope formant preservation.
  - Zero additional third-party licenses required beyond JUCE.

- **Optional Backend (`FLIPDNA_USE_RUBBERBAND=ON`)**:
  - **Rubber Band Library** (`librubberband`, Breakfast Quay).
  - Licensed under **GPLv2+** (open-source) OR a **commercial license** from Breakfast Quay for closed-source commercial plugins.
  - Disabled by default so commercial builds never accidentally incur GPLv2 obligations without explicit opt-in.
