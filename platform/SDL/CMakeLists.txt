find_package(SDL3 REQUIRED CONFIG)

add_executable(hexkit main.cpp)
if(WIN32)
    enable_language(RC)
    configure_file(hexkit.rc.in hexkit.rc @ONLY)
    target_sources(hexkit PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/hexkit.rc)
    set_target_properties(hexkit PROPERTIES WIN32_EXECUTABLE ON)
endif()
target_sources(hexkit PRIVATE
    FILE_SET CXX_MODULES FILES SDL.cppm
)
set_target_properties(hexkit PROPERTIES CXX_SCAN_FOR_MODULES ON)

target_link_libraries(hexkit PRIVATE
    core
    SDL3::SDL3
)
