cmake_minimum_required(VERSION 3.22)

project(FMRadio VERSION 1.1.4 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(JUCE_DIR "/workspace/JUCE" CACHE PATH "Path to the JUCE 8 source tree")
add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)

if(WIN32)
    set(FMRADIO_DEFAULT_FORMATS VST3)
else()
    set(FMRADIO_DEFAULT_FORMATS VST3 Standalone)
endif()
set(FMRADIO_FORMATS "${FMRADIO_DEFAULT_FORMATS}" CACHE STRING "JUCE plugin formats to build")

option(FMRADIO_USE_FFMPEG "Decode MP3/AAC/HLS with FFmpeg" ON)
option(FMRADIO_REQUIRE_FFMPEG "Fail if FFmpeg is unavailable" OFF)

if(WIN32)
    set(FMRADIO_PRODUCT_NAME "Radio Huba (Glinki Audio)")
else()
    set(FMRADIO_PRODUCT_NAME "Radio Huba")
endif()

juce_add_plugin(FMRadio
    COMPANY_NAME "Glinki Audio"
    BUNDLE_ID com.glinkiaudio.fmradio
    PLUGIN_MANUFACTURER_CODE Glka
    PLUGIN_CODE FmRd
    AU_MAIN_TYPE kAudioUnitType_Generator
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    FORMATS ${FMRADIO_FORMATS}
    PRODUCT_NAME "${FMRADIO_PRODUCT_NAME}"
    VST3_CATEGORIES "Instrument Generator Fx")

# The VST3 instrument needs an event bus in Live. An AU generator (augn)
# must reject MusicDeviceMIDIEvent. JUCE 8 shares the default across wrappers.
if(TARGET FMRadio_AU)
    target_compile_options(FMRadio_AU PRIVATE
        -UJucePlugin_WantsMidiInput
        -DJucePlugin_WantsMidiInput=0)
endif()

juce_add_binary_data(FMRadioFonts
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES
        resources/fonts/LiberationSans-Regular.ttf
        resources/fonts/LiberationSans-Bold.ttf
        resources/fonts/CascadiaCode.ttf)
