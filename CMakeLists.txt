cmake_minimum_required(VERSION 3.22)
project(OpenworkSuite VERSION 0.1.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(OPENWORK_COPY_AFTER_BUILD "Copy each plugin into the user plugin folders after building" OFF)

# Libraries

set(OPENWORK_LIBS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libs" CACHE PATH "Folder holding JUCE and clap-juce-extensions")
if(NOT EXISTS "${OPENWORK_LIBS_DIR}/JUCE/CMakeLists.txt")
  message(FATAL_ERROR "JUCE is missing. Run: git submodule update --init --recursive")
endif()
set(OPENWORK_MANIFEST TRUE)
if(CMAKE_CROSSCOMPILING)
  set(OPENWORK_MANIFEST FALSE)
endif()
add_subdirectory("${OPENWORK_LIBS_DIR}/JUCE" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
add_subdirectory("${OPENWORK_LIBS_DIR}/clap-juce-extensions" "${CMAKE_BINARY_DIR}/clap-juce-extensions" EXCLUDE_FROM_ALL)
juce_add_binary_data(OpenworkFonts SOURCES shared/fonts/Figtree-Light.ttf shared/fonts/Figtree-Medium.ttf shared/fonts/Figtree-SemiBold.ttf)
set_target_properties(OpenworkFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

# EQ

add_library(openwork_eq_dsp STATIC eq/dsp/Bands.cpp eq/dsp/Engine.cpp eq/dsp/Spectral.cpp eq/dsp/Linear.cpp eq/dsp/Natural.cpp)
target_include_directories(openwork_eq_dsp PUBLIC shared/dsp eq/dsp)
set_target_properties(openwork_eq_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(openwork_eq_dsp PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-O3 -Wall -Wextra>)
juce_add_plugin(OpenworkEQ
  PRODUCT_NAME "Openwork EQ"
  COMPANY_NAME "chmaha"
  BUNDLE_ID com.github.chmaha.openwork.eq
  PLUGIN_MANUFACTURER_CODE Chmh
  PLUGIN_CODE OwEq
  FORMATS VST3
  VST3_CATEGORIES Fx EQ
  VST3_AUTO_MANIFEST ${OPENWORK_MANIFEST}
  COPY_PLUGIN_AFTER_BUILD ${OPENWORK_COPY_AFTER_BUILD})
target_sources(OpenworkEQ PRIVATE eq/plugin/Processor.cpp eq/plugin/Presets.cpp shared/interface/Skin.cpp shared/interface/Title.cpp shared/interface/Stage.cpp eq/plugin/Graph.cpp eq/plugin/Editor.cpp)
target_include_directories(OpenworkEQ PUBLIC shared/interface eq/plugin)
target_compile_definitions(OpenworkEQ PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(OpenworkEQ PRIVATE OpenworkFonts juce::juce_audio_processors juce::juce_dsp juce::juce_opengl PUBLIC openwork_eq_dsp juce::juce_recommended_config_flags)
clap_juce_extensions_plugin(TARGET OpenworkEQ CLAP_ID com.github.chmaha.openwork.eq CLAP_FEATURES audio-effect equalizer stereo)

# Limiter

add_library(openwork_limiter_dsp STATIC limiter/dsp/Limiter.cpp)
target_include_directories(openwork_limiter_dsp PUBLIC shared/dsp limiter/dsp)
set_target_properties(openwork_limiter_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(openwork_limiter_dsp PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-O3 -Wall -Wextra>)
juce_add_plugin(OpenworkLimiter
  PRODUCT_NAME "Openwork Limiter"
  COMPANY_NAME "chmaha"
  BUNDLE_ID com.github.chmaha.openwork.limiter
  PLUGIN_MANUFACTURER_CODE Chmh
  PLUGIN_CODE OwLm
  FORMATS VST3
  VST3_CATEGORIES Fx Dynamics Mastering
  VST3_AUTO_MANIFEST ${OPENWORK_MANIFEST}
  COPY_PLUGIN_AFTER_BUILD ${OPENWORK_COPY_AFTER_BUILD})
target_sources(OpenworkLimiter PRIVATE limiter/plugin/Processor.cpp limiter/plugin/Editor.cpp shared/interface/Library.cpp shared/interface/Skin.cpp shared/interface/Title.cpp shared/interface/Stage.cpp)
target_include_directories(OpenworkLimiter PUBLIC shared/interface limiter/plugin)
target_compile_definitions(OpenworkLimiter PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(OpenworkLimiter PRIVATE OpenworkFonts juce::juce_audio_processors juce::juce_opengl PUBLIC openwork_limiter_dsp juce::juce_recommended_config_flags)
clap_juce_extensions_plugin(TARGET OpenworkLimiter CLAP_ID com.github.chmaha.openwork.limiter CLAP_FEATURES audio-effect limiter mastering stereo)

# Compressor

add_library(openwork_compressor_dsp STATIC compressor/dsp/Compressor.cpp)
target_include_directories(openwork_compressor_dsp PUBLIC shared/dsp compressor/dsp)
set_target_properties(openwork_compressor_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(openwork_compressor_dsp PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-O3 -Wall -Wextra>)
juce_add_plugin(OpenworkCompressor
  PRODUCT_NAME "Openwork Compressor"
  COMPANY_NAME "chmaha"
  BUNDLE_ID com.github.chmaha.openwork.compressor
  PLUGIN_MANUFACTURER_CODE Chmh
  PLUGIN_CODE OwCm
  FORMATS VST3
  VST3_CATEGORIES Fx Dynamics
  NEEDS_MIDI_INPUT TRUE
  VST3_AUTO_MANIFEST ${OPENWORK_MANIFEST}
  COPY_PLUGIN_AFTER_BUILD ${OPENWORK_COPY_AFTER_BUILD})
target_sources(OpenworkCompressor PRIVATE compressor/plugin/Processor.cpp compressor/plugin/Editor.cpp shared/interface/Library.cpp shared/interface/Skin.cpp shared/interface/Title.cpp shared/interface/Stage.cpp)
target_include_directories(OpenworkCompressor PUBLIC shared/interface compressor/plugin)
target_compile_definitions(OpenworkCompressor PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(OpenworkCompressor PRIVATE OpenworkFonts juce::juce_audio_processors juce::juce_opengl PUBLIC openwork_compressor_dsp juce::juce_recommended_config_flags)
clap_juce_extensions_plugin(TARGET OpenworkCompressor CLAP_ID com.github.chmaha.openwork.compressor CLAP_FEATURES audio-effect compressor stereo)

# Plugins on the shared frame

function(openwork_plugin folder target product code feature)
  cmake_parse_arguments(ARG "MIDI" "VST3" "DSP" ${ARGN})
  add_library(openwork_${folder}_dsp STATIC ${ARG_DSP})
  target_include_directories(openwork_${folder}_dsp PUBLIC shared/dsp ${folder}/dsp)
  set_target_properties(openwork_${folder}_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_compile_options(openwork_${folder}_dsp PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-O3 -Wall -Wextra>)
  juce_add_plugin(${target}
    PRODUCT_NAME "${product}"
    COMPANY_NAME "chmaha"
    BUNDLE_ID com.github.chmaha.openwork.${folder}
    PLUGIN_MANUFACTURER_CODE Chmh
    PLUGIN_CODE ${code}
    FORMATS VST3
    VST3_CATEGORIES Fx ${ARG_VST3}
    NEEDS_MIDI_INPUT ${ARG_MIDI}
    VST3_AUTO_MANIFEST ${OPENWORK_MANIFEST}
    COPY_PLUGIN_AFTER_BUILD ${OPENWORK_COPY_AFTER_BUILD})
  target_sources(${target} PRIVATE ${folder}/plugin/Processor.cpp ${folder}/plugin/Editor.cpp shared/plugin/Base.cpp shared/plugin/Frame.cpp shared/interface/Library.cpp shared/interface/Skin.cpp shared/interface/Title.cpp shared/interface/Stage.cpp)
  target_include_directories(${target} PUBLIC shared/interface shared/plugin ${folder}/plugin)
  target_compile_definitions(${target} PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(${target} PRIVATE OpenworkFonts juce::juce_audio_processors juce::juce_opengl PUBLIC openwork_${folder}_dsp juce::juce_recommended_config_flags)
  clap_juce_extensions_plugin(TARGET ${target} CLAP_ID com.github.chmaha.openwork.${folder} CLAP_FEATURES audio-effect ${feature} stereo)
  add_executable(${folder}_engine ${folder}/tests/engine.cpp)
  target_link_libraries(${folder}_engine PRIVATE openwork_${folder}_dsp)
  add_test(NAME ${folder}_engine COMMAND ${folder}_engine)
  set_tests_properties(${folder}_engine PROPERTIES RUN_SERIAL ON)
  juce_add_console_app(${folder}_plugin PRODUCT_NAME "${folder}_plugin")
  target_sources(${folder}_plugin PRIVATE ${folder}/tests/plugin.cpp)
  target_link_libraries(${folder}_plugin PRIVATE ${target} juce::juce_audio_processors juce::juce_opengl)
  target_include_directories(${folder}_plugin PRIVATE $<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES> shared/tests)
  target_compile_definitions(${folder}_plugin PRIVATE $<FILTER:$<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>,EXCLUDE,^JUCE_STANDALONE_APPLICATION>)
  add_test(NAME ${folder}_plugin COMMAND ${folder}_plugin)
endfunction()

enable_testing()
openwork_plugin(deesser OpenworkDeEsser "Openwork De-Esser" OwDs "de-esser" VST3 Dynamics DSP deesser/dsp/DeEsser.cpp)
openwork_plugin(gate OpenworkGate "Openwork Gate" OwGt "gate" VST3 Dynamics DSP gate/dsp/Gate.cpp)
openwork_plugin(multiband OpenworkMultiband "Openwork Multiband" OwMb "compressor" VST3 Dynamics DSP multiband/dsp/Shape.cpp multiband/dsp/Slices.cpp multiband/dsp/Multiband.cpp)
openwork_plugin(reverb OpenworkReverb "Openwork Reverb" OwRv "reverb" VST3 Reverb DSP reverb/dsp/Absorb.cpp reverb/dsp/Decay.cpp reverb/dsp/Tank.cpp reverb/dsp/Drift.cpp reverb/dsp/Sheet.cpp reverb/dsp/Early.cpp reverb/dsp/Reverb.cpp)
target_link_libraries(openwork_reverb_dsp PUBLIC openwork_eq_dsp)

# Tests

target_sources(OpenworkMultiband PRIVATE multiband/plugin/Graph.cpp)
foreach(name curves engine spectrum)
  add_executable(eq_${name} eq/tests/${name}.cpp)
  target_link_libraries(eq_${name} PRIVATE openwork_eq_dsp)
  add_test(NAME eq_${name} COMMAND eq_${name})
endforeach()
juce_add_console_app(eq_plugin PRODUCT_NAME "eq_plugin")
target_sources(eq_plugin PRIVATE eq/tests/plugin.cpp)
target_link_libraries(eq_plugin PRIVATE OpenworkEQ juce::juce_audio_processors juce::juce_dsp juce::juce_opengl)
target_include_directories(eq_plugin PRIVATE eq/plugin $<TARGET_PROPERTY:OpenworkEQ,INCLUDE_DIRECTORIES>)
target_compile_definitions(eq_plugin PRIVATE $<FILTER:$<TARGET_PROPERTY:OpenworkEQ,COMPILE_DEFINITIONS>,EXCLUDE,^JUCE_STANDALONE_APPLICATION>)
add_test(NAME eq_plugin COMMAND eq_plugin)
add_executable(limiter_engine limiter/tests/engine.cpp)
target_link_libraries(limiter_engine PRIVATE openwork_limiter_dsp)
add_test(NAME limiter_engine COMMAND limiter_engine)
juce_add_console_app(limiter_plugin PRODUCT_NAME "limiter_plugin")
target_sources(limiter_plugin PRIVATE limiter/tests/plugin.cpp)
target_link_libraries(limiter_plugin PRIVATE OpenworkLimiter juce::juce_audio_processors juce::juce_opengl)
target_include_directories(limiter_plugin PRIVATE $<TARGET_PROPERTY:OpenworkLimiter,INCLUDE_DIRECTORIES>)
target_compile_definitions(limiter_plugin PRIVATE $<FILTER:$<TARGET_PROPERTY:OpenworkLimiter,COMPILE_DEFINITIONS>,EXCLUDE,^JUCE_STANDALONE_APPLICATION>)
add_test(NAME limiter_plugin COMMAND limiter_plugin)
add_executable(compressor_engine compressor/tests/engine.cpp)
target_link_libraries(compressor_engine PRIVATE openwork_compressor_dsp)
add_test(NAME compressor_engine COMMAND compressor_engine)
juce_add_console_app(compressor_plugin PRODUCT_NAME "compressor_plugin")
target_sources(compressor_plugin PRIVATE compressor/tests/plugin.cpp)
target_link_libraries(compressor_plugin PRIVATE OpenworkCompressor juce::juce_audio_processors juce::juce_opengl)
target_include_directories(compressor_plugin PRIVATE $<TARGET_PROPERTY:OpenworkCompressor,INCLUDE_DIRECTORIES>)
target_compile_definitions(compressor_plugin PRIVATE $<FILTER:$<TARGET_PROPERTY:OpenworkCompressor,COMPILE_DEFINITIONS>,EXCLUDE,^JUCE_STANDALONE_APPLICATION>)
add_test(NAME compressor_plugin COMMAND compressor_plugin)
set_tests_properties(eq_engine eq_spectrum limiter_engine compressor_engine PROPERTIES RUN_SERIAL ON)
