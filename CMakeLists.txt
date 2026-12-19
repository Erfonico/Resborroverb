cmake_minimum_required(VERSION 3.22)

# Bump this line and push to main to publish a new release.
set(RESBORROVERB_VERSION 0.2.0)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

project(Resborroverb VERSION ${RESBORROVERB_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(RESBORROVERB_BUILD_TESTS "Build the unit tests" ON)
option(RESBORROVERB_BUILD_PLUGIN "Build the plugin" ON)
option(RESBORROVERB_BUILD_SNAPSHOT "Build the tool that renders the editor to a PNG" OFF)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.10
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

set(RESB_CORE_SOURCES
    Source/Dsp/ReverbEngine.cpp
    Source/Update/UpdateLogic.cpp)

if(RESBORROVERB_BUILD_PLUGIN)
    if(APPLE)
        set(RESB_FORMATS AU VST3)
    else()
        set(RESB_FORMATS VST3)
    endif()

    juce_add_plugin(Resborroverb
        COMPANY_NAME "Erfonico"
        BUNDLE_ID com.erfonico.resborroverb
        PLUGIN_MANUFACTURER_CODE Erfo
        PLUGIN_CODE Rsbv
        FORMATS ${RESB_FORMATS}
        PRODUCT_NAME "Resborroverb"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        NEEDS_CURL TRUE
        NEEDS_WEB_BROWSER FALSE
        AU_MAIN_TYPE kAudioUnitType_Effect
        VST3_CATEGORIES Fx Reverb
        VERSION ${RESBORROVERB_VERSION})

    target_sources(Resborroverb PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Update/UpdateService.cpp
        ${RESB_CORE_SOURCES})

    target_compile_definitions(Resborroverb PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=1
        JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        RESBORROVERB_VERSION="${RESBORROVERB_VERSION}"
        RESBORROVERB_REPO="Erfonico/Resborroverb")

    target_link_libraries(Resborroverb
        PRIVATE
            juce::juce_audio_utils
            juce::juce_cryptography
            juce::juce_data_structures
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

if(RESBORROVERB_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(ResborroverbTests PRODUCT_NAME "ResborroverbTests")
    target_sources(ResborroverbTests PRIVATE Tests/Tests.cpp ${RESB_CORE_SOURCES})
    target_compile_definitions(ResborroverbTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_UNIT_TESTS=0)
    target_link_libraries(ResborroverbTests
        PRIVATE
            juce::juce_core
            juce::juce_audio_basics
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_test(NAME unit COMMAND ResborroverbTests)

    if(RESBORROVERB_BUILD_PLUGIN)
        juce_add_console_app(ResborroverbPluginTests PRODUCT_NAME "ResborroverbPluginTests")
        target_sources(ResborroverbPluginTests PRIVATE
            Tests/PluginTests.cpp
            Source/PluginProcessor.cpp
            Source/PluginEditor.cpp
            Source/Update/UpdateService.cpp
            ${RESB_CORE_SOURCES})
        target_compile_definitions(ResborroverbPluginTests PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=1
            JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
            JUCE_STANDALONE_APPLICATION=1
            RESBORROVERB_VERSION="${RESBORROVERB_VERSION}"
            RESBORROVERB_REPO="Erfonico/Resborroverb")
        target_link_libraries(ResborroverbPluginTests
            PRIVATE
                juce::juce_audio_utils
                juce::juce_cryptography
                juce::juce_data_structures
                juce::juce_dsp
            PUBLIC
                juce::juce_recommended_config_flags)
        add_test(NAME plugin COMMAND ResborroverbPluginTests)
    endif()
endif()

if(RESBORROVERB_BUILD_SNAPSHOT)
    juce_add_console_app(ResborroverbSnapshot PRODUCT_NAME "ResborroverbSnapshot")
    target_sources(ResborroverbSnapshot PRIVATE
        Tests/Snapshot.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Update/UpdateService.cpp
        ${RESB_CORE_SOURCES})
    target_compile_definitions(ResborroverbSnapshot PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=1
        JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
        JUCE_STANDALONE_APPLICATION=1
        JUCE_MODAL_LOOPS_PERMITTED=1
        RESBORROVERB_VERSION="${RESBORROVERB_VERSION}"
        RESBORROVERB_REPO="Erfonico/Resborroverb")
    target_link_libraries(ResborroverbSnapshot
        PRIVATE
            juce::juce_audio_utils
            juce::juce_cryptography
            juce::juce_data_structures
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags)
endif()
