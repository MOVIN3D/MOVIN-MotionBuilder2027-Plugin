cmake_minimum_required(VERSION 3.20)

project(movin_motionbuilder LANGUAGES CXX)

# MotionBuilder 2027 builds its SDK as C++20.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(/W4 /WX /utf-8)

# Wire format and maths only: no MotionBuilder SDK.
add_library(movin_core STATIC
    src/core/osc.cpp
    src/core/osc.h
    src/core/frame.cpp
    src/core/frame.h
    src/core/assembler.cpp
    src/core/assembler.h
    src/core/convert.h
    src/core/pose.h
    src/core/status.cpp
    src/core/status.h
)
target_include_directories(movin_core PUBLIC src)

set(MOBU_ROOT "C:/Program Files/Autodesk/MotionBuilder 2027" CACHE PATH "MotionBuilder 2027 install folder")

add_library(fbsdk SHARED IMPORTED)
set_target_properties(fbsdk PROPERTIES
    IMPORTED_LOCATION "${MOBU_ROOT}/bin/x64/fbsdk.dll"
    IMPORTED_IMPLIB "${MOBU_ROOT}/OpenRealitySDK/lib/x64/fbsdk.lib"
    INTERFACE_INCLUDE_DIRECTORIES "${MOBU_ROOT}/OpenRealitySDK/include"
)

add_library(movin_live SHARED
    src/plugin/plugin.cpp
    src/plugin/device.cpp
    src/plugin/device.h
    src/plugin/layout.cpp
    src/plugin/layout.h
)
target_link_libraries(movin_live PRIVATE movin_core fbsdk)
# The SDK puts its symbols in a namespace named after this.
target_compile_definitions(movin_live PRIVATE PRODUCT_VERSION=2027)
set_target_properties(movin_live PROPERTIES OUTPUT_NAME "movin_live_2027")

# The tests are not part of the published repository.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    enable_testing()
    add_subdirectory(tests)
endif()
