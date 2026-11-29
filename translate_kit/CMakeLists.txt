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
# Windows: the minimal sources, without a BLAS library. macOS (arm64): Marian's
# full sources, on Apple Accelerate and ruy; the minimal ones break there (Eigen
# against Marian's ARM and SSE macros).
if(APPLE)
  set(USE_WASM_COMPATIBLE_SOURCE OFF CACHE BOOL "" FORCE)
  set(COMPILE_CPU ON CACHE BOOL "" FORCE)
  set(COMPILE_CUDA OFF CACHE BOOL "" FORCE)
  set(USE_MKL OFF CACHE BOOL "" FORCE)
  set(USE_STATIC_LIBS ON CACHE BOOL "" FORCE)
else()
  set(USE_WASM_COMPATIBLE_SOURCE ON CACHE BOOL "" FORCE)
endif()
set(GIT_SUBMODULE OFF CACHE BOOL "" FORCE)
add_subdirectory(${BERGAMOT_DIR} bergamot EXCLUDE_FROM_ALL)
if(APPLE)
  # Marian builds with -Werror, which today's Apple clang trips (VLA warnings)
  target_compile_options(marian PRIVATE -Wno-error)
  # Marian's headers need the definitions its own directory compiles with
  target_compile_definitions(bergamot-translator-source PUBLIC
    ARM FMA SSE COMPILE_CPU=1 BLAS_FOUND=1 USE_PTHREADS USE_SENTENCEPIECE
    _USE_INTERNAL_STRING_VIEW)
  target_compile_options(bergamot-translator-source PUBLIC
    -flax-vector-conversions -fno-strict-aliasing)
endif()

add_library(alerse_translate_kit SHARED alerse_translate_kit.cc)
target_link_libraries(alerse_translate_kit PRIVATE bergamot-translator-source)
set_target_properties(alerse_translate_kit PROPERTIES PREFIX "")
