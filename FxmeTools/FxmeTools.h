/*
BEGIN_JUCE_MODULE_DECLARATION
  ID:               FxmeTools
  vendor:           odoare
  version:          0.0.3
  name:             FX-Mechanics shared C++ audio tools
  description:      Shared GUI controls, look-and-feel, DSP and image/video
                    input for FX-Mechanics JUCE plugins. The WDL-backed
                    FirFilter is provided as a standalone header (include
                    <FxmeTools/dsp/FirFilter.h>) so consumers that do not need
                    it are not forced to depend on WDL. The image/ classes
                    compile everywhere; camera (juce_video) and video-file
                    (FFmpeg) backends are enabled per consumer by
                    fxmetools_attach_video().
  website:          http://www.github.com/odoare/FxmeTools
  license:          AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  dependencies:     juce_audio_basics, juce_audio_processors, juce_audio_utils, juce_core, juce_data_structures, juce_dsp, juce_events, juce_graphics, juce_gui_basics
 END_JUCE_MODULE_DECLARATION
 */

/*
  ------------------------------------------------------------------------------
    FxmeTools.h

    Umbrella header for the JUCE half of FxmeTools. It also includes the
    framework-free headers under core/, which reach consumers by the same
    <FxmeTools/...> spelling and stay under the LGPL.

    Author: Olivier Doaré, github.com/odoare
    Dual-licensed, mirroring the JUCE framework it depends on: under the GNU
    AGPL Version 3.0, or under commercial terms available from the author.
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

// Each header below declares its own `namespace fxme { ... }`, so they are
// included here at global scope (not wrapped). This keeps any third-party C/C++
// headers (e.g. WDL, pulled in by dsp/FirFilter.h) out of the fxme namespace.
//
// GUI controls + look-and-feel
#include "lookandfeels/FxmeLookAndFeel.h"
#include "lookandfeels/PanelBackground.h"
#include "components/FxmeSlider.h"
#include "components/FxmeNumberBox.h"
#include "components/FxmeButton.h"
#include "components/FxmeMeters.h"

// Threading: batch background jobs with progress + a message-thread
// completion callback (see threading/BackgroundTaskRunner.h for the pattern
// and a usage example).
#include "threading/BackgroundTaskRunner.h"

// MIDI / music-theory (header-only, no external deps)
#include <FxmeTools/midi/Scale.h>
#include <FxmeTools/midi/ChordName.h>
#include <FxmeTools/midi/NeoRiemannGrid.h>
#include <FxmeTools/midi/GridTransform.h>
#include <FxmeTools/midi/StringSequencer.h>
#include <FxmeTools/midi/SequencerEngine.h>
#include <FxmeTools/midi/RhythmGenerator.h>
#include <FxmeTools/midi/NoteDuration.h>
#include <FxmeTools/midi/MidiTools.h>

// MidiTools keeps its original namespace from CppMusicTools, nested inside
// fxme (fxme::MidiTools::Chord); the text-pattern arpeggiator engine is
// fxme::Arpeggiator (core, JUCE-free: its output is fxme::ArpMidiEvent).
#include <FxmeTools/midi/Arpeggiator.h>

// DSP (header-only, no external deps)
#include <FxmeTools/dsp/Ambisonics.h>
#include <FxmeTools/dsp/AmbixToStereo.h>
#include <FxmeTools/dsp/RoomAcoustics.h>
#include <FxmeTools/dsp/Biquad.h>
#include <FxmeTools/dsp/SpectrumTap.h>
#include <FxmeTools/dsp/WaveformTap.h>
#include <FxmeTools/dsp/SynchronizedSweep.h>
#include <FxmeTools/dsp/SpectrumAnalyzer.h>
#include <FxmeTools/dsp/SpectralBandSplitter.h>
#include <FxmeTools/dsp/SpectralBandEffects.h>
#include <FxmeTools/dsp/EdgeBandPass.h>
#include <FxmeTools/dsp/LevelMatcher.h>
#include <FxmeTools/dsp/BandDynamics.h>
#include <FxmeTools/dsp/BandDynamicsProcessor.h>
#include <FxmeTools/dsp/TptSvf.h>
#include <FxmeTools/dsp/RegaliaMitraEq.h>
#include <FxmeTools/dsp/DynamicGainComputer.h>
#include <FxmeTools/dsp/FilterBankSplitter.h>
#include <FxmeTools/dsp/RmsMeter.h>
#include <FxmeTools/dsp/VuMeter.h>
#include <FxmeTools/dsp/SignalGenerator.h>
#include <FxmeTools/dsp/Lfo.h>
#include <FxmeTools/dsp/ModLfo.h>
#include <FxmeTools/dsp/UnisonSpread.h>
#include <FxmeTools/dsp/CracksGenerator.h>
#include <FxmeTools/dsp/PitchShifter.h>
#include <FxmeTools/dsp/SplicePitchShifter.h>
#include <FxmeTools/dsp/FrequencyShifter.h>
#include <FxmeTools/dsp/MultiModeFilter.h>
#include <FxmeTools/dsp/LookaheadLimiter.h>
#include <FxmeTools/dsp/StereoTap.h>
#include <FxmeTools/dsp/MinMaxPyramid.h>
#include <FxmeTools/dsp/OnsetDetector.h>

// Synth building blocks (core): wavetables, envelopes, LFO, curves,
// voice allocation, modulation matrix arithmetic, oscillator graph.
#include <FxmeTools/synth/WavetableSet.h>
#include <FxmeTools/synth/WavetableBuilder.h>
#include <FxmeTools/synth/WavetableCache.h>
#include <FxmeTools/synth/WavetableReader.h>
#include <FxmeTools/synth/MipmappedBuffer.h>
#include <FxmeTools/synth/SliceMarkers.h>
#include <FxmeTools/synth/SlicePlayer.h>
#include <FxmeTools/synth/SourceAnalysis.h>
#include <FxmeTools/synth/CurveAdsr.h>
#include <FxmeTools/synth/ModulationLfo.h>
#include <FxmeTools/synth/BreakpointCurve.h>
#include <FxmeTools/synth/VoiceAllocator.h>
#include <FxmeTools/synth/ModMatrix.h>
#include <FxmeTools/synth/ModGraph.h>
#include <FxmeTools/dsp/GrainLooper.h>
#include <FxmeTools/dsp/Waveshapers.h>
#include <FxmeTools/dsp/Saturator.h>
#include <FxmeTools/dsp/FormantFilter.h>
#include <FxmeTools/dsp/BitCrusher.h>
#include <FxmeTools/dsp/Downsampler.h>
#include <FxmeTools/dsp/DelayLine.h>
#include <FxmeTools/dsp/ModDelayLine.h>
#include <FxmeTools/dsp/AllpassChain.h>
#include <FxmeTools/dsp/Sanitise.h>
#include <FxmeTools/dsp/StereoCrossDelay.h>
#include <FxmeTools/dsp/DelayTimeResolver.h>
#include <FxmeTools/dsp/DeterministicRandom.h>
#include <FxmeTools/dsp/ArEnvelope.h>

// DSP with out-of-line definitions (compiled from FxmeTools.cpp)
#include "dsp/MicCalibration.h"
#include "dsp/IemDecoder.h"

// Components (real-time analyzer display, SPL meter bar, level bar, help button)
#include "components/SpectrumDisplay.h"
#include "components/CircularSpectrum.h"
#include "components/SpectrumRegionEditor.h"
#include "components/WaveformDisplay.h"
#include "components/WaveformMarkerEditor.h"
#include "components/SpectrogramDisplay.h"
#include "components/ComponentSnapshot.h"
#include "components/SplMeterComponent.h"
#include "components/VuMeterComponent.h"
#include "components/DynamicsMeter.h"
#include "components/GainReductionMeter.h"
#include "components/LfoPhaseDisplay.h"
#include "components/StereoLevelMeter.h"
#include "components/InfoButton.h"
#include "components/ChecklistPopup.h"
#include "components/TextEntryFocusFixer.h"
#include "components/SequencerRubber.h"
#include "components/TopBar.h"
#include "components/SplashOverlay.h"
#include "components/SphereView.h"
#include "components/AccentToggle.h"
#include "components/GearButton.h"
#include "components/ScalableEditor.h"
#include "components/Vectorscope.h"
#include "components/BreakpointCurveEditor.h"
#include "components/ScaleKeyboardComponent.h"
#include "components/TextEntryFocusFixer.h"

// Image / video input: still pictures, webcams (V4L2 on Linux,
// juce::CameraDevice elsewhere) and video files (FFmpeg), behind one
// FrameSource interface, plus colour adjustments and an analysis-friendly
// luminance grid. See image/README.md; enable the optional backends with
// fxmetools_attach_video() (cmake/FxmeTools.cmake).
#include <FxmeTools/image/CameraPose.h>
#include "image/ColorBlobTracker.h"
#include "image/FrameSource.h"
#include <FxmeTools/image/Homography.h>
#include "image/ImageAdjustments.h"
#include "image/LuminanceGrid.h"
#include "image/StillImageSource.h"
#include "image/V4l2CameraSource.h"
#include "image/JuceCameraSource.h"
#include "image/VideoFileSource.h"
#include "image/VideoEngine.h"

// Finite-element vibro-acoustics: 2D mesh generation, thin-plate modal
// analysis (Morley elements, mixed boundary conditions, tension term) and a
// grid / filled-contour display. The numerical core is JUCE-free — see
// acoustics/README.md.
#include <FxmeTools/acoustics/FemMesh.h>
#include <FxmeTools/acoustics/PlateModes.h>
#include "acoustics/FemViewComponent.h"
#include "acoustics/FemView3DComponent.h"

// Preset management (factory presets from BinaryData + user XML files) and
// its ready-made browser component + compact name/prev/next strip.
// EmbeddedAudio stores audio files (e.g. impulse responses) inside the state
// tree as FLAC+Base64 so presets and sessions are self-contained;
// EmbeddedImage pictures, EmbeddedData any other file (a neural model).
#include "presets/EmbeddedAudio.h"
#include "presets/EmbeddedImage.h"
#include "presets/EmbeddedData.h"
#include "presets/PresetBank.h"
#include "presets/PresetManager.h"
#include "presets/PluginSettings.h"
#include "presets/ModulePresetLibrary.h"
#include "presets/ModulePresetTarget.h"
#include "components/PresetComponent.h"
#include "components/PresetBarComponent.h"
#include "presets/AbComparison.h"
#include "components/AbCompareBar.h"

// Note: dsp/FirFilter.h is intentionally NOT included here — it depends on WDL.
// Include it directly (<FxmeTools/dsp/FirFilter.h>) where needed.
