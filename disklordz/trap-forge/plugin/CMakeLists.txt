juce_add_plugin (TrapForge
    COMPANY_NAME "Disklordz"
    BUNDLE_ID com.disklordz.trapforge
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Dskz
    PLUGIN_CODE TrFg
    FORMATS VST3 Standalone
    PRODUCT_NAME "TRAP-FORGE"
)

target_sources (TrapForge
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/TrapForgePreset.cpp
        Source/DrumRender.cpp
)

target_compile_definitions (TrapForge
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries (TrapForge
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

target_include_directories (TrapForge PRIVATE Source)

juce_generate_juce_header (TrapForge)

add_executable (TrapForgeTests
    Tests/TrapForgeSmokeTests.cpp
    Source/TrapForgePreset.cpp
    Source/DrumRender.cpp
)
target_include_directories (TrapForgeTests PRIVATE Source)
target_link_libraries (TrapForgeTests PRIVATE juce::juce_core juce::juce_dsp)
target_compile_definitions (TrapForgeTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_compile_features (TrapForgeTests PRIVATE cxx_std_20)

add_test (NAME TrapForgeSmoke COMMAND TrapForgeTests)

add_executable (TrapForgeEliteTests
    Tests/TrapForgeEliteTests.cpp
    Source/TrapForgePreset.cpp
    Source/DrumRender.cpp
    Source/EliteMetrics.cpp
)
target_include_directories (TrapForgeEliteTests PRIVATE Source)
target_link_libraries (TrapForgeEliteTests PRIVATE juce::juce_core juce::juce_dsp)
target_compile_definitions (TrapForgeEliteTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_compile_features (TrapForgeEliteTests PRIVATE cxx_std_20)

add_test (NAME TrapForgeEliteGate COMMAND TrapForgeEliteTests)

add_executable (TrapForgeEliteMeasure
    Tools/TrapForgeEliteMeasureMain.cpp
    Source/TrapForgePreset.cpp
    Source/DrumRender.cpp
    Source/EliteMetrics.cpp
)
target_include_directories (TrapForgeEliteMeasure PRIVATE Source)
target_link_libraries (TrapForgeEliteMeasure PRIVATE juce::juce_audio_formats juce::juce_dsp)
target_compile_definitions (TrapForgeEliteMeasure PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_compile_features (TrapForgeEliteMeasure PRIVATE cxx_std_20)
