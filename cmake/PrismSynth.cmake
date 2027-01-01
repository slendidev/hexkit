set(_plaits_root "${PROJECT_SOURCE_DIR}/third_party/eurorack")
if(NOT EXISTS "${_plaits_root}/plaits/dsp/voice.cc" OR
   NOT EXISTS "${_plaits_root}/stmlib/stmlib.h")
    message(FATAL_ERROR "PrismSynth dependencies missing. Run git submodule update --init --recursive third_party/eurorack")
endif()

# Only DSP and generated resources are needed
file(GLOB_RECURSE _prism_synth_dsp CONFIGURE_DEPENDS
    "${_plaits_root}/plaits/dsp/*.cc")

file(GLOB _plaits_stmlib CONFIGURE_DEPENDS
    "${_plaits_root}/stmlib/dsp/*.cc"
    "${_plaits_root}/stmlib/utils/*.cc")

add_library(prism_synth_dsp STATIC
    "${PROJECT_SOURCE_DIR}/core/audio/prism/PrismSynthDSP.cpp"
    ${_prism_synth_dsp}
    ${_plaits_stmlib}
    "${_plaits_root}/plaits/resources.cc")

# Silence warnings in upstream translation units.
set_source_files_properties(
    ${_prism_synth_dsp}
    ${_plaits_stmlib}
    "${_plaits_root}/plaits/resources.cc"
    PROPERTIES COMPILE_OPTIONS
    "$<$<COMPILE_LANG_AND_ID:CXX,Clang,AppleClang,GNU>:-w>;$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/w>")

# Upstream TEST user_data.h uses printf without including stdio.h.
# Force the declaration in voice.cc without modifying the submodule.
set_property(SOURCE "${_plaits_root}/plaits/dsp/voice.cc" APPEND PROPERTY COMPILE_OPTIONS
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/FIstdio.h>"
    "$<$<NOT:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>>:-include;stdio.h>")

target_include_directories(prism_synth_dsp SYSTEM PRIVATE "${_plaits_root}")
target_compile_definitions(prism_synth_dsp PRIVATE TEST)
set_target_properties(prism_synth_dsp PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_SCAN_FOR_MODULES OFF
    POSITION_INDEPENDENT_CODE ON)
    
unset(_plaits_root)
unset(_prism_synth_dsp)
unset(_plaits_stmlib)
