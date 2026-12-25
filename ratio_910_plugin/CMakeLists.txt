cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest supported macOS")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal build")
project(Ratio910 VERSION 0.1.0 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(RATIO910_AU_MIDI "Build the AU as a MIDI-controlled effect, for keyboard mode in Logic" OFF)
option(RATIO910_INSTALL "Copy the built plugins into the user's plugin folders" OFF)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

if(RATIO910_AU_MIDI)
    set(au_type kAudioUnitType_MusicEffect)
else()
    set(au_type kAudioUnitType_Effect)
endif()

juce_add_plugin(Ratio910
    PRODUCT_NAME "Ratio 910"
    COMPANY_NAME "Ratio 910"
    BUNDLE_ID com.ratio910.plugin
    PLUGIN_MANUFACTURER_CODE Rtio
    PLUGIN_CODE R910
    FORMATS AU VST3 Standalone
    AU_MAIN_TYPE ${au_type}
    VST3_CATEGORIES Fx "Pitch Shift" Delay
    NEEDS_MIDI_INPUT TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Ratio 910 processes your audio input."
    COPY_PLUGIN_AFTER_BUILD ${RATIO910_INSTALL})

target_sources(Ratio910 PRIVATE plugin/Processor.cpp plugin/Editor.cpp)
target_compile_definitions(Ratio910 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Ratio910
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)

enable_testing()
add_executable(engine_test tests/engine_test.cpp)
add_test(NAME engine COMMAND engine_test)
juce_add_console_app(plugin_test)
target_sources(plugin_test PRIVATE tests/plugin_test.cpp plugin/Processor.cpp plugin/Editor.cpp)
target_compile_definitions(plugin_test PRIVATE
    JucePlugin_Name="Ratio 910"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
target_link_libraries(plugin_test
    PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
add_test(NAME plugin COMMAND plugin_test)
