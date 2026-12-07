cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal build")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS")

project(ZoneStudios VERSION 3.3.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
# reuse the JUCE copy already downloaded for ZoneTune (saves a download)
foreach(cand "${CMAKE_CURRENT_SOURCE_DIR}/../build/_deps/juce-src" "${CMAKE_CURRENT_SOURCE_DIR}/../ZoneTune/build/_deps/juce-src")
    if(NOT FETCHCONTENT_SOURCE_DIR_JUCE AND EXISTS "${cand}/CMakeLists.txt")
        get_filename_component(cand "${cand}" ABSOLUTE)
        set(FETCHCONTENT_SOURCE_DIR_JUCE "${cand}")
    endif()
endforeach()
FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(juce)

juce_add_gui_app(ZoneStudios
    PRODUCT_NAME "Zone Studios"
    COMPANY_NAME "Zone"
    BUNDLE_ID com.zonetune.zonestudios
    VERSION 3.3.0
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Zone Studios uses your microphone to record vocals."
    HARDENED_RUNTIME_ENABLED FALSE)

target_sources(ZoneStudios PRIVATE Source/Main.cpp)
# the Voice Cloner's engine script ships inside the app (Source/VoiceCloner.h writes it out before each job)
juce_add_binary_data(ZoneVoiceData SOURCES Source/voice/zonevoice.py)
if(WIN32)
    target_sources(ZoneStudios PRIVATE Source/PlatformWin.cpp)
    target_link_libraries(ZoneStudios PRIVATE psapi)
endif()
if(MSVC)
    # UTF-8 source text, big translation unit, parallel compile, static runtime (no VC++ redistributable needed)
    target_compile_options(ZoneStudios PRIVATE /utf-8 /bigobj /MP)
    set_property(TARGET ZoneStudios PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

target_compile_definitions(ZoneStudios PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_WINDOWS_MEDIA_FORMAT=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:ZoneStudios,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:ZoneStudios,JUCE_VERSION>")

target_link_libraries(ZoneStudios PRIVATE
    ZoneVoiceData
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_cryptography
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
