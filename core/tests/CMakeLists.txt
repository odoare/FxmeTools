# Tests for the JUCE-free half of FxmeTools.
#
# These deliberately link ONLY FxmeCore. If a test ever needs JUCE to build,
# the code under test belongs on the other side of the split.

# ── 1. Behaviour of the core replacements for the JUCE helpers ──────────────
add_executable(FxmeCoreTests CoreUtilTests.cpp)
target_link_libraries(FxmeCoreTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreTests COMMAND FxmeCoreTests)

# ── 2. The math layer: storage, ordering, factorisation, eigensolver ───────
add_executable(FxmeCoreMathTests CoreMathTests.cpp)
target_link_libraries(FxmeCoreMathTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreMathTests COMMAND FxmeCoreMathTests)

# ── 3. Polygon helpers in acoustics/ ───────────────────────────────────────
add_executable(FxmeCoreGeometryTests CoreGeometryTests.cpp)
target_link_libraries(FxmeCoreGeometryTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreGeometryTests COMMAND FxmeCoreGeometryTests)

# ── 4. The spectral band splitter's level gating (gate, ceiling, knee) ─────
add_executable(FxmeCoreSplitterTests CoreSplitterTests.cpp)
target_link_libraries(FxmeCoreSplitterTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreSplitterTests COMMAND FxmeCoreSplitterTests)

# ── 5. Pitch, freeze and blur inside the splitter (SpectralBandEffects) ────
add_executable(FxmeCoreSpectralEffectsTests CoreSpectralEffectsTests.cpp)
target_link_libraries(FxmeCoreSpectralEffectsTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreSpectralEffectsTests COMMAND FxmeCoreSpectralEffectsTests)

add_executable(FxmeCoreImpulseEnergyTests CoreImpulseEnergyTests.cpp)
target_link_libraries(FxmeCoreImpulseEnergyTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreImpulseEnergyTests COMMAND FxmeCoreImpulseEnergyTests)

add_executable(FxmeCoreAllpassChainTests CoreAllpassChainTests.cpp)
target_link_libraries(FxmeCoreAllpassChainTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreAllpassChainTests COMMAND FxmeCoreAllpassChainTests)

# ── 6. A band-pass following moving edges (EdgeBandPass) ───────────────────
add_executable(FxmeCoreEdgeBandPassTests CoreEdgeBandPassTests.cpp)
target_link_libraries(FxmeCoreEdgeBandPassTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreEdgeBandPassTests COMMAND FxmeCoreEdgeBandPassTests)

# ── 6b. Automatic gain compensation (LevelMatcher, behind Saturator) ──────
add_executable(FxmeCoreLevelMatcherTests CoreLevelMatcherTests.cpp)
target_link_libraries(FxmeCoreLevelMatcherTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreLevelMatcherTests COMMAND FxmeCoreLevelMatcherTests)

# ── 6c. The live engine: filter bank and band gate ────────────────────────
add_executable(FxmeCoreFilterBankTests CoreFilterBankTests.cpp)
target_link_libraries(FxmeCoreFilterBankTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreFilterBankTests COMMAND FxmeCoreFilterBankTests)

# ── 6d. Inserts in a delay loop, and the pitch shifter for them ──────────
add_executable(FxmeCoreDelayInsertTests CoreDelayInsertTests.cpp)
target_link_libraries(FxmeCoreDelayInsertTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreDelayInsertTests COMMAND FxmeCoreDelayInsertTests)

# ── 6e. Stereo input through the splitters and the spectral effects ───────
add_executable(FxmeCoreStereoBandsTests CoreStereoBandsTests.cpp)
target_link_libraries(FxmeCoreStereoBandsTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreStereoBandsTests COMMAND FxmeCoreStereoBandsTests)

# ── 6f. Band dynamics: expander / compressor curves, both splitters ─────────
add_executable(FxmeCoreDynamicsTests CoreDynamicsTests.cpp)
target_link_libraries(FxmeCoreDynamicsTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreDynamicsTests COMMAND FxmeCoreDynamicsTests)

# ── 6g. Frequency shifter (Hilbert pair, single sideband) ───────────────────
add_executable(FxmeCoreFrequencyShifterTests CoreFrequencyShifterTests.cpp)
target_link_libraries(FxmeCoreFrequencyShifterTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreFrequencyShifterTests COMMAND FxmeCoreFrequencyShifterTests)

# ── 6h. Dynamic EQ: Regalia-Mitra sections, SVF cascades, gain computer ───
add_executable(FxmeCoreDynamicEqTests CoreDynamicEqTests.cpp)
target_link_libraries(FxmeCoreDynamicEqTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreDynamicEqTests COMMAND FxmeCoreDynamicEqTests)

# ── 6i. Synth building blocks: wavetables, envelopes, curves, voices ────
add_executable(FxmeCoreSynthTests CoreSynthTests.cpp)
target_link_libraries(FxmeCoreSynthTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreSynthTests COMMAND FxmeCoreSynthTests)

