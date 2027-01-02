cmake_minimum_required(VERSION 3.22)

project(WaveDeck VERSION 1.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../StagePlayer/build/_deps/juce-src/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/../../StagePlayer/build/_deps/juce-src" CACHE PATH "Offline JUCE source" FORCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../StagePlayerPro/build/_deps/juce-src/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/../../StagePlayerPro/build/_deps/juce-src" CACHE PATH "Offline JUCE source" FORCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../../StagePlayer/build/_deps/juce-src/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/../../../StagePlayer/build/_deps/juce-src" CACHE PATH "Offline JUCE source" FORCE)
endif()

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.6
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

set(WAVEDECK_CORE_SOURCES
    src/Core/ThemePalette.h
    src/Core/QrCode.h
    src/Core/WaveDeckConfig.h
    src/Core/WaveDeckConfig.cpp
    src/Core/PlaylistModel.h
    src/Core/PlaylistModel.cpp
    src/Core/UsbDriveService.h
    src/Core/UsbDriveService.cpp
    src/Core/StageLightClient.h
    src/Core/StageLightClient.cpp
    src/Net/RemoteServer.h
    src/Net/RemoteServer.cpp
)

set(WAVEDECK_AUDIO_SOURCES
    src/Audio/WaveDeckAudioEngine.h
    src/Audio/WaveDeckAudioEngine.cpp
)

set(WAVEDECK_UI_SOURCES
    src/UI/WaveDeckLookAndFeel.h
    src/UI/WaveDeckLookAndFeel.cpp
    src/UI/VuMeterComponent.h
    src/UI/WaveformComponent.h
    src/UI/WaveformComponent.cpp
    src/UI/MixerPanelComponent.h
    src/UI/MixerPanelComponent.cpp
    src/UI/FileBrowserPane.h
    src/UI/FileBrowserPane.cpp
    src/UI/UsbStickBarComponent.h
    src/UI/UsbStickBarComponent.cpp
    src/UI/PlaylistComponent.h
    src/UI/PlaylistComponent.cpp
    src/UI/QrDialogComponent.h
    src/UI/TransportDockWindow.h
    src/UI/TransportDockWindow.cpp
    src/UI/MainComponent.h
    src/UI/MainComponent.cpp
    src/Main.cpp
)

set(WAVEDECK_COMPILE_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_OGGVORBIS=1
    JUCE_USE_FLAC=1
    JUCE_APPLICATION_NAME_STRING="WaveDeck"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
)

if(UNIX AND NOT APPLE)
    list(APPEND WAVEDECK_COMPILE_DEFS
        JUCE_ALSA=1
        JUCE_JACK=1
    )
endif()

if(WIN32)
    list(APPEND WAVEDECK_COMPILE_DEFS
        NOMINMAX=1
        WIN32_LEAN_AND_MEAN=1
    )
endif()

juce_add_gui_app(WaveDeck
    PRODUCT_NAME "WaveDeck"
    COMPANY_NAME "StageAudio"
    BUNDLE_ID "com.stageaudio.wavedeck"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/../TouchPortalPlugin/Icons/16_wavedeck_logo.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/../TouchPortalPlugin/Icons/16_wavedeck_logo.png"
)

target_sources(WaveDeck PRIVATE
    ${WAVEDECK_CORE_SOURCES}
    ${WAVEDECK_AUDIO_SOURCES}
    ${WAVEDECK_UI_SOURCES}
)

target_include_directories(WaveDeck PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(MSVC)
    target_compile_options(WaveDeck PRIVATE /utf-8 /W4)
else()
    target_compile_options(WaveDeck PRIVATE -Wall -Wextra)
endif()

target_compile_definitions(WaveDeck PRIVATE
    ${WAVEDECK_COMPILE_DEFS}
)

target_link_libraries(WaveDeck PRIVATE
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
)

juce_add_console_app(WaveDeckLinuxTests
    PRODUCT_NAME "WaveDeckLinuxTests"
)

target_sources(WaveDeckLinuxTests PRIVATE
    ${WAVEDECK_CORE_SOURCES}
    tests/WaveDeckLinuxTests.cpp
)

target_include_directories(WaveDeckLinuxTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(MSVC)
    target_compile_options(WaveDeckLinuxTests PRIVATE /utf-8 /W4)
else()
    target_compile_options(WaveDeckLinuxTests PRIVATE -Wall -Wextra)
endif()

target_compile_definitions(WaveDeckLinuxTests PRIVATE
    ${WAVEDECK_COMPILE_DEFS}
)

target_link_libraries(WaveDeckLinuxTests PRIVATE
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_recommended_config_flags
)
