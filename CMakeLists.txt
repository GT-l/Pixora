# =============================================================================
# Pixora — 跨平台专业照片管理软件 (macOS + Windows)
# 技术栈：C++17 / Qt 6.9 / Qt Quick + QML / CMake / SQLite
# =============================================================================
cmake_minimum_required(VERSION 3.21)

project(Pixora
    VERSION 1.5.0
    DESCRIPTION "Pixora — Adobe Bridge 风格跨平台照片审阅与管理工具"
    LANGUAGES CXX)

# Windows：启用资源编译器（exe 图标 / 版本信息）
if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS
    Core Gui Qml Quick Sql Concurrent Network Test)
find_package(Qt6 QUIET COMPONENTS QuickControls2 Svg)
if(Qt6QuickControls2_FOUND)
    set(PIXORA_HAVE_QUICKCONTROLS2 TRUE)
else()
    set(PIXORA_HAVE_QUICKCONTROLS2 FALSE)
endif()
if(Qt6Svg_FOUND)
    set(PIXORA_HAVE_SVG TRUE)
else()
    set(PIXORA_HAVE_SVG FALSE)
endif()

message(STATUS "Pixora ${PROJECT_VERSION} | Qt ${Qt6_VERSION} | QuickControls2=${PIXORA_HAVE_QUICKCONTROLS2}")

option(PIXORA_BUILD_TESTS "Build Pixora unit tests" ON)

add_subdirectory(src)

if(PIXORA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
