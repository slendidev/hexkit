find_package(SDL3 REQUIRED CONFIG)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

add_executable(hexkit ${SOURCES})

target_link_libraries(hexkit PRIVATE
    core
    SDL3::SDL3
)
