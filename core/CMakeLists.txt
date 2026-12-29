add_library(core STATIC)

target_sources(core PUBLIC
    FILE_SET CXX_MODULES FILES
        HexKit.cppm
        Config.cppm
        Font.cppm
        Application.cppm
        Backend.cppm
)

target_link_libraries(core PUBLIC CommonLib cista)
set_target_properties(core PROPERTIES CXX_SCAN_FOR_MODULES ON)
