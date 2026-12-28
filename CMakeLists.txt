cmake_minimum_required(VERSION 3.25)
option(TICKFORGE_TESTS_ONLY "Build standalone tests without Geode or the game" OFF)
if(CMAKE_HOST_APPLE AND NOT TICKFORGE_TESTS_ONLY AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS targets" FORCE)
endif()
project(TickForge VERSION 1.9.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(TICKFORGE_SOURCES
    src/Playback.cpp
    src/Timing.cpp
    src/Placement.cpp
    src/Repair.cpp
    src/Trim.cpp
    native/Eclipse.cpp
)
if(TICKFORGE_TESTS_ONLY)
    enable_testing()
    add_subdirectory(tests)
    return()
endif()

if(NOT APPLE)
    message(FATAL_ERROR "TickForge targets macOS. Use -DTICKFORGE_TESTS_ONLY=ON to run standalone tests.")
endif()
if(NOT EXISTS "$ENV{GEODE_SDK}/CMakeLists.txt")
    message(FATAL_ERROR "Set GEODE_SDK to the Geode 6.1 SDK root.")
endif()
set(ECLIPSE_HEADERS "$ENV{HOME}/Library/Application Support/Steam/steamapps/common/Geometry Dash/Geometry Dash.app/Contents/geode/unzipped" CACHE PATH "Parent of eclipse.eclipse-menu/config.hpp")
if(NOT EXISTS "${ECLIPSE_HEADERS}/eclipse.eclipse-menu/config.hpp")
    message(FATAL_ERROR "Set ECLIPSE_HEADERS to the directory containing eclipse.eclipse-menu/config.hpp.")
endif()

add_library(TickForge SHARED main.cpp native/Editor.cpp native/Controls.cpp native/Picker.cpp ${TICKFORGE_SOURCES})
target_include_directories(TickForge PRIVATE core native src)
target_include_directories(TickForge SYSTEM PRIVATE "${ECLIPSE_HEADERS}")
set_target_properties(TickForge PROPERTIES
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "@executable_path/../Frameworks"
)
add_subdirectory("$ENV{GEODE_SDK}" "${CMAKE_CURRENT_BINARY_DIR}/geode")
setup_geode_mod(TickForge DONT_INSTALL)
add_custom_command(TARGET TickForge POST_BUILD
    COMMAND /usr/bin/codesign --force --sign - --identifier tickforge.tickforge "$<TARGET_FILE:TickForge>"
    COMMAND /usr/bin/codesign --verify --all-architectures --strict "$<TARGET_FILE:TickForge>"
    VERBATIM)
