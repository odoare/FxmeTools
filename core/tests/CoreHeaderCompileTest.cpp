/*
  ------------------------------------------------------------------------------
    CoreHeaderCompileTest.cpp

    Includes every core header that currently exists, in one translation unit,
    with no JUCE on the include path. Its only job is to fail loudly the moment
    a core header stops being self-contained — because it started relying on
    something JuceHeader.h used to drag in for free (<cmath>, <vector>,
    juce::jlimit...).

    That is the main way a core/shell split rots in practice: the file has no
    juce:: symbol so the CheckNoJuce guard passes, but it only ever compiled
    because the JUCE umbrella header happened to be included first.

    Every include is __has_include-guarded, so this file does not need editing
    as headers migrate in: it simply covers more each time.

    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#define FXME_TRY_INCLUDE(path) \
    __has_include(path)

// -- util (always present) ------------------------------------------------
#include <FxmeTools/util/CoreVersion.h>
#include <FxmeTools/util/Math.h>
#include <FxmeTools/util/Random.h>
#include <FxmeTools/util/AudioBufferView.h>
#include <FxmeTools/util/ProcessSpec.h>
#include <FxmeTools/util/Fft.h>
#include <FxmeTools/util/AudioBuffer.h>
#include <FxmeTools/util/SmoothedValue.h>
#include <FxmeTools/util/StringRef.h>
#include <FxmeTools/util/StringUtils.h>
#include <FxmeTools/util/ArrayView.h>

// -- dsp ------------------------------------------------------------------
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/AllpassChain.h>)
 #include <FxmeTools/dsp/AllpassChain.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/Ambisonics.h>)
 #include <FxmeTools/dsp/Ambisonics.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/ArEnvelope.h>)
 #include <FxmeTools/dsp/ArEnvelope.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/Biquad.h>)
 #include <FxmeTools/dsp/Biquad.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/BitCrusher.h>)
 #include <FxmeTools/dsp/BitCrusher.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/CracksGenerator.h>)
 #include <FxmeTools/dsp/CracksGenerator.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/TptSvf.h>)
 #include <FxmeTools/dsp/TptSvf.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/RegaliaMitraEq.h>)
 #include <FxmeTools/dsp/RegaliaMitraEq.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/DynamicGainComputer.h>)
 #include <FxmeTools/dsp/DynamicGainComputer.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/Vocoder.h>)
 #include <FxmeTools/dsp/Vocoder.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/GateStateMachine.h>)
 #include <FxmeTools/dsp/GateStateMachine.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/TapeHysteresis.h>)
 #include <FxmeTools/dsp/TapeHysteresis.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/TapeEq.h>)
 #include <FxmeTools/dsp/TapeEq.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/TankReverb.h>)
 #include <FxmeTools/dsp/TankReverb.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/EarlyReflections.h>)
 #include <FxmeTools/dsp/EarlyReflections.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/Resampler.h>)
 #include <FxmeTools/dsp/Resampler.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/DelayLine.h>)
 #include <FxmeTools/dsp/DelayLine.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/DelayTimeResolver.h>)
 #include <FxmeTools/dsp/DelayTimeResolver.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/DeterministicRandom.h>)
 #include <FxmeTools/dsp/DeterministicRandom.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/Downsampler.h>)
 #include <FxmeTools/dsp/Downsampler.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/FormantFilter.h>)
 #include <FxmeTools/dsp/FormantFilter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/GrainLooper.h>)
 #include <FxmeTools/dsp/GrainLooper.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/Lfo.h>)
 #include <FxmeTools/dsp/Lfo.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/ModDelayLine.h>)
 #include <FxmeTools/dsp/ModDelayLine.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/ModLfo.h>)
 #include <FxmeTools/dsp/ModLfo.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/FrequencyShifter.h>)
 #include <FxmeTools/dsp/FrequencyShifter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/SplicePitchShifter.h>)
 #include <FxmeTools/dsp/SplicePitchShifter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/OnsetDetector.h>)
 #include <FxmeTools/dsp/OnsetDetector.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/PitchShifter.h>)
 #include <FxmeTools/dsp/PitchShifter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/RmsMeter.h>)
 #include <FxmeTools/dsp/RmsMeter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/RoomAcoustics.h>)
 #include <FxmeTools/dsp/RoomAcoustics.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/Saturator.h>)
 #include <FxmeTools/dsp/Saturator.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/SignalGenerator.h>)
 #include <FxmeTools/dsp/SignalGenerator.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/SpectralBandSplitter.h>)
 #include <FxmeTools/dsp/SpectralBandSplitter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/ImpulseEnergy.h>)
 #include <FxmeTools/dsp/ImpulseEnergy.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/SpectralBandEffects.h>)
 #include <FxmeTools/dsp/SpectralBandEffects.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/EdgeBandPass.h>)
 #include <FxmeTools/dsp/EdgeBandPass.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/BandDynamics.h>)
 #include <FxmeTools/dsp/BandDynamics.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/BandDynamicsProcessor.h>)
 #include <FxmeTools/dsp/BandDynamicsProcessor.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/FilterBankSplitter.h>)
 #include <FxmeTools/dsp/FilterBankSplitter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/LevelMatcher.h>)
 #include <FxmeTools/dsp/LevelMatcher.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/SpectrumTap.h>)
 #include <FxmeTools/dsp/SpectrumTap.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/StereoCrossDelay.h>)
 #include <FxmeTools/dsp/StereoCrossDelay.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/UnisonSpread.h>)
 #include <FxmeTools/dsp/UnisonSpread.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/VuMeter.h>)
 #include <FxmeTools/dsp/VuMeter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/WaveformTap.h>)
 #include <FxmeTools/dsp/WaveformTap.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/Waveshapers.h>)
 #include <FxmeTools/dsp/Waveshapers.h>
#endif

// SpectralFreeze needs the WDL real FFT; the target only defines this when the
// WDL submodule is actually checked out.
#if defined(FXME_CORE_HAS_WDL) && FXME_CORE_HAS_WDL \
    && FXME_TRY_INCLUDE(<FxmeTools/dsp/SpectralFreeze.h>)
 #include <FxmeTools/dsp/SpectralFreeze.h>
#endif

// Reverb wraps WDL's Freeverb-derived engine, so it is gated the same way.
#if defined(FXME_CORE_HAS_WDL) && FXME_CORE_HAS_WDL \
    && FXME_TRY_INCLUDE(<FxmeTools/dsp/Reverb.h>)
 #include <FxmeTools/dsp/Reverb.h>
#endif

#if FXME_TRY_INCLUDE(<FxmeTools/dsp/LookaheadLimiter.h>)
 #include <FxmeTools/dsp/LookaheadLimiter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/MinMaxPyramid.h>)
 #include <FxmeTools/dsp/MinMaxPyramid.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/MultiModeFilter.h>)
 #include <FxmeTools/dsp/MultiModeFilter.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/dsp/StereoTap.h>)
 #include <FxmeTools/dsp/StereoTap.h>
#endif

// -- synth ----------------------------------------------------------------
#if FXME_TRY_INCLUDE(<FxmeTools/synth/BreakpointCurve.h>)
 #include <FxmeTools/synth/BreakpointCurve.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/CurveAdsr.h>)
 #include <FxmeTools/synth/CurveAdsr.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/MipmappedBuffer.h>)
 #include <FxmeTools/synth/MipmappedBuffer.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/SliceMarkers.h>)
 #include <FxmeTools/synth/SliceMarkers.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/SlicePlayer.h>)
 #include <FxmeTools/synth/SlicePlayer.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/SourceAnalysis.h>)
 #include <FxmeTools/synth/SourceAnalysis.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/ModGraph.h>)
 #include <FxmeTools/synth/ModGraph.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/ModMatrix.h>)
 #include <FxmeTools/synth/ModMatrix.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/ModulationLfo.h>)
 #include <FxmeTools/synth/ModulationLfo.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/VoiceAllocator.h>)
 #include <FxmeTools/synth/VoiceAllocator.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/WavetableBuilder.h>)
 #include <FxmeTools/synth/WavetableBuilder.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/WavetableCache.h>)
 #include <FxmeTools/synth/WavetableCache.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/WavetableReader.h>)
 #include <FxmeTools/synth/WavetableReader.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/synth/WavetableSet.h>)
 #include <FxmeTools/synth/WavetableSet.h>
#endif

// -- midi -----------------------------------------------------------------
#if FXME_TRY_INCLUDE(<FxmeTools/midi/ChordName.h>)
 #include <FxmeTools/midi/ChordName.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/GridTransform.h>)
 #include <FxmeTools/midi/GridTransform.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/NeoRiemannGrid.h>)
 #include <FxmeTools/midi/NeoRiemannGrid.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/MidiTools.h>)
 #include <FxmeTools/midi/MidiTools.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/NoteDuration.h>)
 #include <FxmeTools/midi/NoteDuration.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/Scale.h>)
 #include <FxmeTools/midi/Scale.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/SequencerEngine.h>)
 #include <FxmeTools/midi/SequencerEngine.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/Arpeggiator.h>)
 #include <FxmeTools/midi/Arpeggiator.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/PatternLanguage.h>)
 #include <FxmeTools/midi/PatternLanguage.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/MelodyMaker.h>)
 #include <FxmeTools/midi/MelodyMaker.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/midi/StringSequencer.h>)
 #include <FxmeTools/midi/StringSequencer.h>
#endif

// -- math -----------------------------------------------------------------
#if FXME_TRY_INCLUDE(<FxmeTools/math/ParallelFor.h>)
 #include <FxmeTools/math/ParallelFor.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/math/LinearOperator.h>)
 #include <FxmeTools/math/LinearOperator.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/math/DenseLinearAlgebra.h>)
 #include <FxmeTools/math/DenseLinearAlgebra.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/math/SparseMatrix.h>)
 #include <FxmeTools/math/SparseMatrix.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/math/BandwidthOrdering.h>)
 #include <FxmeTools/math/BandwidthOrdering.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/math/SkylineCholesky.h>)
 #include <FxmeTools/math/SkylineCholesky.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/math/SparseLU.h>)
 #include <FxmeTools/math/SparseLU.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/math/SubspaceEigensolver.h>)
 #include <FxmeTools/math/SubspaceEigensolver.h>
#endif

// -- acoustics ------------------------------------------------------------
#if FXME_TRY_INCLUDE(<FxmeTools/acoustics/FemMesh.h>)
 #include <FxmeTools/acoustics/FemMesh.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/acoustics/PlateModes.h>)
 #include <FxmeTools/acoustics/PlateModes.h>
#endif

// -- net (FxmeNet) ----------------------------------------------------------
#if FXME_TRY_INCLUDE(<FxmeTools/net/NetAbi.h>)
 #include <FxmeTools/net/NetAbi.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/net/TelemetryCodec.h>)
 #include <FxmeTools/net/TelemetryCodec.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/net/TelemetryRegistry.h>)
 #include <FxmeTools/net/TelemetryRegistry.h>
#endif

// -- image (geometry only; the JUCE-backed sources stay on the other side) --
#if FXME_TRY_INCLUDE(<FxmeTools/image/CameraPose.h>)
 #include <FxmeTools/image/CameraPose.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/image/Homography.h>)
 #include <FxmeTools/image/Homography.h>
#endif

// -- neural (latent models, LSTMs; the amp models are the FxmeNeural target) ------
#if FXME_TRY_INCLUDE(<FxmeTools/neural/LatentModel.h>)
 #include <FxmeTools/neural/LatentModel.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/neural/LatentCodec.h>)
 #include <FxmeTools/neural/LatentCodec.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/neural/Lstm.h>)
 #include <FxmeTools/neural/Lstm.h>
#endif
#if FXME_TRY_INCLUDE(<FxmeTools/neural/LstmTrainer.h>)
 #include <FxmeTools/neural/LstmTrainer.h>
#endif

#include <cstdio>

int main()
{
    std::printf ("FxmeCore %s — all present core headers are self-contained without JUCE\n",
                 fxme::coreVersionString());
    return 0;
}
