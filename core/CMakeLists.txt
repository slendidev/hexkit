add_library(core STATIC)

target_sources(core PUBLIC
    FILE_SET CXX_MODULES FILES
        HexKit.cppm
        Backend.cppm
        Config.cppm
        Font.cppm
        Renderer.cppm
        AppData.cppm
        InputManager.cppm
        Screen.cppm
        ScreenManager.cppm
        TrackerScreens.cppm
        Application.cppm
)

target_link_libraries(core PUBLIC CommonLib cista smath_modules)
set_target_properties(core PROPERTIES CXX_SCAN_FOR_MODULES ON)
