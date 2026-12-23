cmake_minimum_required(VERSION 4.5.0)

project(hexkit LANGUAGES CXX C ASM)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PLATFORM "SDL" CACHE STRING "Select a platform")

set(_platforms SDL Headless)
set_property(CACHE PLATFORM PROPERTY STRINGS ${_platforms})

if(NOT PLATFORM IN_LIST _platforms)
    message(FATAL_ERROR
        "Invalid PLATFORM='${PLATFORM}'. Allowed: ${_platforms}")
endif()

add_subdirectory(third_party/cista)

add_subdirectory(core)
add_subdirectory(platform/${PLATFORM})