# ── 6j. FxmeNet telemetry: codec, registry, remote meters and taps ─────────
add_executable(FxmeCoreNetTelemetryTests CoreNetTelemetryTests.cpp)
target_link_libraries(FxmeCoreNetTelemetryTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreNetTelemetryTests COMMAND FxmeCoreNetTelemetryTests)

# ── 7. Every core header is self-contained without JUCE ────────────────────
add_executable(FxmeCoreHeaderTest CoreHeaderCompileTest.cpp)
target_link_libraries(FxmeCoreHeaderTest PRIVATE FxmeCore)
add_test(NAME FxmeCoreHeaderTest COMMAND FxmeCoreHeaderTest)

# The test's includes are __has_include-guarded, so a header migrating into
# core/ changes what this TU compiles without changing the TU itself — and the
# compiler's depfile only lists headers that were included *last* time. Left
# alone, the first build after a migration relinks a stale object and reports
# success without ever having compiled the new header. Depending explicitly on
# every core header closes that hole; CONFIGURE_DEPENDS re-globs when the
# directory changes, so a migration still needs no CMake edit.
file(GLOB_RECURSE FXMECORE_HEADERS CONFIGURE_DEPENDS
     "${FXMECORE_ROOT}/FxmeTools/*.h")
set_property(SOURCE CoreHeaderCompileTest.cpp
             PROPERTY OBJECT_DEPENDS "${FXMECORE_HEADERS}")

# SpectralFreeze.h sits in core but needs the WDL real FFT. Compile it into the
# header test only when the WDL submodule is actually checked out, so a fresh
# clone without submodules still builds and tests the rest.
if(TARGET FxmeCoreWdlFft)
    target_compile_definitions(FxmeCoreHeaderTest PRIVATE FXME_CORE_HAS_WDL=1)
    target_link_libraries(FxmeCoreHeaderTest PRIVATE FxmeCoreWdlFft)

    # Lets the RealFft tests insist the WDL backend is really in use, rather
    # than passing on the scalar fallback without anyone noticing.
    target_compile_definitions(FxmeCoreTests PRIVATE FXME_CORE_HAS_WDL=1)
else()
    message(STATUS "FxmeCore: SpectralFreeze.h excluded from the header test (no WDL)")
endif()

foreach(_t FxmeCoreTests FxmeCoreMathTests FxmeCoreGeometryTests FxmeCoreSplitterTests
           FxmeCoreSpectralEffectsTests FxmeCoreEdgeBandPassTests FxmeCoreLevelMatcherTests FxmeCoreFilterBankTests FxmeCoreDelayInsertTests FxmeCoreStereoBandsTests FxmeCoreDynamicsTests FxmeCoreFrequencyShifterTests FxmeCoreDynamicEqTests FxmeCoreSynthTests FxmeCoreNetTelemetryTests FxmeCoreHeaderTest)
    target_compile_options(${_t} PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W4>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>)
endforeach()

# ── The block override language (midi/BlockOverrides.h), StringSequencer's step limit ──
add_executable(FxmeCoreBlockOverridesTests CoreBlockOverridesTests.cpp)
target_link_libraries(FxmeCoreBlockOverridesTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreBlockOverridesTests COMMAND FxmeCoreBlockOverridesTests)

# ── The text-pattern arpeggiator (midi/Arpeggiator.h) ──────────────────────
# ── 6. The gate's open / hold / closed logic (GateStateMachine) ────────────
add_executable(FxmeCoreGateTests CoreGateTests.cpp)
target_link_libraries(FxmeCoreGateTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreGateTests COMMAND FxmeCoreGateTests)

# ── 6k. Channel vocoder (VocoderEngine, Vocoder) ───────────────────────────
add_executable(FxmeCoreVocoderTests CoreVocoderTests.cpp)
target_link_libraries(FxmeCoreVocoderTests PRIVATE FxmeCore)
target_compile_options(FxmeCoreVocoderTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wconversion -Wshadow>)
add_test(NAME FxmeCoreVocoderTests COMMAND FxmeCoreVocoderTests)

# ── 7. BitCrusher laws and dither, Downsampler jitter ───────────────────────
add_executable(FxmeCoreCrusherTests CoreCrusherTests.cpp)
target_link_libraries(FxmeCoreCrusherTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreCrusherTests COMMAND FxmeCoreCrusherTests)

# ── 8. Tape: hysteresis model and the machine's equalisation ───────────────
add_executable(FxmeCoreTapeTests CoreTapeTests.cpp)
target_link_libraries(FxmeCoreTapeTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreTapeTests COMMAND FxmeCoreTapeTests)

# ── 9. Reverb: Dattorro tank (calibrated decay, freeze, shimmer), early reflections
add_executable(FxmeCoreReverbTests CoreReverbTests.cpp)
target_link_libraries(FxmeCoreReverbTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreReverbTests COMMAND FxmeCoreReverbTests)

