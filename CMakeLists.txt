cmake_minimum_required(VERSION 3.22)
project(BLD VERSION 1.0.0 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(NOT DEFINED JUCE_DIR)
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
else()
    add_subdirectory(${JUCE_DIR} JUCE)
endif()

set(FORMATS VST3)
if(APPLE)
    list(APPEND FORMATS AU)
elseif(UNIX)
    list(APPEND FORMATS Standalone)   # Linux: a window to test the interface in
endif()

juce_add_binary_data(BLDAssets HEADER_NAME BinaryData.h NAMESPACE BinaryData SOURCES
    Resources/fonts/SpaceGrotesk-Bold.ttf
    Resources/fonts/SpaceGrotesk-Medium.ttf
    Resources/fonts/JetBrainsMono-Regular.ttf)
set_target_properties(BLDAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

set(BLD_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
if(WIN32)
    list(APPEND BLD_SOURCES Source/MediaWindows.cpp)
elseif(APPLE)
    list(APPEND BLD_SOURCES Source/MediaMac.mm)
    set_source_files_properties(Source/MediaMac.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
else()
    list(APPEND BLD_SOURCES Source/MediaFFmpeg.cpp)
endif()

# two plug-ins from one code base: BLD (instrument) and BLD FX (granulates the track it sits on)
function(bld_plugin TARGET NAME CODE IS_FX)
    if(IS_FX)
        set(SYNTH FALSE)
        set(AUTYPE kAudioUnitType_MusicEffect)
        set(CATS Fx)
        set(DESC "Granular effect: rebuilds whatever plays through it into grains")
    else()
        set(SYNTH TRUE)
        set(AUTYPE kAudioUnitType_MusicDevice)
        set(CATS Instrument Sampler)
        set(DESC "Granular synth, sampler and loop maker: build sound from audio and video")
    endif()
    juce_add_plugin(${TARGET}
        COMPANY_NAME "World Is Bond"
        BUNDLE_ID com.worldisbond.${CODE}
        PLUGIN_MANUFACTURER_CODE Lwrl
        PLUGIN_CODE ${CODE}
        PRODUCT_NAME "${NAME}"
        DESCRIPTION "${DESC}"
        FORMATS ${FORMATS}
        IS_SYNTH ${SYNTH}
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES ${CATS}
        AU_MAIN_TYPE ${AUTYPE})
    target_sources(${TARGET} PRIVATE ${BLD_SOURCES})
    target_include_directories(${TARGET} PRIVATE Source)
    target_compile_definitions(${TARGET} PUBLIC
        BLD_FX=$<IF:$<BOOL:${IS_FX}>,1,0>
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1 JUCE_USE_WINDOWS_MEDIA_FORMAT=1)
    target_link_libraries(${TARGET} PRIVATE BLDAssets juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp juce::juce_gui_extra
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
    if(WIN32)
        target_link_libraries(${TARGET} PRIVATE mfplat mfreadwrite mfuuid mf)
    elseif(APPLE)
        target_link_libraries(${TARGET} PRIVATE "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo" "-framework VideoToolbox")
    endif()
endfunction()

bld_plugin(BLD "BLD" Bldi FALSE)
bld_plugin(BLDFX "BLD FX" Bldx TRUE)

# media self-test (encode + decode through the OS), run in CI
add_executable(bld_mediatest tests/mediatest.cpp)
target_include_directories(bld_mediatest PRIVATE Source)
if(WIN32)
    target_sources(bld_mediatest PRIVATE Source/MediaWindows.cpp)
    target_link_libraries(bld_mediatest PRIVATE mfplat mfreadwrite mfuuid mf)
elseif(APPLE)
    target_sources(bld_mediatest PRIVATE Source/MediaMac.mm)
    set_source_files_properties(Source/MediaMac.mm TARGET_DIRECTORY bld_mediatest PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(bld_mediatest PRIVATE "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo" "-framework VideoToolbox")
else()
    target_sources(bld_mediatest PRIVATE Source/MediaFFmpeg.cpp)
endif()
target_compile_definitions(bld_mediatest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(bld_mediatest PRIVATE juce::juce_audio_basics juce::juce_graphics juce::juce_core juce::juce_events juce::juce_recommended_config_flags)

# engine tests (run in CI too)
add_executable(bld_enginetest tests/enginetest.cpp)
target_include_directories(bld_enginetest PRIVATE Source)
target_compile_definitions(bld_enginetest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(bld_enginetest PRIVATE juce::juce_dsp juce::juce_audio_formats juce::juce_audio_basics juce::juce_core juce::juce_events juce::juce_recommended_config_flags)
