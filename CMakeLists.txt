cmake_minimum_required(VERSION 3.22)
project(MiniDAW VERSION 0.8.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# --- JUCE (pinned; bump the tag when you want a newer release) -------------
set(JUCE_BUILD_EXTRAS OFF CACHE BOOL "Do not build JUCE extras" FORCE)
set(JUCE_BUILD_EXAMPLES OFF CACHE BOOL "Do not build JUCE examples" FORCE)
set(MINIDAW_JUCE_SOURCE_DIR "" CACHE PATH "Optional path to an existing JUCE 8.0.4 checkout")
if(MINIDAW_JUCE_SOURCE_DIR AND EXISTS "${MINIDAW_JUCE_SOURCE_DIR}/CMakeLists.txt")
    add_subdirectory("${MINIDAW_JUCE_SOURCE_DIR}" JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_gui_app(MiniDAW
    PRODUCT_NAME "Mini DAW"
    COMPANY_NAME "MiniDAW Project"
    VERSION      0.8.2
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Mini DAW needs the microphone to record audio.")

target_sources(MiniDAW PRIVATE
    Source/Main.cpp
    Source/AudioEngine.cpp)

target_compile_definitions(MiniDAW PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:MiniDAW,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:MiniDAW,JUCE_VERSION>")


if(WIN32)
    target_compile_definitions(MiniDAW PRIVATE JUCE_PLUGINHOST_VST3=1)
else()
    target_compile_definitions(MiniDAW PRIVATE JUCE_PLUGINHOST_VST3=0)
endif()

target_link_libraries(MiniDAW
    PRIVATE
        juce::juce_core
        juce::juce_events
        juce::juce_graphics
        juce::juce_data_structures
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_devices
        juce::juce_audio_processors   # needed from Phase 2 (plugin hosting)
        juce::juce_audio_utils        # AudioDeviceSelectorComponent lives here
        juce::juce_dsp
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# --- Optional: ASIO on Windows ---------------------------------------------
# Download Steinberg's ASIO SDK yourself, set ASIO_SDK_DIR to its folder.
# (Check the ASIO licence terms before distributing a build.)
if(WIN32 AND DEFINED ENV{ASIO_SDK_DIR})
    target_compile_definitions(MiniDAW PRIVATE JUCE_ASIO=1)
    target_include_directories(MiniDAW PRIVATE
        $ENV{ASIO_SDK_DIR}/common
        $ENV{ASIO_SDK_DIR}/host
        $ENV{ASIO_SDK_DIR}/host/pc)
endif()
