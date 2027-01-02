# Junova-X — JUCE VST3 + CLAP + Standalone (WO-2026-001 / 002 skeleton)

juce_add_plugin (JunovaX
    COMPANY_NAME "SmFr"
    BUNDLE_ID com.smfr.junovax
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE SmFr
    PLUGIN_CODE JnvX
    FORMATS VST3 Standalone
    PRODUCT_NAME "Junova-X"
)

target_sources (JunovaX
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/UI/DiagPanel.cpp
        Source/UI/JunovaLookAndFeel.cpp
        Source/UI/Celestial/CelestialMainPanel.cpp
        Source/UI/Celestial/OscMonitorComponent.cpp
        Source/UI/Celestial/PresetVaultBrowser.cpp
        Source/UI/Celestial/LabeledFader.cpp
        Source/UI/Celestial/VoiceLedCluster.cpp
        Source/UI/Celestial/PresetLcdStrip.cpp
        Source/UI/Celestial/WheelV2Strip.cpp
        Source/DSP/SynthEngine.cpp
        Source/DSP/DiagTone.cpp
        Source/DSP/Arpeggiator.cpp
        Source/DSP/BbdChorus.cpp
        Source/Golden/GoldenScenarios.cpp
        Source/Presets/FactoryPresets.cpp
)

add_executable (JunovaXTests
    Tests/DSP/ArpeggiatorTests.cpp
    Source/DSP/Arpeggiator.cpp
)

target_include_directories (JunovaXTests PRIVATE Source)
target_compile_features (JunovaXTests PRIVATE cxx_std_20)
target_compile_definitions (JunovaXTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_link_libraries (JunovaXTests
    PRIVATE
        juce::juce_core
        juce::juce_audio_basics
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

add_test (NAME JunovaXArpeggiator COMMAND JunovaXTests)

add_executable (JunovaXSynthEngineTests
    Tests/DSP/ExpAdsrTests.cpp
    Tests/DSP/SynthEngineTests.cpp
    Source/DSP/SynthEngine.cpp
    Source/DSP/BbdChorus.cpp
    Source/DSP/DiagTone.cpp
)

target_include_directories (JunovaXSynthEngineTests PRIVATE Source
    "${CMAKE_BINARY_DIR}/Junova-X/JunovaX_artefacts/JuceLibraryCode"
)
add_dependencies (JunovaXSynthEngineTests JunovaX)
target_compile_features (JunovaXSynthEngineTests PRIVATE cxx_std_20)
target_compile_definitions (JunovaXSynthEngineTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_link_libraries (JunovaXSynthEngineTests
    PRIVATE
        juce::juce_core
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

add_test (NAME JunovaXSynthEngine COMMAND JunovaXSynthEngineTests)

add_executable (JunovaCaptureEditorSnapshot tools/CaptureEditorSnapshot.cpp)
target_include_directories (JunovaCaptureEditorSnapshot PRIVATE Source
    "${CMAKE_BINARY_DIR}/Junova-X/JunovaX_artefacts/JuceLibraryCode"
)
target_compile_definitions (JunovaCaptureEditorSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
add_dependencies (JunovaCaptureEditorSnapshot JunovaX)
target_link_libraries (JunovaCaptureEditorSnapshot
    PRIVATE
        JunovaX
        juce::juce_gui_basics
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

add_executable (JunovaEliteProof tools/JunovaEliteProof.cpp
    Source/DSP/SynthEngine.cpp
    Source/DSP/BbdChorus.cpp
    Source/DSP/DiagTone.cpp
    Source/Presets/FactoryPresets.cpp
)

add_executable (Pass8CandidateScan tools/Pass8CandidateScan.cpp
    Source/DSP/SynthEngine.cpp
    Source/DSP/BbdChorus.cpp
    Source/DSP/DiagTone.cpp
    Source/Presets/FactoryPresets.cpp
)
target_include_directories (Pass8CandidateScan PRIVATE Source
    "${CMAKE_BINARY_DIR}/Junova-X/JunovaX_artefacts/JuceLibraryCode"
)
add_dependencies (Pass8CandidateScan JunovaX)
target_compile_features (Pass8CandidateScan PRIVATE cxx_std_20)
target_compile_definitions (Pass8CandidateScan PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries (Pass8CandidateScan
    PRIVATE
        juce::juce_core
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
target_include_directories (JunovaEliteProof PRIVATE Source
    "${CMAKE_BINARY_DIR}/Junova-X/JunovaX_artefacts/JuceLibraryCode"
)
add_dependencies (JunovaEliteProof JunovaX)
target_compile_features (JunovaEliteProof PRIVATE cxx_std_20)
target_compile_definitions (JunovaEliteProof PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries (JunovaEliteProof
    PRIVATE
        juce::juce_core
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

add_executable (JunovaOfflineRender tools/OfflineRender.cpp)
target_include_directories (JunovaOfflineRender PRIVATE Source)
target_compile_definitions (JunovaOfflineRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_include_directories (JunovaOfflineRender
    PRIVATE
        "${CMAKE_BINARY_DIR}/Junova-X/JunovaX_artefacts/JuceLibraryCode"
)
add_dependencies (JunovaOfflineRender JunovaX)
target_link_libraries (JunovaOfflineRender
    PRIVATE
        JunovaX
        juce::juce_audio_formats
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

target_compile_definitions (JunovaX
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries (JunovaX
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

target_include_directories (JunovaX PRIVATE Source)

juce_generate_juce_header (JunovaX)

if (INSTRUMENTS_ENABLE_CLAP)
    clap_juce_extensions_plugin (TARGET JunovaX
        CLAP_ID "com.smfr.junovax"
        CLAP_FEATURES instrument synthesizer stereo
    )
endif ()
