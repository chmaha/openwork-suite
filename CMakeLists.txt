cmake_minimum_required(VERSION 3.22)
project(OpenworkSuite VERSION 2027.01 LANGUAGES C CXX)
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
file(READ "${OPENWORK_LIBS_DIR}/clap-juce-extensions/src/wrapper/clap-juce-wrapper.cpp" OPENWORK_CLAP_WRAPPER)
if(NOT OPENWORK_CLAP_WRAPPER MATCHES "clap_juce_surround")
  find_package(Git REQUIRED)
  execute_process(COMMAND "${GIT_EXECUTABLE}" apply --ignore-whitespace "${CMAKE_CURRENT_SOURCE_DIR}/patches/clap-juce-extensions-surround.patch" WORKING_DIRECTORY "${OPENWORK_LIBS_DIR}/clap-juce-extensions" COMMAND_ERROR_IS_FATAL ANY)
endif()
add_subdirectory("${OPENWORK_LIBS_DIR}/clap-juce-extensions" "${CMAKE_BINARY_DIR}/clap-juce-extensions" EXCLUDE_FROM_ALL)
juce_add_binary_data(OpenworkFonts SOURCES shared/fonts/Figtree-Light.ttf shared/fonts/Figtree-Medium.ttf shared/fonts/Figtree-SemiBold.ttf)
set_target_properties(OpenworkFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Plugins

function(openwork_plugin folder target product code feature)
  cmake_parse_arguments(ARG "" "VERSION;VST3;SURROUND" "DSP" ${ARGN})
  add_library(openwork_${folder}_dsp STATIC ${ARG_DSP})
  target_include_directories(openwork_${folder}_dsp PUBLIC shared/dsp ${folder}/dsp)
  set_target_properties(openwork_${folder}_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_compile_options(openwork_${folder}_dsp PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-O3 -Wall -Wextra>)
  juce_add_plugin(${target}
    PRODUCT_NAME "${product}"
    VERSION ${ARG_VERSION}
    COMPANY_NAME "chmaha"
    BUNDLE_ID com.github.chmaha.openwork.${folder}
    PLUGIN_MANUFACTURER_CODE Chmh
    PLUGIN_CODE ${code}
    FORMATS VST3
    VST3_CATEGORIES Fx ${ARG_VST3}
    NEEDS_MIDI_INPUT TRUE
    VST3_AUTO_MANIFEST ${OPENWORK_MANIFEST}
    COPY_PLUGIN_AFTER_BUILD ${OPENWORK_COPY_AFTER_BUILD})
  target_sources(${target} PRIVATE ${folder}/plugin/Processor.cpp ${folder}/plugin/Editor.cpp shared/plugin/Base.cpp shared/plugin/Speakers.cpp shared/plugin/Around.cpp shared/plugin/Frame.cpp shared/plugin/Browser.cpp shared/interface/Library.cpp shared/interface/Skin.cpp shared/interface/Title.cpp shared/interface/Stage.cpp)
  target_include_directories(${target} PUBLIC shared/interface shared/plugin ${folder}/plugin)
  target_compile_definitions(${target} PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(${target} PRIVATE OpenworkFonts juce::juce_audio_processors juce::juce_opengl PUBLIC openwork_${folder}_dsp juce::juce_recommended_config_flags)
  clap_juce_extensions_plugin(TARGET ${target} CLAP_ID com.github.chmaha.openwork.${folder} CLAP_FEATURES audio-effect ${feature} stereo ${ARG_SURROUND})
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
openwork_plugin(eq OpenworkEQ "Openwork EQ" OwEq "equalizer" VERSION 0.8.0 VST3 EQ SURROUND surround DSP eq/dsp/Bands.cpp eq/dsp/Fit.cpp eq/dsp/Smart.cpp eq/dsp/Engine.cpp eq/dsp/Rest.cpp eq/dsp/Spectral.cpp eq/dsp/Linear.cpp eq/dsp/Natural.cpp)
openwork_plugin(limiter OpenworkLimiter "Openwork Limiter" OwLm "limiter;mastering" VERSION 0.8.0 VST3 Dynamics Mastering SURROUND surround DSP limiter/dsp/Limiter.cpp limiter/dsp/Lines.cpp limiter/dsp/Bass.cpp limiter/dsp/Bands.cpp limiter/dsp/Chain.cpp limiter/dsp/Clipper.cpp limiter/dsp/Highs.cpp limiter/dsp/Stages.cpp limiter/dsp/Forecast.cpp)
openwork_plugin(compressor OpenworkCompressor "Openwork Compressor" OwCm "compressor" VERSION 0.7.0 VST3 Dynamics SURROUND surround DSP compressor/dsp/Compressor.cpp compressor/dsp/Spread.cpp compressor/dsp/Suggest.cpp)
openwork_plugin(deesser OpenworkDeEsser "Openwork De-Esser" OwDs "de-esser" VERSION 0.7.0 VST3 Dynamics SURROUND surround DSP deesser/dsp/DeEsser.cpp)
openwork_plugin(gate OpenworkGate "Openwork Gate" OwGt "gate" VERSION 0.7.0 VST3 Dynamics SURROUND surround DSP gate/dsp/Gate.cpp)
openwork_plugin(multiband OpenworkMultiband "Openwork Multiband" OwMb "compressor" VERSION 0.7.0 VST3 Dynamics SURROUND surround DSP multiband/dsp/Shape.cpp multiband/dsp/Blend.cpp multiband/dsp/Slices.cpp multiband/dsp/Multiband.cpp)
openwork_plugin(reverb OpenworkReverb "Openwork Reverb" OwRv "reverb" VERSION 0.7.0 VST3 Reverb SURROUND surround DSP reverb/dsp/Absorb.cpp reverb/dsp/Decay.cpp reverb/dsp/Tank.cpp reverb/dsp/Drift.cpp reverb/dsp/Sheet.cpp reverb/dsp/Early.cpp reverb/dsp/Reverb.cpp reverb/dsp/Match.cpp reverb/dsp/Advise.cpp)
openwork_plugin(meter OpenworkMeter "Openwork Meter" OwMt "analyzer;mastering" VERSION 0.6.0 VST3 Analyzer Mastering SURROUND surround DSP meter/dsp/Balance.cpp)
openwork_plugin(strip OpenworkAnalogChannelStrip "Openwork Analog Channel Strip" OwSt "equalizer;compressor;distortion" VERSION 0.4.1 VST3 EQ Dynamics Distortion SURROUND surround DSP strip/dsp/Strip.cpp strip/dsp/Rack.cpp strip/dsp/Console.cpp)
openwork_plugin(analyser OpenworkAnalyser "Openwork Analyser" OwAn "analyzer" VERSION 0.1.0 VST3 Analyzer SURROUND surround DSP analyser/dsp/Measure.cpp)
target_link_libraries(openwork_reverb_dsp PUBLIC openwork_eq_dsp)
target_link_libraries(openwork_strip_dsp PUBLIC openwork_compressor_dsp)
target_link_libraries(openwork_meter_dsp PUBLIC openwork_eq_dsp)
target_link_libraries(openwork_compressor_dsp PUBLIC openwork_eq_dsp)
target_link_libraries(openwork_limiter_dsp PUBLIC openwork_compressor_dsp)

target_sources(OpenworkLimiter PRIVATE limiter/plugin/Advisor.cpp limiter/plugin/Rack.cpp)
target_link_libraries(OpenworkLimiter PRIVATE juce::juce_audio_formats)
target_sources(OpenworkMeter PRIVATE meter/plugin/Loud.cpp meter/plugin/Tone.cpp meter/plugin/Sone.cpp meter/plugin/Report.cpp meter/plugin/Charts.cpp meter/plugin/Paper.cpp meter/plugin/Files.cpp)
target_link_libraries(OpenworkMeter PRIVATE juce::juce_audio_formats)
target_link_libraries(meter_plugin PRIVATE juce::juce_audio_formats)
target_sources(OpenworkAnalyser PRIVATE analyser/plugin/Options.cpp analyser/plugin/Pane.cpp analyser/plugin/Level.cpp analyser/plugin/Tone.cpp analyser/plugin/Stereo.cpp analyser/plugin/Sight.cpp analyser/plugin/Ears.cpp analyser/plugin/Board.cpp)
target_sources(OpenworkCompressor PRIVATE compressor/plugin/Ear.cpp compressor/plugin/Where.cpp compressor/plugin/Smart.cpp)
target_link_libraries(OpenworkCompressor PRIVATE juce::juce_audio_formats)
target_link_libraries(compressor_plugin PRIVATE juce::juce_audio_formats)
target_sources(OpenworkMultiband PRIVATE multiband/plugin/Graph.cpp multiband/plugin/Edit.cpp multiband/plugin/Draw.cpp)
foreach(target OpenworkGate OpenworkDeEsser OpenworkMultiband OpenworkReverb)
  target_sources(${target} PRIVATE shared/plugin/Adviser.cpp)
endforeach()
target_sources(OpenworkGate PRIVATE gate/plugin/Picker.cpp)
target_sources(OpenworkReverb PRIVATE reverb/plugin/Graph.cpp)
target_link_libraries(OpenworkReverb PRIVATE juce::juce_audio_formats)
target_link_libraries(reverb_plugin PRIVATE juce::juce_audio_formats)
target_sources(OpenworkEQ PRIVATE eq/plugin/Graph.cpp eq/plugin/Edit.cpp eq/plugin/Helper.cpp)
target_link_libraries(OpenworkEQ PRIVATE juce::juce_audio_formats)
target_compile_definitions(OpenworkEQ PUBLIC JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(OpenworkEQ PRIVATE juce::juce_dsp)
target_link_libraries(eq_plugin PRIVATE juce::juce_dsp)

# Tests

foreach(name curves fit smart spectrum)
  add_executable(eq_${name} eq/tests/${name}.cpp)
  target_link_libraries(eq_${name} PRIVATE openwork_eq_dsp)
  add_test(NAME eq_${name} COMMAND eq_${name})
endforeach()
set_tests_properties(eq_spectrum PROPERTIES RUN_SERIAL ON)
