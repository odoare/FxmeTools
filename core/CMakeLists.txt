# ──────────────────────────────────────────────────────────────────────────
# FxmeCore — the JUCE-free half of FxmeTools.
#
# Everything under core/ builds with a bare C++17 toolchain: no JUCE on the
# include path, no JUCE symbols in the sources. That constraint is the whole
# point of this target, and it is enforced two ways:
#
#   * the `FxmeCoreGuard` target greps the tree and fails the build if a JUCE
#     include or a juce:: symbol reappears;
#   * `FxmeCoreTests` compiles and links without JUCE, so a leak breaks CI even
#     if someone disables the guard.
#
# Include convention is unchanged from before the split: core headers are still
# reached as <FxmeTools/dsp/Foo.h>, because this directory (not the module
# directory) is the include root for them. Consumers need no edits.
#
# Standalone use (fast iteration on the DSP with no JUCE in sight):
#     cmake -S core -B build-core && cmake --build build-core && ctest --test-dir build-core
#
# From the JUCE side this is pulled in by cmake/FxmeTools.cmake.
# ──────────────────────────────────────────────────────────────────────────

cmake_minimum_required(VERSION 3.22)

if(NOT DEFINED PROJECT_NAME)
    project(FxmeCore VERSION 0.1.0 LANGUAGES CXX)
    set(FXMECORE_STANDALONE TRUE)
endif()

if(TARGET FxmeCore)
    return()   # already added by another consumer in the same build tree
endif()

set(FXMECORE_ROOT "${CMAKE_CURRENT_LIST_DIR}")

# Out-of-line definitions belonging to core headers. Globbed on purpose: files
# arrive here in batches as scripts/split-core.py promotes them, and a glob
# means that migration never also needs a CMake edit. CONFIGURE_DEPENDS makes
# the build system re-glob when the directory changes.
#
# Header-only components (most of dsp/ and midi/) need no entry at all — they
# reach consumers through the include directory below.
file(GLOB_RECURSE FXMECORE_SOURCES CONFIGURE_DEPENDS
     "${FXMECORE_ROOT}/FxmeTools/*.cpp")

add_library(FxmeCore STATIC ${FXMECORE_SOURCES})
add_library(Fxme::Core ALIAS FxmeCore)

target_include_directories(FxmeCore PUBLIC ${FXMECORE_ROOT})
target_compile_features(FxmeCore PUBLIC cxx_std_17)

set_target_properties(FxmeCore PROPERTIES
    POSITION_INDEPENDENT_CODE ON     # linked into shared plugin bundles
    CXX_EXTENSIONS OFF)

target_compile_options(FxmeCore PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>)

# The LSTM trainer's inner loops (neural/LstmKernel.inl): optimised in a Debug
# build too (at -O0 a minute of training is an hour), with sums in any order,
# and once more for AVX2 and FMA. That copy is called only on a CPU that has them
# (LstmTrainer.cpp); on a universal macOS build it is the Intel slice's.
set(_fxmecore_kernel "${FXMECORE_ROOT}/FxmeTools/neural/LstmKernel.cpp")
set(_fxmecore_kernel_avx2 "${FXMECORE_ROOT}/FxmeTools/neural/LstmKernelAvx2.cpp")
if(MSVC)
    set(_fxmecore_fast /fp:fast)
    set(_fxmecore_avx2 /arch:AVX2)
else()
    set(_fxmecore_fast "-O3 -ffast-math")
    set(_fxmecore_avx2 "-mavx2 -mfma")
endif()
set(_fxmecore_x86 FALSE)
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    if("x86_64" IN_LIST CMAKE_OSX_ARCHITECTURES)
        set(_fxmecore_x86 TRUE)
        set(_fxmecore_avx2 "-Xarch_x86_64 -mavx2 -Xarch_x86_64 -mfma")
    endif()
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|i.86")
    set(_fxmecore_x86 TRUE)
endif()
if(NOT _fxmecore_x86)
    set(_fxmecore_avx2 "")
endif()
set_source_files_properties("${_fxmecore_kernel}" PROPERTIES COMPILE_FLAGS "${_fxmecore_fast}")
set_source_files_properties("${_fxmecore_kernel_avx2}" PROPERTIES COMPILE_FLAGS "${_fxmecore_fast} ${_fxmecore_avx2}")

# ──────────────────────────────────────────────────────────────────────────
# Optional: the WDL real FFT, compiled without JUCE.
#
# SpectralFreeze calls it directly, and fxme::RealFft (and so SpectrumAnalyzer,
# SpectralBandSplitter and everything else on it) uses it for orders 2..15.
# WDL is already a submodule of this repo and is zlib-licensed, so it is the
# natural JUCE-free choice. The target only appears when the submodule is
# checked out, so `git clone` without --recurse-submodules still configures and
# builds the rest, with RealFft on its scalar fallback.
# ──────────────────────────────────────────────────────────────────────────
set(FXMECORE_WDL_DIR "${FXMECORE_ROOT}/../WDL/WDL")

if(EXISTS "${FXMECORE_WDL_DIR}/fft.c")
    enable_language(C)
    add_library(FxmeCoreWdlFft STATIC "${FXMECORE_WDL_DIR}/fft.c")
    target_include_directories(FxmeCoreWdlFft PUBLIC "${FXMECORE_WDL_DIR}")
    set_target_properties(FxmeCoreWdlFft PROPERTIES POSITION_INDEPENDENT_CODE ON)
    # WDL's headers pull in <windows.h> on MSVC; its min/max macros clobber
    # std::min/std::max in anything that includes them afterwards.
    target_compile_definitions(FxmeCoreWdlFft PUBLIC $<$<CXX_COMPILER_ID:MSVC>:NOMINMAX>)

    # fxme::RealFft (util/Fft.cpp) runs on WDL_real_fft when this is defined.
    # PRIVATE on purpose: RealFft's layout does not depend on it, and only
    # Fft.cpp reads it, so consumers get the faster transform with no macro of
    # their own. CMake still carries the static library onto their link line.
    target_link_libraries(FxmeCore PRIVATE FxmeCoreWdlFft)
    target_compile_definitions(FxmeCore PRIVATE FXME_CORE_HAS_WDL=1)
else()
    message(STATUS "FxmeCore: WDL submodule not checked out — FFT-backed core components disabled")
endif()

# ──────────────────────────────────────────────────────────────────────────
# Guard: fail the build if JUCE leaks back into core/.
# ──────────────────────────────────────────────────────────────────────────
add_custom_target(FxmeCoreGuard ALL
    COMMAND ${CMAKE_COMMAND}
            -DFXMECORE_DIR=${FXMECORE_ROOT}/FxmeTools
            -P ${FXMECORE_ROOT}/cmake/CheckNoJuce.cmake
    COMMENT "FxmeCore: checking that core/ stays JUCE-free"
    VERBATIM)

add_dependencies(FxmeCore FxmeCoreGuard)

# ──────────────────────────────────────────────────────────────────────────
# Tests. Enabled when core/ is the top-level project, or when the parent
# project has already called enable_testing().
# ──────────────────────────────────────────────────────────────────────────
if(FXMECORE_STANDALONE)
    enable_testing()
endif()

if(BUILD_TESTING OR FXMECORE_STANDALONE)
    add_subdirectory(tests)
endif()
