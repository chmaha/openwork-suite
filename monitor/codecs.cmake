set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
add_subdirectory("${OPENWORK_LIBS_DIR}/opus" "${CMAKE_BINARY_DIR}/opus" EXCLUDE_FROM_ALL)

file(GLOB lame_sources "${OPENWORK_LIBS_DIR}/lame/libmp3lame/*.c" "${OPENWORK_LIBS_DIR}/lame/libmp3lame/vector/*.c" "${OPENWORK_LIBS_DIR}/lame/mpglib/*.c")
add_library(openwork_lame STATIC EXCLUDE_FROM_ALL ${lame_sources})
target_include_directories(openwork_lame PUBLIC "${OPENWORK_LIBS_DIR}/lame/include" PRIVATE monitor/codecs/lame "${OPENWORK_LIBS_DIR}/lame/libmp3lame" "${OPENWORK_LIBS_DIR}/lame/mpglib")
target_compile_definitions(openwork_lame PRIVATE HAVE_CONFIG_H)

file(GLOB faac_sources "${OPENWORK_LIBS_DIR}/faac/libfaac/*.c")
list(FILTER faac_sources EXCLUDE REGEX "/(sbr|resample|quantize_sse)[^/]*\\.c$")
add_library(openwork_faac STATIC EXCLUDE_FROM_ALL ${faac_sources} monitor/codecs/faac/plain.c monitor/codecs/faac/fast.c)
target_include_directories(openwork_faac PUBLIC "${OPENWORK_LIBS_DIR}/faac/include" PRIVATE monitor/codecs/faac "${OPENWORK_LIBS_DIR}/faac/libfaac")
target_compile_definitions(openwork_faac PUBLIC FAACAPI=)
target_compile_options(openwork_faac PRIVATE $<IF:$<BOOL:${MSVC}>,/FIconfig.h,SHELL:-include config.h>)

file(GLOB faad_sources "${OPENWORK_LIBS_DIR}/faad2/libfaad/*.c")
add_library(openwork_faad STATIC EXCLUDE_FROM_ALL ${faad_sources})
target_include_directories(openwork_faad PUBLIC "${OPENWORK_LIBS_DIR}/faad2/include" PRIVATE "${OPENWORK_LIBS_DIR}/faad2/libfaad")
target_compile_definitions(openwork_faad PRIVATE LC_ONLY_DECODER DISABLE_SBR HAVE_INTTYPES_H=1 HAVE_MEMCPY=1 HAVE_STRING_H=1 HAVE_LRINTF=1 PACKAGE_VERSION="2.11.4")

set_target_properties(openwork_faac PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)

foreach(target opus openwork_lame openwork_faac openwork_faad)
  set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
  target_compile_options(${target} PRIVATE $<IF:$<BOOL:${MSVC}>,/w,-w>)
endforeach()