# ── 10. Sample-rate conversion: Resampler, ResamplingContainer ─────────────
add_executable(FxmeCoreResamplerTests CoreResamplerTests.cpp)
target_link_libraries(FxmeCoreResamplerTests PRIVATE FxmeCore)
add_test(NAME FxmeCoreResamplerTests COMMAND FxmeCoreResamplerTests)

# Written with doctest, unlike the tests above; fetched at configure time and
# scoped to this one executable.
include(FetchContent)
FetchContent_Declare(
    doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.4.11
    GIT_SHALLOW    TRUE
)
FetchContent_GetProperties(doctest)
if(NOT doctest_POPULATED)
    FetchContent_Populate(doctest)
endif()

add_executable(FxmeCoreArpeggiatorTests CoreArpeggiatorTests.cpp)
target_link_libraries(FxmeCoreArpeggiatorTests PRIVATE FxmeCore)
target_include_directories(FxmeCoreArpeggiatorTests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
target_compile_options(FxmeCoreArpeggiatorTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>)
add_test(NAME FxmeCoreArpeggiatorTests COMMAND FxmeCoreArpeggiatorTests)

# ── The pattern language (midi/PatternLanguage.h): compiler and realizer ───
add_executable(FxmeCorePatternLanguageTests CorePatternLanguageTests.cpp)
target_link_libraries(FxmeCorePatternLanguageTests PRIVATE FxmeCore)
target_include_directories(FxmeCorePatternLanguageTests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
target_compile_options(FxmeCorePatternLanguageTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wconversion -Wshadow>)
add_test(NAME FxmeCorePatternLanguageTests COMMAND FxmeCorePatternLanguageTests)

# ── Melody makers (midi/MelodyMaker.h): texts in the pattern language ──────
add_executable(FxmeCoreMelodyMakerTests CoreMelodyMakerTests.cpp)
target_link_libraries(FxmeCoreMelodyMakerTests PRIVATE FxmeCore)
target_include_directories(FxmeCoreMelodyMakerTests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
target_compile_options(FxmeCoreMelodyMakerTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wconversion -Wshadow>)
add_test(NAME FxmeCoreMelodyMakerTests COMMAND FxmeCoreMelodyMakerTests)

# ── MPE and the notes of passes (midi/Mpe.h, HeldNotes.h, PassNotes.h) ─────
add_executable(FxmeCoreMpeTests CoreMpeTests.cpp)
target_link_libraries(FxmeCoreMpeTests PRIVATE FxmeCore)
target_include_directories(FxmeCoreMpeTests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
target_compile_options(FxmeCoreMpeTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wconversion -Wshadow>)
add_test(NAME FxmeCoreMpeTests COMMAND FxmeCoreMpeTests)

# ── LatestValue (util/LatestValue.h): the triple buffer, across two threads ─
find_package(Threads REQUIRED)
add_executable(FxmeCoreLatestValueTests CoreLatestValueTests.cpp)
target_link_libraries(FxmeCoreLatestValueTests PRIVATE FxmeCore Threads::Threads)
target_compile_options(FxmeCoreLatestValueTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wconversion -Wshadow>)
add_test(NAME FxmeCoreLatestValueTests COMMAND FxmeCoreLatestValueTests)

# ── Latent models (neural/LatentCodec.h): RAVE v1 / BRAVE, streaming ───────
add_executable(FxmeCoreLatentCodecTests CoreLatentCodecTests.cpp)
target_link_libraries(FxmeCoreLatentCodecTests PRIVATE FxmeCore)
target_compile_options(FxmeCoreLatentCodecTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wconversion -Wshadow>)
add_test(NAME FxmeCoreLatentCodecTests COMMAND FxmeCoreLatentCodecTests)

# ── LSTM models (neural/Lstm.h, LstmTrainer.h): played and trained ─────────
add_executable(FxmeCoreLstmTests CoreLstmTests.cpp)
target_link_libraries(FxmeCoreLstmTests PRIVATE FxmeCore Threads::Threads)
target_compile_options(FxmeCoreLstmTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wconversion -Wshadow>)
add_test(NAME FxmeCoreLstmTests COMMAND FxmeCoreLstmTests)

# ── Slices of a recording: OnsetDetector, SlicePlayer ──────────────────────
add_executable(FxmeCoreSliceTests CoreSliceTests.cpp)
target_link_libraries(FxmeCoreSliceTests PRIVATE FxmeCore)
target_compile_options(FxmeCoreSliceTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wconversion -Wshadow>)
add_test(NAME FxmeCoreSliceTests COMMAND FxmeCoreSliceTests)

# ── Random rhythms on a step grid: RhythmGenerator ─────────────────────────
add_executable(FxmeCoreRhythmTests CoreRhythmTests.cpp)
target_link_libraries(FxmeCoreRhythmTests PRIVATE FxmeCore)
target_compile_options(FxmeCoreRhythmTests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wconversion -Wshadow>)
add_test(NAME FxmeCoreRhythmTests COMMAND FxmeCoreRhythmTests)
