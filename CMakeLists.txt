cmake_minimum_required(VERSION 3.22)

project(JDUpgraded VERSION 0.1.0)

enable_testing()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

option(INSTRUMENTS_ENABLE_CLAP "Fetch CLAP extensions and build JDUpgraded CLAP target" ON)

# Track clap-juce-extensions main (pinned SHA); repin when CI fetch fails.
# Use a full (non-shallow) fetch for commit SHAs — shallow+orphan SHA fails checkout.
if(INSTRUMENTS_ENABLE_CLAP)
    set(JDUPGRADED_CLAP_JUCE_EXTENSIONS_GIT_TAG 3837f4a6ed2ab0ba46aba69ae5b7041c7c64ce74)
    FetchContent_Declare(
        clap_juce_extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG ${JDUPGRADED_CLAP_JUCE_EXTENSIONS_GIT_TAG}
        GIT_SHALLOW FALSE
        GIT_SUBMODULES_RECURSE TRUE
    )
    FetchContent_MakeAvailable(clap_juce_extensions)
endif()

set(GENERATED_ROM_DIR "${CMAKE_BINARY_DIR}/generated")
set(GENERATED_ROM_FILE "${GENERATED_ROM_DIR}/jdupg_cleanroom.rom")

add_executable(GenerateCleanroomRom tools/GenerateCleanroomRom.cpp)
target_include_directories(GenerateCleanroomRom PRIVATE "${CMAKE_SOURCE_DIR}/Source")

add_custom_command(
    OUTPUT "${GENERATED_ROM_FILE}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_ROM_DIR}"
    COMMAND GenerateCleanroomRom "${GENERATED_ROM_FILE}"
    DEPENDS GenerateCleanroomRom
    COMMENT "Synthesizing cleanroom JDUPG ROM (128 waves)"
)

add_custom_target(JDUpgraded_GenerateRom DEPENDS "${GENERATED_ROM_FILE}")

juce_add_binary_data(JDUpgradedRomData SOURCES "${GENERATED_ROM_FILE}")
add_dependencies(JDUpgradedRomData JDUpgraded_GenerateRom)

juce_add_plugin(JDUpgraded
    COMPANY_NAME "Instruments"
    BUNDLE_ID com.instruments.jdupgraded
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Inst
    PLUGIN_CODE JdUp
    FORMATS VST3 Standalone
    PRODUCT_NAME "JD Upgraded"
)

target_sources(JDUpgraded
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/UI/PresetBrowserComponent.cpp
        Source/DSP/VoicePool.cpp
        Source/DSP/Tone.cpp
        Source/Assets/RomBank.cpp
        Source/Assets/FactoryPatchLibrary.cpp
        Source/Assets/FactoryPatchDedup.cpp
        Source/Preset/SysExParser.cpp
        Source/Preset/JdPatchSysexMapper.cpp
)

target_compile_definitions(JDUpgraded
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JDUPGRADED_CONTROL_RATE_DIVISOR=32
)

include(CheckCXXCompilerFlag)
check_cxx_compiler_flag("-mavx2" JDUPGRADED_HAS_AVX2_FLAG)
if(JDUPGRADED_HAS_AVX2_FLAG)
    target_compile_options(JDUpgraded PRIVATE -mavx2 -mfma)
    target_compile_definitions(JDUpgraded PRIVATE JDUPGRADED_USE_AVX2=1)
endif()

