cmake_minimum_required(VERSION 3.22)

project(StageSync VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayer/build/_deps/juce-src/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayer/build/_deps/juce-src" CACHE PATH "Offline JUCE source" FORCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayerPro/build/_deps/juce-src/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayerPro/build/_deps/juce-src" CACHE PATH "Offline JUCE source" FORCE)
endif()

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.6
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

set(STAGESYNC_CORE_SOURCES
    src/Core/SyncTypes.h
    src/Core/SyncConfig.h
    src/Core/SyncConfig.cpp
    src/Core/FileHasher.h
    src/Core/FileHasher.cpp
    src/Core/UsbDriveDetector.h
    src/Core/UsbDriveDetector.cpp
    src/Core/SyncEngine.h
    src/Core/SyncEngine.cpp
)

set(STAGESYNC_UI_SOURCES
    src/UI/StageSyncLookAndFeel.h
    src/UI/StageSyncLookAndFeel.cpp
    src/UI/TargetCardComponent.h
    src/UI/TargetCardComponent.cpp
    src/UI/DiffPreviewDialog.h
    src/UI/DiffPreviewDialog.cpp
    src/UI/VersionBrowserPanel.h
    src/UI/VersionBrowserPanel.cpp
    src/UI/SourceSettingsDialog.h
    src/UI/SourceSettingsDialog.cpp
    src/UI/MainComponent.h
    src/UI/MainComponent.cpp
    src/Main.cpp
)

set(STAGESYNC_COMPILE_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_APPLICATION_NAME_STRING="StageSync"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
)

if(WIN32)
    list(APPEND STAGESYNC_COMPILE_DEFS
        NOMINMAX=1
        WIN32_LEAN_AND_MEAN=1
    )
endif()

juce_add_gui_app(StageSync
    PRODUCT_NAME "StageSync"
    COMPANY_NAME "StageAudio"
    BUNDLE_ID "com.stageaudio.stagesync"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon_small.png"
)

target_sources(StageSync PRIVATE
    ${STAGESYNC_CORE_SOURCES}
    ${STAGESYNC_UI_SOURCES}
)

target_include_directories(StageSync PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(MSVC)
    target_compile_options(StageSync PRIVATE /utf-8 /W4)
endif()

target_compile_definitions(StageSync PRIVATE
    ${STAGESYNC_COMPILE_DEFS}
)

target_link_libraries(StageSync PRIVATE
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)

if(WIN32)
    target_link_libraries(StageSync PRIVATE
        bcrypt
        shell32
        user32
        advapi32
    )
endif()

juce_add_console_app(StageSyncTests
    PRODUCT_NAME "StageSyncTests"
)

target_sources(StageSyncTests PRIVATE
    ${STAGESYNC_CORE_SOURCES}
    tests/StageSyncTests.cpp
)

target_include_directories(StageSyncTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(MSVC)
    target_compile_options(StageSyncTests PRIVATE /utf-8 /W4)
endif()

target_compile_definitions(StageSyncTests PRIVATE
    ${STAGESYNC_COMPILE_DEFS}
)

target_link_libraries(StageSyncTests PRIVATE
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_recommended_config_flags
)

if(WIN32)
    target_link_libraries(StageSyncTests PRIVATE
        bcrypt
        shell32
        user32
        advapi32
    )
endif()
