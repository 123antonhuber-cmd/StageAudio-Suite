cmake_minimum_required(VERSION 3.22)

if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
endif()
if(MSVC OR WIN32)
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
endif()

project(StageLight VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(STAGELIGHT_COMPILE_DEFS
    STAGELIGHT_VERSION="${PROJECT_VERSION}"
)

if(WIN32)
    list(APPEND STAGELIGHT_COMPILE_DEFS
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )
endif()

set(STAGELIGHT_CORE_SOURCES
    src/Dmx/PatchModel.cpp
    src/Dmx/Fx5HidDriver.cpp
    src/Dmx/DmxEngine.cpp
    src/Engine/BeatClock.cpp
    src/Engine/LayerController.cpp
    src/Engine/SceneEngine.cpp
    src/Engine/DmxControl3Importer.cpp
    src/Midi/MidiInputManager.cpp
    src/Util/BackupManager.cpp
    src/Web/HttpWsServer.cpp
)

if(WIN32)
    add_executable(StageLight WIN32
        src/main.cpp
        src/Win/TrayApp.cpp
        resources/StageLight.rc
        ${STAGELIGHT_CORE_SOURCES}
    )
else()
    add_executable(StageLight
        src/main.cpp
        ${STAGELIGHT_CORE_SOURCES}
    )
endif()

target_include_directories(StageLight PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(StageLight PRIVATE ${STAGELIGHT_COMPILE_DEFS})

if(MSVC)
    target_compile_options(StageLight PRIVATE /W4 /utf-8 /permissive-)
    target_link_options(StageLight PRIVATE /ENTRY:mainCRTStartup)
elseif(UNIX AND NOT APPLE)
    target_compile_options(StageLight PRIVATE -Wall -Wextra)
endif()

if(WIN32)
    target_link_libraries(StageLight PRIVATE
        hid
        setupapi
        ws2_32
        winmm
        shell32
        user32
        gdi32
        advapi32
    )
elseif(UNIX AND NOT APPLE)
    find_package(Threads REQUIRED)
    find_package(ALSA REQUIRED)
    target_link_libraries(StageLight PRIVATE
        Threads::Threads
        ALSA::ALSA
    )
endif()

add_executable(StageLightTests
    tests/test_main.cpp
    ${STAGELIGHT_CORE_SOURCES}
)

target_include_directories(StageLightTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(StageLightTests PRIVATE ${STAGELIGHT_COMPILE_DEFS})

if(MSVC)
    target_compile_options(StageLightTests PRIVATE /W4 /utf-8 /permissive-)
elseif(UNIX AND NOT APPLE)
    target_compile_options(StageLightTests PRIVATE -Wall -Wextra)
endif()

if(WIN32)
    target_link_libraries(StageLightTests PRIVATE
        hid
        setupapi
        ws2_32
        winmm
    )
elseif(UNIX AND NOT APPLE)
    target_link_libraries(StageLightTests PRIVATE
        Threads::Threads
        ALSA::ALSA
    )
endif()

enable_testing()
add_test(NAME StageLightUnitTests COMMAND StageLightTests)
