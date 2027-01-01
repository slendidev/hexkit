cmake_minimum_required(VERSION 4.5.0)

project(hexkit LANGUAGES CXX C ASM)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(
    "$<$<COMPILE_LANG_AND_ID:C,Clang,AppleClang,GNU>:-Wall;-Wextra;-Wpedantic>"
    "$<$<COMPILE_LANG_AND_ID:CXX,Clang,AppleClang,GNU>:-Wall;-Wextra;-Wpedantic>"
    $<$<COMPILE_LANG_AND_ID:C,MSVC>:/W4>
    $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/W4>
    $<$<COMPILE_LANG_AND_ID:CXX,Clang,AppleClang>:-Wno-unused-command-line-argument>
)

set(PLATFORM "SDL" CACHE STRING "Select a platform")

set(_platforms SDL Android)

if(PLATFORM STREQUAL "Android")
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()
set_property(CACHE PLATFORM PROPERTY STRINGS ${_platforms})

if(NOT PLATFORM IN_LIST _platforms)
    message(FATAL_ERROR
        "Invalid PLATFORM='${PLATFORM}'. Allowed: ${_platforms}")
endif()

add_subdirectory(third_party/cista SYSTEM)
set(SMATH_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMATH_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SMATH_BUILD_MODULES ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/smath SYSTEM)
add_subdirectory(third_party/CommonLib SYSTEM)
set_target_properties(CommonLib PROPERTIES CXX_STANDARD ${CMAKE_CXX_STANDARD} CXX_EXTENSIONS ON)

include(cmake/PrismSynth.cmake)

add_subdirectory(core)
add_subdirectory(platform/${PLATFORM})
