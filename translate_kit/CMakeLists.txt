# Builds alerse_translate_kit, the library Chromium's on-device translation
# service loads, on Mozilla's Bergamot engine (mozilla/translations, inference/).
#   cmake -S translate_kit -B out -DBERGAMOT_DIR=<mozilla/translations>/inference
cmake_minimum_required(VERSION 3.16)
project(alerse_translate_kit CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# the engine builds with the static runtime (/MT)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

set(BERGAMOT_DIR "" CACHE PATH "The inference folder of mozilla/translations")
set(USE_WASM_COMPATIBLE_SOURCE ON CACHE BOOL "" FORCE)
set(GIT_SUBMODULE OFF CACHE BOOL "" FORCE)
add_subdirectory(${BERGAMOT_DIR} bergamot EXCLUDE_FROM_ALL)

add_library(alerse_translate_kit SHARED alerse_translate_kit.cc)
target_link_libraries(alerse_translate_kit PRIVATE bergamot-translator-source)
set_target_properties(alerse_translate_kit PROPERTIES PREFIX "")
