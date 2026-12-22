cmake_minimum_required(VERSION 3.19)
project(ThermoPress LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Network SerialBus)
qt_standard_project_setup()

add_subdirectory(src)

# 保留原启动目标，便于沿用 Qt Creator 的运行配置。
qt_add_executable(demo WIN32 MACOSX_BUNDLE src/main.cpp)
target_link_libraries(demo PRIVATE thermopress_ui)

option(BUILD_TESTING "Build the local test suite" OFF)
option(DEMO_SOAK_TEST "Include the 30-minute acquisition test" OFF)
# 兼容旧工程的 -DDEMO_BUILD_TESTS=ON。
if(BUILD_TESTING OR DEMO_BUILD_TESTS OR DEMO_SOAK_TEST)
    enable_testing()
    add_subdirectory(tests)
endif()

include(cmake/Packaging.cmake)
