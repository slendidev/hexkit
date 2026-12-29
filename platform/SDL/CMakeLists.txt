find_package(SDL3 REQUIRED CONFIG)

add_executable(hexkit main.cpp)
target_sources(hexkit PRIVATE
    FILE_SET CXX_MODULES FILES SDL.cppm
)
set_target_properties(hexkit PROPERTIES CXX_SCAN_FOR_MODULES ON)

target_link_libraries(hexkit PRIVATE
    core
    SDL3::SDL3
)
