cmake_minimum_required(VERSION 3.22)

project(PrateekFlipDNA
    VERSION 1.1.0
    DESCRIPTION "PRATEEK FLIP DNA (One-Click Flipper Pro) - Professional Sample-Flipping VST3/AU Instrument"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8 /bigobj)
endif()
if(APPLE AND NOT DEFINED CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS Universal architectures")
endif()

option(FLIPDNA_BUILD_TESTS "Build automated unit and DSP integration test suite" ON)
option(FLIPDNA_BUILD_UI_VERIFY "Build headless UI rendering verification binary" ON)
option(FLIPDNA_USE_RUBBERBAND "Link against system Rubber Band Library (GPLv2 or commercial license)" OFF)

# Locate JUCE: use local third_party/JUCE if available, otherwise FetchContent
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
    message(STATUS "Using local JUCE at ${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE")
    add_subdirectory(third_party/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.8
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# Optional Rubber Band DSP backend (requires GPLv2 compliance or commercial Rubber Band license)
set(FLIPDNA_EXTRA_LIBS "")
set(FLIPDNA_EXTRA_DEFS "")
if(FLIPDNA_USE_RUBBERBAND)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(RUBBERBAND QUIET rubberband)
    endif()
    if(RUBBERBAND_FOUND)
        message(STATUS "Rubber Band found via pkg-config: ${RUBBERBAND_VERSION}")
        list(APPEND FLIPDNA_EXTRA_LIBS ${RUBBERBAND_LIBRARIES})
        list(APPEND FLIPDNA_EXTRA_DEFS FLIPDNA_HAS_RUBBERBAND=1)
        include_directories(${RUBBERBAND_INCLUDE_DIRS})
        link_directories(${RUBBERBAND_LIBRARY_DIRS})
    else()
        find_library(RUBBERBAND_LIB rubberband)
        find_path(RUBBERBAND_INC rubberband/RubberBandStretcher.h)
        if(RUBBERBAND_LIB AND RUBBERBAND_INC)
            message(STATUS "Rubber Band found: ${RUBBERBAND_LIB}")
            list(APPEND FLIPDNA_EXTRA_LIBS ${RUBBERBAND_LIB})
            list(APPEND FLIPDNA_EXTRA_DEFS FLIPDNA_HAS_RUBBERBAND=1)
            include_directories(${RUBBERBAND_INC})
        else()
            message(WARNING "FLIPDNA_USE_RUBBERBAND=ON but Rubber Band was not found. Falling back to built-in Phase-Locked Phase Vocoder.")
        endif()
    endif()
endif()

# Configure plugin formats per platform
set(FLIPDNA_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FLIPDNA_FORMATS AU)
endif()

set(FLIPDNA_CORE_SOURCES
    src/audio/SampleLoader.cpp
    src/audio/SampleBufferManager.cpp
    src/analysis/TransientDetector.cpp
    src/analysis/TempoDetector.cpp
    src/analysis/KeyDetector.cpp
    src/analysis/SampleAnalyzer.cpp
    src/analysis/HarmonicMidiEngine.cpp
    src/slicing/SliceManager.cpp
    src/dsp/PitchShiftProcessor.cpp
    src/dsp/TimeStretchProcessor.cpp
    src/dsp/EffectsProcessor.cpp
    src/synth/SliceVoice.cpp
    src/synth/VoiceManager.cpp
    src/synth/ChordAuditionSynth.cpp
    src/flip/RhythmGenerator.cpp
    src/flip/StyleEngine.cpp
    src/flip/FlipEngine.cpp
    src/midi/MidiPatternGenerator.cpp
    src/export/AudioRenderer.cpp
    src/export/ExportManager.cpp
    src/state/ParameterLayout.cpp
    src/state/PresetManager.cpp
    src/state/StateManager.cpp
)

set(FLIPDNA_UI_SOURCES
    src/ui/FlipLookAndFeel.cpp
    src/ui/WaveformDisplay.cpp
    src/ui/PatternSequencerComponent.cpp
    src/ui/SliceEditPanel.cpp
    src/ui/FlipControlPanel.cpp
    src/ui/PianoKeyboardBar.cpp
    src/ui/LeftSidebarComponent.cpp
    src/ui/TopBarComponent.cpp
    src/ui/ChordsMidiPanel.cpp
)

set(FLIPDNA_PLUGIN_SOURCES
    src/plugin/MainProcessor.cpp
    src/plugin/MainEditor.cpp
)

juce_add_plugin(PrateekFlipDNA
    COMPANY_NAME "Prateek Audio Labs"
    COMPANY_WEBSITE "https://prateekaudio.dev"
    COMPANY_EMAIL "support@prateekaudio.dev"
    BUNDLE_ID "dev.prateekaudio.flipdna"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Prtk
    PLUGIN_CODE Fldn
    FORMATS ${FLIPDNA_FORMATS}
    PRODUCT_NAME "PRATEEK FLIP DNA"
    VST3_CATEGORIES "Instrument" "Sampler"
    AU_MAIN_TYPE "kAudioUnitType_MusicDevice"
)

target_sources(PrateekFlipDNA
    PRIVATE
        ${FLIPDNA_CORE_SOURCES}
        ${FLIPDNA_UI_SOURCES}
        ${FLIPDNA_PLUGIN_SOURCES}
)

target_include_directories(PrateekFlipDNA
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(PrateekFlipDNA
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_USE_FLAC=1
        FLIPDNA_VERSION_STRING="${PROJECT_VERSION}"
        ${FLIPDNA_EXTRA_DEFS}
)

target_link_libraries(PrateekFlipDNA
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
        ${FLIPDNA_EXTRA_LIBS}
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

if(FLIPDNA_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(flipdna_tests
        PRODUCT_NAME "flipdna_tests"
    )
    target_sources(flipdna_tests
        PRIVATE
            ${FLIPDNA_CORE_SOURCES}
            src/plugin/MainProcessor.cpp
            tests/TestMain.cpp
    )
    target_include_directories(flipdna_tests
        PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_definitions(flipdna_tests
        PRIVATE
            FLIPDNA_HEADLESS_BUILD=1
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_USE_MP3AUDIOFORMAT=1
            JUCE_USE_FLAC=1
            FLIPDNA_VERSION_STRING="${PROJECT_VERSION}"
            ${FLIPDNA_EXTRA_DEFS}
    )
    target_link_libraries(flipdna_tests
        PRIVATE
            juce::juce_audio_processors
            juce::juce_dsp
            juce::juce_audio_formats
            juce::juce_audio_utils
            ${FLIPDNA_EXTRA_LIBS}
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
    add_test(NAME FlipDnaAutomatedSuite COMMAND flipdna_tests)
endif()

if(FLIPDNA_BUILD_UI_VERIFY)
    juce_add_console_app(flipdna_ui_verify
        PRODUCT_NAME "flipdna_ui_verify"
    )
    target_sources(flipdna_ui_verify
        PRIVATE
            ${FLIPDNA_CORE_SOURCES}
            ${FLIPDNA_UI_SOURCES}
            ${FLIPDNA_PLUGIN_SOURCES}
            tests/UiVerifyMain.cpp
    )
    target_include_directories(flipdna_ui_verify
        PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_definitions(flipdna_ui_verify
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_USE_MP3AUDIOFORMAT=1
            JUCE_USE_FLAC=1
            FLIPDNA_VERSION_STRING="${PROJECT_VERSION}"
            ${FLIPDNA_EXTRA_DEFS}
    )
    target_link_libraries(flipdna_ui_verify
        PRIVATE
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_dsp
            juce::juce_gui_extra
            ${FLIPDNA_EXTRA_LIBS}
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()
