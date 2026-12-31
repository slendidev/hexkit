add_library(core STATIC)

target_sources(core PUBLIC
    FILE_SET CXX_MODULES FILES
        HexKit.cppm
        Backend.cppm
        Config.cppm
        ui/Font.cppm
        ui/Renderer.cppm
        project/AppData.cppm
        InputManager.cppm
        screens/Screen.cppm
        screens/ScreenManager.cppm
        screens/TrackerScreens.cppm
        Application.cppm
)

target_link_libraries(core PUBLIC CommonLib cista smath_modules)
set_target_properties(core PROPERTIES CXX_SCAN_FOR_MODULES ON)
