cmake_minimum_required(VERSION 3.22)

project(StagePlayerPro VERSION 2.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
endif()

option(STAGEPLAYER_BUILD_TESTS "Automatisierte Engine-Tests mitbauen" ON)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.6
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

if(WIN32)
    FetchContent_Declare(
        steinberg_asio_sdk
        GIT_REPOSITORY https://github.com/audiosdk/asio.git
        GIT_TAG        496a0765b8bb9c26f764f22f9a9712a937177db2
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(steinberg_asio_sdk)
endif()

set(STAGEPLAYER_ENGINE_SOURCES
    src/Audio/RecTapSharedMemory.h
    src/Config/AppConfig.h
    src/Config/AppConfig.cpp
    src/Engine/BeatMap.h
    src/Engine/BeatMap.cpp
    src/Engine/BeatSyncTracker.h
    src/Engine/BeatSyncTracker.cpp
    src/Engine/ClickBeatAnalyzer.h
    src/Engine/ClickBeatAnalyzer.cpp
    src/Engine/Dmxc3MidiLightImporter.h
    src/Engine/Dmxc3MidiLightImporter.cpp
    src/Engine/LightCueScheduler.h
    src/Engine/LightCueScheduler.cpp
    src/Engine/LightCueTrack.h
    src/Engine/LightCueTrack.cpp
    src/Engine/WingCueTrack.h
    src/Engine/WingCueTrack.cpp
    src/Engine/TrackTypes.h
    src/Engine/SongData.h
    src/Engine/WsolaTimeStretcher.h
    src/Engine/SongLoader.h
    src/Engine/SongLoader.cpp
    src/Engine/MidiOutputDispatcher.h
    src/Engine/MidiOutputDispatcher.cpp
    src/Engine/StageEngine.h
    src/Engine/StageEngine.cpp
    src/Library/LibraryTypes.h
    src/Library/BandHelperImporter.h
    src/Library/BandHelperImporter.cpp
    src/Library/SongLibraryManager.h
    src/Library/SongLibraryManager.cpp
    src/Library/ShowIntegrityChecker.h
    src/Library/ShowIntegrityChecker.cpp
    src/Midi/MidiRemoteController.h
    src/Midi/MidiRemoteController.cpp
    src/Network/OscRemoteServer.h
    src/Network/OscRemoteServer.cpp
    src/Network/RedundancySyncManager.h
    src/Network/RedundancySyncManager.cpp
    src/Network/WingOscClient.h
    src/Network/WingOscClient.cpp
    src/System/RuntimeHardening.h
    src/System/RuntimeHardening.cpp
    src/System/ShowBlackboxLog.h
    src/System/ShowBlackboxLog.cpp
    src/Web/QrCodeGenerator.h
    src/Web/WebAppHtml.h
    src/Web/StageLightBridgeClient.h
    src/Web/StageLightBridgeClient.cpp
    src/Web/StageWebServer.h
    src/Web/StageWebServer.cpp
)

set(STAGEPLAYER_UI_SOURCES
    src/UI/StageLookAndFeel.h
    src/UI/StageLookAndFeel.cpp
    src/UI/LevelMeterComponent.h
    src/UI/TimelineWaveformComponent.h
    src/UI/TimelineWaveformComponent.cpp
    src/UI/TransportHeaderComponent.h
    src/UI/TransportHeaderComponent.cpp
    src/UI/SongMixPopover.h
    src/UI/SongMixPopover.cpp
    src/UI/LibraryPlaylistPanel.h
    src/UI/LibraryPlaylistPanel.cpp
    src/UI/PlaylistEditorDialog.h
    src/UI/PlaylistEditorDialog.cpp
    src/UI/BandHelperImportDialog.h
    src/UI/BandHelperImportDialog.cpp
    src/UI/TrackMixerPanel.h
    src/UI/TrackMixerPanel.cpp
    src/UI/MidiControlDialog.h
    src/UI/MidiControlDialog.cpp
    src/UI/MidiOverviewDialog.h
    src/UI/MidiOverviewDialog.cpp
    src/UI/RoutingSetupDialog.h
    src/UI/RoutingSetupDialog.cpp
    src/UI/WebRemoteDialog.h
    src/UI/WebRemoteDialog.cpp
    src/UI/StageLightDialog.h
    src/UI/StageLightDialog.cpp
    src/UI/OscRemoteDialog.h
    src/UI/OscRemoteDialog.cpp
    src/UI/WingOscDialog.h
    src/UI/WingOscDialog.cpp
    src/UI/ShowCheckDialog.h
    src/UI/ShowCheckDialog.cpp
    src/UI/DiagnosticsLogDialog.h
    src/UI/DiagnosticsLogDialog.cpp
    src/UI/RedundancyDialog.h
    src/UI/RedundancyDialog.cpp
    src/UI/MainComponent.h
    src/UI/MainComponent.cpp
    src/Main.cpp
)

set(STAGEPLAYER_COMPILE_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_APPLICATION_NAME_STRING="StagePlayer Pro"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
)

if(WIN32)
    list(APPEND STAGEPLAYER_COMPILE_DEFS
        JUCE_ASIO=1
        JUCE_WASAPI=1
        JUCE_DIRECTSOUND=1
        NOMINMAX=1
        WIN32_LEAN_AND_MEAN=1
    )
elseif(UNIX AND NOT APPLE)
    list(APPEND STAGEPLAYER_COMPILE_DEFS
        JUCE_ALSA=1
        JUCE_JACK=1
    )
endif()

juce_add_gui_app(StagePlayerPro
    VERSION "${PROJECT_VERSION}"
    PRODUCT_NAME "StagePlayerPro"
    COMPANY_NAME "StageAudio"
    BUNDLE_ID "com.stageaudio.stageplayerpro"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon_small.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "StagePlayer Pro benötigt Zugriff auf das Audio-Interface für Mehrspur-Bühnenbetrieb."
)

target_sources(StagePlayerPro PRIVATE
    ${STAGEPLAYER_ENGINE_SOURCES}
    ${STAGEPLAYER_UI_SOURCES}
)

target_include_directories(StagePlayerPro PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(WIN32)
    target_include_directories(StagePlayerPro PRIVATE
        ${steinberg_asio_sdk_SOURCE_DIR}/common
    )
    if(MSVC)
        target_compile_options(StagePlayerPro PRIVATE /utf-8 /W4)
    endif()
endif()

target_compile_definitions(StagePlayerPro PRIVATE
    ${STAGEPLAYER_COMPILE_DEFS}
)

target_link_libraries(StagePlayerPro PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
)

if(UNIX AND NOT APPLE)
    target_link_libraries(StagePlayerPro PRIVATE rt)
endif()

if(STAGEPLAYER_BUILD_TESTS)
    juce_add_console_app(StagePlayerProTests
        PRODUCT_NAME "StagePlayerProTests"
    )

    target_sources(StagePlayerProTests PRIVATE
        ${STAGEPLAYER_ENGINE_SOURCES}
        tests/EngineVerifyTests.cpp
    )

    target_include_directories(StagePlayerProTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )

    if(WIN32)
        target_include_directories(StagePlayerProTests PRIVATE
            ${steinberg_asio_sdk_SOURCE_DIR}/common
        )
        if(MSVC)
            target_compile_options(StagePlayerProTests PRIVATE /utf-8)
        endif()
    endif()

    target_compile_definitions(StagePlayerProTests PRIVATE
        ${STAGEPLAYER_COMPILE_DEFS}
    )

    target_link_libraries(StagePlayerProTests PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_core
        juce::juce_data_structures
        juce::juce_events
        juce::juce_recommended_config_flags
    )

    if(UNIX AND NOT APPLE)
        target_link_libraries(StagePlayerProTests PRIVATE rt)
    endif()
endif()