include(CheckCXXSourceCompiles)
check_cxx_source_compiles("
#include <arm_neon.h>
int main() {
    float32x4_t a = vdupq_n_f32(0.0f);
    float32x4_t b = vdupq_n_f32(1.0f);
    float32x4_t c = vaddq_f32(a, b);
    (void) c;
    return 0;
}
" JDUPGRADED_HAS_NEON)
if(JDUPGRADED_HAS_NEON AND NOT JDUPGRADED_HAS_AVX2_FLAG)
    target_compile_definitions(JDUpgraded PRIVATE JDUPGRADED_USE_NEON=1)
endif()

target_link_libraries(JDUpgraded
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        JDUpgradedRomData
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

target_include_directories(JDUpgraded
    PRIVATE
        Source
        "${CMAKE_BINARY_DIR}/juce_binarydata_JDUpgradedRomData/JuceLibraryCode"
)

if(INSTRUMENTS_ENABLE_CLAP)
    clap_juce_extensions_plugin(TARGET JDUpgraded
        CLAP_ID "com.instruments.jdupgraded"
        CLAP_FEATURES instrument synthesizer stereo
    )
endif()

add_executable(OfflineRender tools/OfflineRender.cpp)
target_link_libraries(OfflineRender
    PRIVATE
        JDUpgraded
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
)
target_include_directories(OfflineRender
    PRIVATE
        Source
        "${CMAKE_BINARY_DIR}/juce_binarydata_JDUpgradedRomData/JuceLibraryCode"
)
target_compile_definitions(OfflineRender
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)
add_dependencies(OfflineRender JDUpgradedRomData)

add_executable(OfflineProcessorSmoke tools/OfflineProcessorSmoke.cpp)
target_link_libraries(OfflineProcessorSmoke
    PRIVATE
        JDUpgraded
        juce::juce_audio_processors
        juce::juce_audio_utils
)
target_include_directories(OfflineProcessorSmoke
    PRIVATE
        Source
        "${CMAKE_BINARY_DIR}/juce_binarydata_JDUpgradedRomData/JuceLibraryCode"
)
target_compile_definitions(OfflineProcessorSmoke
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)
add_dependencies(OfflineProcessorSmoke JDUpgradedRomData)
if(JDUPGRADED_HAS_AVX2_FLAG)
    target_compile_options(OfflineProcessorSmoke PRIVATE -mavx2 -mfma)
    target_compile_definitions(OfflineProcessorSmoke PRIVATE JDUPGRADED_USE_AVX2=1)
endif()
add_test(NAME OfflineProcessorSmoke COMMAND OfflineProcessorSmoke)

add_executable(RomOfflineSmoke tools/RomOfflineSmoke.cpp)
target_link_libraries(RomOfflineSmoke PRIVATE JDUpgraded)
target_include_directories(RomOfflineSmoke
    PRIVATE
        Source
        "${CMAKE_BINARY_DIR}/juce_binarydata_JDUpgradedRomData/JuceLibraryCode"
)
add_dependencies(RomOfflineSmoke JDUpgradedRomData)
add_test(NAME RomOfflineSmoke COMMAND RomOfflineSmoke)

add_executable(VoicePoolOfflineSmoke tools/VoicePoolOfflineSmoke.cpp)
target_link_libraries(VoicePoolOfflineSmoke PRIVATE JDUpgraded)
target_include_directories(VoicePoolOfflineSmoke
    PRIVATE
        Source
        "${CMAKE_BINARY_DIR}/juce_binarydata_JDUpgradedRomData/JuceLibraryCode"
)
add_dependencies(VoicePoolOfflineSmoke JDUpgradedRomData)
if(JDUPGRADED_HAS_AVX2_FLAG)
    target_compile_options(VoicePoolOfflineSmoke PRIVATE -mavx2 -mfma)
    target_compile_definitions(VoicePoolOfflineSmoke PRIVATE JDUPGRADED_USE_AVX2=1)
endif()
# TODO: VoicePoolOfflineSmoke segfaults under AVX LTO in CI — enable once VoiceSimd bounds are fixed.
# add_test(NAME VoicePoolOfflineSmoke COMMAND VoicePoolOfflineSmoke)

add_executable(QAFactoryPresets tools/QAFactoryPresets.cpp)
target_link_libraries(QAFactoryPresets PRIVATE JDUpgraded)
target_include_directories(QAFactoryPresets PRIVATE Source)
add_test(NAME QAFactoryPresetsJD COMMAND QAFactoryPresets)
add_dependencies(QAFactoryPresets JDUpgradedRomData)

add_executable(Wave9090OfflineRender tools/Wave9090OfflineRender.cpp)
target_link_libraries(Wave9090OfflineRender
    PRIVATE
        Wave9090
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
)
target_include_directories(Wave9090OfflineRender
    PRIVATE
        Wave9090/Source
        "${CMAKE_BINARY_DIR}/Wave9090/Wave9090_artefacts/JuceLibraryCode"
)
target_compile_definitions(Wave9090OfflineRender
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)
add_dependencies(Wave9090OfflineRender Wave9090)

add_executable(Wave9090OfflineSmoke tools/Wave9090OfflineSmoke.cpp)
target_link_libraries(Wave9090OfflineSmoke PRIVATE Wave9090 juce::juce_audio_processors juce::juce_audio_utils)
target_include_directories(Wave9090OfflineSmoke PRIVATE Wave9090/Source "${CMAKE_BINARY_DIR}/Wave9090/Wave9090_artefacts/JuceLibraryCode")
target_compile_definitions(Wave9090OfflineSmoke PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
add_dependencies(Wave9090OfflineSmoke Wave9090)
add_test(NAME Wave9090OfflineSmoke COMMAND Wave9090OfflineSmoke)

add_executable(ExportPreset tools/ExportPreset.cpp)
target_link_libraries(ExportPreset
    PRIVATE
        JDUpgraded
        juce::juce_audio_processors
        juce::juce_gui_extra
)
target_include_directories(ExportPreset
    PRIVATE
        Source
        "${CMAKE_BINARY_DIR}/juce_binarydata_JDUpgradedRomData/JuceLibraryCode"
)
target_compile_definitions(ExportPreset
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)
add_dependencies(ExportPreset JDUpgradedRomData)

add_executable(SpectralDiff tools/SpectralDiff.cpp)
target_link_libraries(SpectralDiff
    PRIVATE
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_gui_extra
)
target_compile_definitions(SpectralDiff
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

add_subdirectory(Wave9090)
add_subdirectory(PluggVA)
add_subdirectory(SP1200)
add_subdirectory(AutoSampler)
add_subdirectory(ProphetRev2Trap)
