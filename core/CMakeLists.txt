file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

add_library(core STATIC ${SOURCES})

target_include_directories(core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(core PUBLIC CommonLib cista)
set_target_properties(core PROPERTIES CXX_SCAN_FOR_MODULES ON)
