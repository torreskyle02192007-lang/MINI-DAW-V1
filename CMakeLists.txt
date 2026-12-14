cmake_minimum_required(VERSION 3.22)
project(MiniDAW VERSION 1.5.0 LANGUAGES C CXX)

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
    BUNDLE_ID    "com.minidaw.app"
    VERSION      1.5.0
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


# VST3 hosting: on by default on Windows. Can be forced on elsewhere for compile checks.
if(WIN32)
    set(_minidaw_vst3_default ON)
else()
    set(_minidaw_vst3_default OFF)
endif()
option(MINIDAW_ENABLE_VST3 "Enable VST3 plug-in hosting" ${_minidaw_vst3_default})
if(MINIDAW_ENABLE_VST3)
    target_compile_definitions(MiniDAW PRIVATE JUCE_PLUGINHOST_VST3=1)
else()
    target_compile_definitions(MiniDAW PRIVATE JUCE_PLUGINHOST_VST3=0)
endif()

if(MSVC)
    # Static CRT: the .exe runs on a clean Windows PC without the VC++ redistributable.
    set_property(TARGET MiniDAW PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # 8 MB main-thread stack (Windows default is 1 MB).
    target_link_options(MiniDAW PRIVATE /STACK:8388608)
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

# --- Headless logic tests (run in CI) --------------------------------------
option(MINIDAW_BUILD_TESTS "Build the MiniDAWTests logic tests" ON)
if(MINIDAW_BUILD_TESTS)
    juce_add_console_app(MiniDAWTests PRODUCT_NAME "MiniDAWTests" BUNDLE_ID "com.minidaw.tests")
    target_sources(MiniDAWTests PRIVATE tests/Tests.cpp)
    target_compile_definitions(MiniDAWTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=0)
    if(MSVC)
        set_property(TARGET MiniDAWTests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    target_link_libraries(MiniDAWTests
        PRIVATE
            juce::juce_core juce::juce_events juce::juce_graphics juce::juce_data_structures
            juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_devices
            juce::juce_audio_processors juce::juce_audio_utils juce::juce_dsp juce::juce_gui_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
