cmake_minimum_required(VERSION 3.20...4.1)

project(ShotCallerWow LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# The project has no modules; scanning adds build steps and breaks clang-tidy.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

option(SHOTCALLER_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(SHOTCALLER_ENABLE_SANITIZERS
       "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

# CMake's own default is an unoptimized build.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    if(SHOTCALLER_ENABLE_SANITIZERS)
        set(CMAKE_BUILD_TYPE Debug)
    else()
        set(CMAKE_BUILD_TYPE Release)
    endif()
endif()

# Diagnostics shared by every compiled target in the project.
add_library(shotcaller_warnings INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(shotcaller_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wconversion
        -Wsign-conversion
    )
    if(SHOTCALLER_WARNINGS_AS_ERRORS)
        target_compile_options(shotcaller_warnings INTERFACE -Werror)
    endif()
    if(SHOTCALLER_ENABLE_SANITIZERS)
        target_compile_options(shotcaller_warnings INTERFACE
            -fsanitize=address,undefined
            # Without this, UBSan reports a problem but the test still passes.
            -fno-sanitize-recover=all
            -fno-omit-frame-pointer
        )
        target_link_options(shotcaller_warnings INTERFACE -fsanitize=address,undefined)
    endif()
endif()

# Testable core: no file, socket, or thread I/O.
add_library(ShotCallerLib STATIC src/parser.cpp src/engine.cpp src/protocol.cpp)
target_include_directories(ShotCallerLib PUBLIC include)
target_link_libraries(ShotCallerLib PRIVATE shotcaller_warnings)

# File and socket I/O shared by the executable and the tests.
add_library(ShotCallerIo STATIC src/line_reader.cpp src/line_writer.cpp src/socket_sender.cpp)
target_link_libraries(ShotCallerIo PUBLIC ShotCallerLib PRIVATE shotcaller_warnings)

add_executable(ShotCallerWow src/main.cpp)
target_link_libraries(ShotCallerWow PRIVATE ShotCallerIo shotcaller_warnings)

include(FetchContent)
set(BUILD_GMOCK OFF)
set(INSTALL_GTEST OFF)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
    URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
)
FetchContent_MakeAvailable(googletest)

enable_testing()

add_executable(ShotCallerTests
    tests/test_constants.cpp
    tests/test_parser.cpp
    tests/test_engine.cpp
    tests/test_integration.cpp
    tests/test_protocol.cpp
    tests/test_lifecycle.cpp
)
target_link_libraries(ShotCallerTests PRIVATE ShotCallerIo GTest::gtest_main shotcaller_warnings)

add_executable(ShotCallerBenchmark EXCLUDE_FROM_ALL tests/benchmark.cpp)
target_link_libraries(ShotCallerBenchmark PRIVATE ShotCallerLib shotcaller_warnings)

include(GoogleTest)
gtest_discover_tests(ShotCallerTests)
