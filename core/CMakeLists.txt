add_library(core STATIC src/Application.cpp)

target_sources(core PUBLIC
    FILE_SET CXX_MODULES FILES
        src/HexKit.cppm
        src/Application.cppm
        src/Backend.cppm
        src/Config.cppm
        src/Font.cppm
)

target_link_libraries(core PUBLIC CommonLib cista)
set_target_properties(core PROPERTIES CXX_SCAN_FOR_MODULES ON)
