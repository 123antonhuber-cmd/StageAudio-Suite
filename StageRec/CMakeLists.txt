cmake_minimum_required(VERSION 3.22)

project(StageRec VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayerPro/build/_deps/juce-src/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayerPro/build/_deps/juce-src" CACHE PATH "Offline JUCE source" FORCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayer/build/_deps/juce-src/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayer/build/_deps/juce-src" CACHE PATH "Offline JUCE source" FORCE)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayerPro/build/_deps/steinberg_asio_sdk-src/common/asio.h")
    set(FETCHCONTENT_SOURCE_DIR_STEINBERG_ASIO_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayerPro/build/_deps/steinberg_asio_sdk-src" CACHE PATH "Offline ASIO SDK source" FORCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayer/build/_deps/steinberg_asio_sdk-src/common/asio.h")
    set(FETCHCONTENT_SOURCE_DIR_STEINBERG_ASIO_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../StagePlayer/build/_deps/steinberg_asio_sdk-src" CACHE PATH "Offline ASIO SDK source" FORCE)
endif()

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

set(STAGEREC_CORE_SOURCES
    src/Core/RecTapSharedMemory.h
    src/Core/RecTypes.h
    src/Core/RecConfig.h
    src/Core/RecConfig.cpp
    src/Core/WingVscOscController.h
    src/Core/WingVscOscController.cpp
    src/Core/MultitrackRecorderEngine.h
    src/Core/MultitrackRecorderEngine.cpp
    src/Core/VirtualSoundcheckPlayer.h
    src/Core/VirtualSoundcheckPlayer.cpp
)

set(STAGEREC_UI_SOURCES
    src/UI/StageRecLookAndFeel.h
    src/UI/StageRecLookAndFeel.cpp
    src/UI/ProfileEditorDialog.h
    src/UI/ProfileEditorDialog.cpp
    src/UI/MainComponent.h
    src/UI/MainComponent.cpp
    src/Main.cpp
)

set(STAGEREC_COMPILE_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_FLAC=1
    JUCE_MODAL_LOOPS_PER_MITTED=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_APPLICATION_NAME_STRING="StageRec"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
)

if(WIN32)
    list(APPEND STAGEREC_COMPILE_DEFS
        JUCE_ASIO=1
        JUCE_WASAPI=1
        JUCE_DIRECTSOUND=1
        NOMINMAX=1
        WIN32_LEAN_AND_MEAN=1
    )
elseif(UNIX AND NOT APPLE)
    list(APPEND STAGEREC_COMPILE_DEFS
        JUCE_ALSA=1
        JUCE_JACK=1
    )
endif()

juce_add_gui_app(StageRec
    PRODUCT_NAME "StageRec"
    COMPANY_NAME "StageAudio"
    BUNDLE_ID "com.stageaudio.stagerec"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon_small.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "StageRec benÃ¶tigt Zugriff auf Audio-EingÃ¤nge fÃ¼r Mehrspur-Aufnahmen und Virtual Soundcheck."
)

target_sources(StageRec PRIVATE
    ${STAGEREC_CORE_SOURCES}
    ${STAGEREC_UI_SOURCES}
)

target_include_directories(StageRec PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(WIN32)
    target_include_directories(StageRec PRIVATE
        ${steinberg_asio_sdk_SOURCE_DIR}/common
    )
endif()

if(MSVC)
    target_compile_options(StageRec PRIVATE /utf-8 /W4)
endif()

target_compile_definitions(StageRec PRIVATE
    ${STAGEREC_COMPILE_DEFS}
)

target_link_libraries(StageRec PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)

if(UNIX AND NOT APPLE)
    target_link_libraries(StageRec PRIVATE rt)
endif()

juce_add_console_app(StageRecTests
    PRODUCT_NAME "StageRecTests"
)

target_sources(StageRecTests PRIVATE
    ${STAGEREC_CORE_SOURCES}
    tests/StageRecTests.cpp
)

target_include_directories(StageRecTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(WIN32)
    target_include_directories(StageRecTests PRIVATE
        ${steinberg_asio_sdk_SOURCE_DIR}/common
    )
endif()

if(MSVC)
    target_compile_options(StageRecTests PRIVATE /utf-8 /W4)
endif()

target_compile_definitions(StageRecTests PRIVATE
    ${STAGEREC_COMPILE_DEFS}
)

target_link_libraries(StageRecTests PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_recommended_config_flags
)

if(UNIX AND NOT APPLE)
    target_link_libraries(StageRecTests PRIVATE rt)
endif()