set_target_properties(FMRadioFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(FMRADIO_SOURCES
    source/PluginProcessor.cpp
    source/PluginEditor.cpp
    source/RadioBrowser.cpp
    source/StreamEngine.cpp
    source/StreamEngineMf.cpp
    source/ui/Widgets.cpp)

target_sources(FMRadio PRIVATE ${FMRADIO_SOURCES})
target_include_directories(FMRadio PRIVATE source third_party)

target_compile_definitions(FMRadio
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=$<IF:$<BOOL:${WIN32}>,0,1>
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_MODAL_LOOPS_PERMITTED=1)

set(FMRADIO_FFMPEG_LIBS)
set(FMRADIO_FFMPEG_WIN_PREFIX "/workspace/deps/ffmpeg-win" CACHE PATH "Cross-built FFmpeg prefix for Windows")
if(FMRADIO_USE_FFMPEG)
    if(WIN32)
        set(_ffinc "${FMRADIO_FFMPEG_WIN_PREFIX}/include")
        set(_fflib "${FMRADIO_FFMPEG_WIN_PREFIX}/lib")
        if(EXISTS "${_ffinc}/libavformat/avformat.h")
            message(STATUS "Windows FFmpeg: ${FMRADIO_FFMPEG_WIN_PREFIX}")
            target_include_directories(FMRadio PRIVATE "${_ffinc}")
            target_compile_definitions(FMRadio PRIVATE FMRADIO_USE_FFMPEG=1)
            # Prefer the archive names our clang-cl FFmpeg install produces.
            foreach(_n avformat avcodec swresample avutil)
                if(EXISTS "${_fflib}/lib${_n}.a")
                    list(APPEND FMRADIO_FFMPEG_LIBS "${_fflib}/lib${_n}.a")
                elseif(EXISTS "${_fflib}/${_n}.lib")
                    list(APPEND FMRADIO_FFMPEG_LIBS "${_fflib}/${_n}.lib")
                endif()
            endforeach()
            list(APPEND FMRADIO_FFMPEG_LIBS bcrypt secur32 crypt32 ws2_32 ole32 user32)
        else()
            message(WARNING "Windows FFmpeg prefix not found at ${FMRADIO_FFMPEG_WIN_PREFIX}")
        endif()
    else()
        find_path(AVFORMAT_INCLUDE_DIR libavformat/avformat.h
            PATHS /usr/include/x86_64-linux-gnu /usr/include)
        find_library(AVFORMAT_LIBRARY avformat)
        find_library(AVCODEC_LIBRARY avcodec)
        find_library(AVUTIL_LIBRARY avutil)
        find_library(SWRESAMPLE_LIBRARY swresample)
        if(AVFORMAT_INCLUDE_DIR AND AVFORMAT_LIBRARY AND AVCODEC_LIBRARY AND AVUTIL_LIBRARY AND SWRESAMPLE_LIBRARY)
            message(STATUS "FFmpeg found: ${AVFORMAT_LIBRARY}")
            target_include_directories(FMRadio PRIVATE ${AVFORMAT_INCLUDE_DIR})
            target_compile_definitions(FMRadio PRIVATE FMRADIO_USE_FFMPEG=1)
            set(FMRADIO_FFMPEG_LIBS ${AVFORMAT_LIBRARY} ${AVCODEC_LIBRARY} ${AVUTIL_LIBRARY} ${SWRESAMPLE_LIBRARY})
        else()
            message(WARNING "FFmpeg not found; building with minimp3 only")
        endif()
    endif()
endif()

if(FMRADIO_REQUIRE_FFMPEG AND NOT FMRADIO_FFMPEG_LIBS)
    message(FATAL_ERROR "Radio Huba requires FFmpeg for this build")
endif()

target_link_libraries(FMRadio
    PRIVATE
        FMRadioFonts
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        ${FMRADIO_FFMPEG_LIBS})

if(WIN32)
    target_compile_definitions(FMRadio PRIVATE FMRADIO_USE_MEDIAFOUNDATION=1)
    target_link_libraries(FMRadio PRIVATE mfplat mfreadwrite mf mfuuid ole32)
endif()

if(UNIX AND NOT APPLE)
    find_package(Freetype)
    find_package(PkgConfig)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(FONTCONFIG fontconfig)
    endif()
    set(FMRADIO_LINUX_LIBS)
    if(FREETYPE_FOUND)
        list(APPEND FMRADIO_LINUX_LIBS ${FREETYPE_LIBRARIES})
    else()
        list(APPEND FMRADIO_LINUX_LIBS freetype)
    endif()
    if(FONTCONFIG_FOUND)
        list(APPEND FMRADIO_LINUX_LIBS ${FONTCONFIG_LIBRARIES})
    else()
        list(APPEND FMRADIO_LINUX_LIBS fontconfig)
    endif()
    list(APPEND FMRADIO_LINUX_LIBS expat curl)
    target_link_libraries(FMRadio PRIVATE ${FMRADIO_LINUX_LIBS})
endif()

# Headless pipeline test (Linux / host builds only)
if(NOT CMAKE_CROSSCOMPILING)
    if(UNIX AND AVFORMAT_LIBRARY)
        add_executable(FMRadioStreamSmoke
            tests/stream_smoke.cpp
            source/RadioBrowser.cpp
            source/StreamEngine.cpp
            source/StreamEngineMf.cpp)
        target_include_directories(FMRadioStreamSmoke PRIVATE source third_party "${AVFORMAT_INCLUDE_DIR}")
        target_compile_definitions(FMRadioStreamSmoke PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=1 JUCE_MODAL_LOOPS_PERMITTED=1 FMRADIO_USE_FFMPEG=1)
        target_link_libraries(FMRadioStreamSmoke PRIVATE
            juce::juce_core juce::juce_events juce::juce_audio_basics juce::juce_audio_formats
            ${FMRADIO_FFMPEG_LIBS} curl)
    endif()

    add_executable(FMRadioHeadless
        tests/headless_play.cpp
        source/RadioBrowser.cpp
        source/StreamEngine.cpp
        source/StreamEngineMf.cpp)
    target_include_directories(FMRadioHeadless PRIVATE source third_party)
    target_compile_definitions(FMRadioHeadless PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        $<$<BOOL:${AVFORMAT_LIBRARY}>:FMRADIO_USE_FFMPEG=1>)
    if(AVFORMAT_INCLUDE_DIR)
        target_include_directories(FMRadioHeadless PRIVATE ${AVFORMAT_INCLUDE_DIR})
    endif()
    target_link_libraries(FMRadioHeadless PRIVATE
        juce::juce_core
        juce::juce_events
        juce::juce_audio_basics
        juce::juce_audio_formats
        ${FMRADIO_FFMPEG_LIBS}
        curl)

    add_executable(FMRadioContinuity
        tests/continuity_play.cpp
        source/RadioBrowser.cpp
        source/StreamEngine.cpp
        source/StreamEngineMf.cpp)
    target_include_directories(FMRadioContinuity PRIVATE source third_party)
    target_compile_definitions(FMRadioContinuity PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        $<$<BOOL:${AVFORMAT_LIBRARY}>:FMRADIO_USE_FFMPEG=1>)
    if(AVFORMAT_INCLUDE_DIR)
        target_include_directories(FMRadioContinuity PRIVATE ${AVFORMAT_INCLUDE_DIR})
    endif()
    target_link_libraries(FMRadioContinuity PRIVATE
        juce::juce_core
        juce::juce_events
        juce::juce_audio_basics
        juce::juce_audio_formats
        ${FMRADIO_FFMPEG_LIBS}
        curl)

    add_executable(FMRadioLiveCodecs
        tests/live_codecs.cpp
        source/RadioBrowser.cpp
        source/StreamEngine.cpp
        source/StreamEngineMf.cpp)
    target_include_directories(FMRadioLiveCodecs PRIVATE source third_party)
    target_compile_definitions(FMRadioLiveCodecs PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        $<$<BOOL:${AVFORMAT_LIBRARY}>:FMRADIO_USE_FFMPEG=1>)
    if(AVFORMAT_INCLUDE_DIR)
        target_include_directories(FMRadioLiveCodecs PRIVATE ${AVFORMAT_INCLUDE_DIR})
    endif()
    target_link_libraries(FMRadioLiveCodecs PRIVATE
        juce::juce_core
        juce::juce_events
        juce::juce_audio_basics
        juce::juce_audio_formats
        ${FMRADIO_FFMPEG_LIBS}
        curl)
endif()

# Optional Windows console harness (same engine as the plugin), built during cross-compile.
if(WIN32 AND CMAKE_CROSSCOMPILING)
    add_executable(FMRadioWinTest
        tests/live_codecs.cpp
        source/RadioBrowser.cpp
        source/StreamEngine.cpp
        source/StreamEngineMf.cpp)
    target_include_directories(FMRadioWinTest PRIVATE source third_party)
    target_compile_definitions(FMRadioWinTest PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_MODAL_LOOPS_PERMITTED=1)
    if(FMRADIO_USE_FFMPEG AND EXISTS "${FMRADIO_FFMPEG_WIN_PREFIX}/include/libavformat/avformat.h")
        target_include_directories(FMRadioWinTest PRIVATE "${FMRADIO_FFMPEG_WIN_PREFIX}/include")
        target_compile_definitions(FMRadioWinTest PRIVATE FMRADIO_USE_FFMPEG=1)
    endif()
    target_link_libraries(FMRadioWinTest PRIVATE
        juce::juce_core
        juce::juce_events
        juce::juce_audio_basics
        juce::juce_audio_formats
        ${FMRADIO_FFMPEG_LIBS}
        wininet)
endif()
