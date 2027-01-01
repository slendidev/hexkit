if(NOT ANDROID)
    message(FATAL_ERROR "Android platform requires the Android NDK toolchain")
endif()
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${SDL3_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/SDL3" SYSTEM)
add_library(main SHARED ../SDL/main.cpp)
target_sources(main PRIVATE FILE_SET CXX_MODULES
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/../SDL"
    FILES ../SDL/SDL.cppm
)
set_target_properties(main PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_link_libraries(main PRIVATE core SDL3::SDL3)
