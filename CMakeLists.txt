cmake_minimum_required(VERSION 3.25)
option(TICKFORGE_TESTS_ONLY "Build standalone tests without Geode or the game" OFF)
if(CMAKE_HOST_APPLE AND NOT TICKFORGE_TESTS_ONLY AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS targets" FORCE)
endif()
project(TickForge VERSION 2.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
add_library(tickforge_zstd STATIC third_party/zstd/zstddeclib.c)
set_target_properties(tickforge_zstd PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
set(TICKFORGE_SOURCES
    core/Macro.cpp
    core/formats/Eclipse.cpp
    core/formats/Echo.cpp
    core/formats/EchoStart.cpp
    core/formats/EchoJSON.cpp
    core/formats/Silicate.cpp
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

if(ANDROID AND NOT CMAKE_ANDROID_ARCH_ABI MATCHES "^(armeabi-v7a|arm64-v8a)$")
    message(FATAL_ERROR "Geode for Android requires armeabi-v7a or arm64-v8a.")
endif()
if(NOT ANDROID AND NOT APPLE AND NOT (WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8))
    message(FATAL_ERROR "TickForge targets Android ARM, macOS and 64-bit Windows. Use -DTICKFORGE_TESTS_ONLY=ON to run standalone tests.")
endif()
if(NOT EXISTS "$ENV{GEODE_SDK}/CMakeLists.txt")
    message(FATAL_ERROR "Set GEODE_SDK to the Geode 6.1 SDK root.")
endif()
if(ANDROID)
    set(_eclipse_root "${CMAKE_CURRENT_SOURCE_DIR}/deps")
elseif(WIN32)
    set(_eclipse_root "C:/Program Files (x86)/Steam/steamapps/common/Geometry Dash/geode/unzipped")
else()
    set(_eclipse_root "$ENV{HOME}/Library/Application Support/Steam/steamapps/common/Geometry Dash/Geometry Dash.app/Contents/geode/unzipped")
endif()
set(ECLIPSE_HEADERS "${_eclipse_root}" CACHE PATH "Parent of eclipse.eclipse-menu/config.hpp")
if(NOT EXISTS "${ECLIPSE_HEADERS}/eclipse.eclipse-menu/config.hpp")
    message(FATAL_ERROR "Set ECLIPSE_HEADERS to the directory containing eclipse.eclipse-menu/config.hpp.")
endif()

add_library(TickForge SHARED main.cpp native/Editor.cpp native/Controls.cpp native/Picker.cpp ${TICKFORGE_SOURCES})
target_link_libraries(TickForge tickforge_zstd)
target_include_directories(TickForge PRIVATE core native src)
target_include_directories(TickForge SYSTEM PRIVATE "${ECLIPSE_HEADERS}")
if(WIN32)
    target_compile_definitions(TickForge PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(TickForge PRIVATE /utf-8 /bigobj)
    endif()
elseif(ANDROID)
    target_link_options(TickForge PRIVATE "-Wl,-z,max-page-size=16384" "-Wl,--no-undefined")
elseif(APPLE)
    set_target_properties(TickForge PROPERTIES
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "@executable_path/../Frameworks"
    )
endif()
add_subdirectory("$ENV{GEODE_SDK}" "${CMAKE_CURRENT_BINARY_DIR}/geode")
setup_geode_mod(TickForge DONT_INSTALL)
if(APPLE)
    add_custom_command(TARGET TickForge POST_BUILD
        COMMAND /usr/bin/codesign --force --sign - --identifier tickforge.tickforge "$<TARGET_FILE:TickForge>"
        COMMAND /usr/bin/codesign --verify --all-architectures --strict "$<TARGET_FILE:TickForge>"
        VERBATIM)
endif()
