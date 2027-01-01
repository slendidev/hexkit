add_library(core STATIC ../third_party/dr_libs/dr_wav.c ../third_party/TinySoundFont/tsf.c)
target_include_directories(core SYSTEM PRIVATE ../third_party/TinySoundFont)

target_sources(core PUBLIC
    FILE_SET CXX_MODULES FILES
        HexKit.cppm
        Backend.cppm
        Config.cppm
        ui/Font.cppm
        ui/Renderer.cppm
        audio/Sample.cppm
        audio/AudioProcessing.cppm
        audio/PlaybackVoice.cppm
        audio/AudioEngine.cppm
        ui/FilePicker.cppm
        ui/TextKeyboard.cppm
        ui/PresetPicker.cppm
        audio/InstrumentTypes.cppm
        audio/InstrumentFormatting.cppm
        audio/WaveSynth.cppm
        audio/PrismSynth.cppm
        audio/PrismSynthVoice.cppm
        audio/MatrixFM.cppm
        audio/Sampler.cppm
        audio/SF2Synth.cppm
        audio/InstrumentVoices.cppm
        audio/WaveSynthVoice.cppm
        audio/MatrixFMVoice.cppm
        audio/SamplerVoice.cppm
        audio/SF2SynthVoice.cppm
        audio/Instruments.cppm
        audio/DX7.cppm
        project/AppData.cppm
        project/Project.cppm
        InputManager.cppm
        screens/Screen.cppm
        screens/ScreenNavigation.cppm
        screens/ScreenManager.cppm
        ui/Grid.cppm
        screens/InstrumentScreens.cppm
        screens/ProjectScreens.cppm
        screens/TrackerScreens.cppm
        Application.cppm
)

target_link_libraries(core PUBLIC CommonLib cista smath_modules PRIVATE prism_synth_dsp)
set_target_properties(core PROPERTIES CXX_SCAN_FOR_MODULES ON)
