cmake_minimum_required(VERSION 3.22)

project(DiskLordzAudio VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../JUCE_VERSION")
  file(READ "${CMAKE_CURRENT_LIST_DIR}/../JUCE_VERSION" JUCE_PINNED_VERSION)
  string(STRIP "${JUCE_PINNED_VERSION}" JUCE_PINNED_VERSION)
else()
  set(JUCE_PINNED_VERSION "8.0.15")
endif()

include(FetchContent)
FetchContent_Declare(
  JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE
  GIT_TAG ${JUCE_PINNED_VERSION}
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

add_subdirectory(Products/ChordEngine)

option(DISKLOORDZ_AUDIO_BUILD_TESTS "Build CHORD ENGINE unit tests" ON)
if(DISKLOORDZ_AUDIO_BUILD_TESTS)
    add_executable(ChordEngine_MusicTheoryTests
        Tests/MusicTheoryTests/ChordEngineTheoryTests.cpp
        DPF-MIDI/MusicTheory/MusicTheory.cpp
    )
    target_include_directories(ChordEngine_MusicTheoryTests PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_CURRENT_LIST_DIR}/DPF-MIDI/MusicTheory
    )
    add_executable(ChordEngine_VoicingMetrics
        Tests/VoicingMetrics/ChordEngineVoicingMetrics.cpp
        DPF-MIDI/MusicTheory/MusicTheory.cpp
        Products/ChordEngine/Source/ProgressionLibrary.cpp
    )
    target_include_directories(ChordEngine_VoicingMetrics PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_CURRENT_LIST_DIR}/DPF-MIDI/MusicTheory
        ${CMAKE_CURRENT_LIST_DIR}/Products/ChordEngine/Source
    )
    add_test(NAME ChordEngine_VoicingMetrics COMMAND ChordEngine_VoicingMetrics)

    add_executable(ChordEngine_VoicingContractTests
        Tests/MusicTheoryTests/ChordEngineVoicingContractTests.cpp
        DPF-MIDI/MusicTheory/MusicTheory.cpp
    )
    target_include_directories(ChordEngine_VoicingContractTests PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_CURRENT_LIST_DIR}/DPF-MIDI/MusicTheory
    )
    add_test(NAME ChordEngine_VoicingContractTests COMMAND ChordEngine_VoicingContractTests)

    add_test(NAME ChordEngine_MusicTheoryTests COMMAND ChordEngine_MusicTheoryTests)
    add_test(NAME ChordEngine_PreviewSynthMetrics COMMAND ChordEngine_PreviewSynthMetrics all)
    add_executable(ChordEngine_PreviewSynthRetargetContractTests
        Tests/PreviewSynthMetrics/PreviewSynthRetargetContractTests.cpp
        Products/ChordEngine/Source/PreviewSynth.cpp
    )
    target_include_directories(ChordEngine_PreviewSynthRetargetContractTests PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_CURRENT_LIST_DIR}/Products/ChordEngine/Source
    )
    target_link_libraries(ChordEngine_PreviewSynthRetargetContractTests PRIVATE
        juce::juce_audio_basics
    )
    target_compile_definitions(ChordEngine_PreviewSynthRetargetContractTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
    )
    add_test(NAME ChordEngine_PreviewSynthRetargetContractTests
             COMMAND ChordEngine_PreviewSynthRetargetContractTests)

    add_executable(ChordEngine_HostMidiTests
        Tests/HostMidiTests/ChordEngineHostMidiTests.cpp
    )
    target_include_directories(ChordEngine_HostMidiTests PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_BINARY_DIR}/Products/ChordEngine/ChordEngine_artefacts/JuceLibraryCode
    )
    target_link_libraries(ChordEngine_HostMidiTests PRIVATE
        ChordEngine
        juce::juce_audio_processors
        juce::juce_audio_basics
    )
    target_compile_definitions(ChordEngine_HostMidiTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
    )
    add_test(NAME ChordEngine_HostMidiTests COMMAND ChordEngine_HostMidiTests)

    add_executable(ChordEngine_PreviewSynthMetrics
        Tests/PreviewSynthMetrics/PreviewSynthMetrics.cpp
        Products/ChordEngine/Source/PreviewSynth.cpp
    )
    target_include_directories(ChordEngine_PreviewSynthMetrics PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        ${CMAKE_CURRENT_LIST_DIR}/Products/ChordEngine/Source
    )
    target_link_libraries(ChordEngine_PreviewSynthMetrics PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_dsp
    )
    target_compile_definitions(ChordEngine_PreviewSynthMetrics PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
    )
    if(CHORDENGINE_PREVIEW_RETARGET)
        target_compile_definitions(ChordEngine_PreviewSynthMetrics PRIVATE CHORDENGINE_PREVIEW_RETARGET=1)
    endif()
endif()
