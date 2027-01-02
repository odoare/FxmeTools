# API changes and per-project migration

What this file is for: FxmeTools is shared by several plugins that are not all
worked on at once, so a change made while working on one of them has to be
findable months later while working on another. Every change to FxmeTools that a
consumer can observe goes here, newest section first, with what each project
still has to do about it.

The per-project checklist at the bottom is the part to read when returning to a
project after a break.

---

## New: `midi/RhythmGenerator.h` (core) (2027-01-01)

Additive, **no consumer action**. `fxme::generateRhythm (settings, numSteps, stepsPerBeat, rng)` draws blocks on a step grid: how much is covered,
the lengths, how much the starts keep to the strong steps, and a pattern that repeats. Same seed, same rhythm. Test: `core/tests/CoreRhythmTests.cpp`.
First user: Mango's lane generator, which **needs this revision or later: update its pin**.

## `PresetManager`: parameters missing from a preset can go to their defaults (2027-01-01)

Additive, off by default. A preset saved before a parameter existed leaves that parameter where the user last left it
(`AudioProcessorValueTreeState` only resets what the state mentions), so the same preset does not always sound the same.
`setResetsMissingParameters (true)` gives such parameters their defaults on a preset load, and the static `addMissingParameters (state, apvts)`
does it for `setStateInformation`, before `replaceState()`. **No consumer action**, but worth turning on in every plugin that has gained parameters
since its first release; factory presets then need no editing when a parameter is added. First user: Mango, which **needs this
revision or later: update its pin**.

## New: `components/WaveformMarkerEditor.h`, `synth/SliceMarkers.h`; `EmbeddedAudio` can store FLAC again (2026-12-31)

Additive, **no consumer action**.

- `fxme::SliceMarkers` (core): the markers of a recording, found or placed by hand, each with a permanent id, and a random draw among them that
  adding or removing one does not reshuffle. Test: `core/tests/CoreSliceTests.cpp`.
- `fxme::WaveformMarkerEditor`: a `WaveformDisplay` on which they are added, moved and removed. Its wheel zooms in time (`WaveformDisplay`'s zooms
  the amplitude). `WaveformDisplay` gains `getTimeWindowStart()`, `getTimeWindowLength()`, `getNumSamples()`, and its plot
  geometry is `protected`.
- `EmbeddedAudio::embedFile()` has an overload with `EmbedOptions`: `compact` stores FLAC where it is exact (integer files up to 24 bits; decoded
  MP3 and Ogg below full scale in 24 bits), as **version 2**, and `maxSeconds` keeps the start of a longer file. The former signature still
  writes version 1. A build older than this one does not read version 2: a plugin that turns `compact` on for audio it already
  stored makes sessions its older releases open without that audio. `getStoredSize()` is new.
- Tests of the last two: `tests/audio/` (`FxmeToolsAudioTests`), built from a consumer; Mango adds it with `-DMANGO_BUILD_TESTS=ON`.

First user: Mango's Player effect, which **needs this revision or later: update its pin**.

## New: `dsp/OnsetDetector.h`, `synth/SlicePlayer.h` (core) (2026-12-31)

Additive, **no consumer action**. `fxme::OnsetDetector` finds the attacks of a recording, to place markers on it: `analyse()` once, then `pick()`
for each sensitivity. It sees a change of note at a constant level, which an energy envelope misses. `fxme::SlicePlayer` plays a piece of a
`MipmappedBuffer` from a marker, its speed and its pitch set apart, with no latency and the attack as recorded.
First user: Mango's Player effect, which **needs this revision or later: update its pin** in `cmake/Dependencies.cmake`.
Test: `core/tests/CoreSliceTests.cpp`.

## `LstmTrainer`: several layers, and a training that recovers (core) (2026-12-31)

`fxme::neural::LstmTrainer::Options::layers` (1 by default, up to `LstmModel::maxLayers`): the layers are stacked, each reads the `h` of the one before.
On amplifiers two or three layers of 16 learn better than one layer of 24 or 32, for the same cost at playing; a step of the training takes four and eight times as long as
with one layer of 16. Players and `.nam` files already took several layers.
Behaviour: a training whose error stays 1 dB above its best for a while goes back to it with half the step (`Progress::returns` counts them). The internal
`LstmKernelJob` has two more members, `layers` and `below`. **No consumer action**; Meme's three sizes **need this revision or later: update its pin**.
Test: `core/tests/CoreLstmTests.cpp`.

## New: `neural/Lstm.h`, `neural/LstmTrainer.h` (core) (2026-12-30)

Additive, **no consumer action**. `fxme::neural::LstmPlayer` plays a small LSTM network, one sample in, one out; its output for an input can be
asked before that input is final (`attempt()`, `accept()`), so that it can sit in an implicit solver without a delay. `LstmModel` holds the
weights in the order of a NAM file and writes one (`toNam()`). `fxme::neural::LstmTrainer` teaches such a network, on the CPU and in a minute or two,
what a sound became in something that distorts. The loops of both are compiled twice, for the target's own processor and for AVX2 with
FMA, and chosen at run time; `core/CMakeLists.txt` gives those files `-O3 -ffast-math` whatever the target's options.
No new dependency; the trainer starts `std::thread`s. First user: Meme's neural models, which **need this revision or later: update its pin** in
`cmake/Dependencies.cmake`. Test: `core/tests/CoreLstmTests.cpp`.

For the files of others (WaveNets), `FxmeNeural` (`neural/`) stays the one to use.

## `SparseLU::solveVerified()` accepts rounding (core) (2026-12-26)

Behaviour, **no consumer action**. It asked each equation to be right to 1e-12 of its own terms, which no solution can be where the
terms are zero but for the rounding of larger unknowns: a silent circuit wired to an amplifier was refused at every solve, and
solved by dense elimination. A residual that an error of `noise` (new member, the machine epsilon) times the largest unknown explains is now
accepted. `noise = 0` gives the old check. Only user: Meme's engine. Test: `core/tests/CoreMathTests.cpp`.

## New: `math/SparseLU.h` (core) (2026-12-23)

Additive, **no consumer action**. `fxme::math::SparseLU` factors a small sparse
matrix that is neither symmetric nor definite (a circuit's), again and again
with other values: an elimination order that keeps the factors sparse, chosen
once (`analyse()`) and used again (`factor()`), with a solve that checks its own
answer (`solveVerified()`). Header only. `prepare()` allocates, nothing else does.
For symmetric positive definite matrices, `SkylineCholesky` stays the one to use.
First user: Meme's engine, which **needs this revision or later: update its pin**
in `cmake/Dependencies.cmake`. Test: `core/tests/CoreMathTests.cpp`.

## New: `components/ScalableEditor.h`, a user GUI size (2026-12-18)

Additive, **no consumer action** until a plugin opts in. `fxme::ScalableEditor`
is an `AudioProcessorEditor` base that draws the whole editor at a user size
(50 to 200 %), saved as `guiScale` (a percentage) in the plugin's own
`ApplicationProperties`, so one value per plugin for every instance. A change
applies at once to every open editor of the plugin. `fxme::GuiScaleCombo` is
the selector for the options panel (50 to 200 %, in steps of 10).

It is a scale transform on the editor, applied through JUCE's own
`AudioProcessorEditor::setScaleFactor`: the class overrides it to multiply the
host's factor (CLAP, JUCE hosts) by the user's, so JUCE's assertion that nobody
else transforms the editor still holds. The layout keeps its own coordinates
(`setSize`, `setResizeLimits`, `resized()` are unchanged); every wrapper sizes
the host window through the transform. Do not call `setTransform` on such an
editor.

To opt in: derive the editor from `fxme::ScalableEditor` instead of
`juce::AudioProcessorEditor`, and construct it with `(processor, appProperties())`.
Then either put a `fxme::GuiScaleCombo { appProperties() }` in the gear's own
panel, or, for a plugin with no panel, park a `fxme::GuiScaleGearButton
{ appProperties() }` in the top bar: it opens `fxme::GuiScalePanel`, a callout
holding only the GUI size.

Also new, alongside: `presets/PluginSettings.h`, `fxme::pluginSettings
("MyPlugin")`, the machine-wide settings file the hand-written `AppSettings.h`
files all repeat (Linux folder trap included); one per plugin binary. And
`GearButton::getAccent()`.

Done: Camshaft, Mechanodd and SpectralDede (combo in their panels); ModalDish,
Dynette, TeAr, Mango, StairwellToHeaven, FxmeNet and the 19 FxmeFX plugins (gear in the top bar; in FxmeFX through
`fxmefx::TopBar::setSettings()` and `Common/AppSettings.h`). FxmeNet also
rebuilds a hosted plugin's native editor when the scale changes (a native
window does not follow an ancestor's transform).

## New: `dsp/Vocoder.h` (core) (2026-12-17)

Additive, **no consumer action**. A channel vocoder in the frequency domain, on
`fxme::RealFft` (WDL): `fxme::VocoderEngine` holds the FFT, the windows and the
working buffers for one thread, `fxme::Vocoder` one vocoder's state, so a synth
can run one per voice. Any number of mono modulators, each with its depth; a mono
or stereo carrier; 4 to 64 bands, formant shift, `flatten` (removes the carrier's
own colour), attack and release. Given the pitches, the envelopes have no holes
between the harmonics of high notes. Asymmetric windows give a choice of latency
(`VocoderEngine::Latency`: 21, 11 or 5 ms, half the latency for twice the work).
The output is delayed by `getLatencySamples()` at every depth. First user:
Camshaft's timing belt. Test: `core/tests/CoreVocoderTests.cpp`.

## New: `neural/LatentModel.h`, `neural/LatentCodec.h` (core) (2026-12-16)

Additive, **no consumer action**. `fxme::neural::LatentCodec` plays
convolutional audio autoencoders (RAVE v1, BRAVE) hop by hop, encoder and
decoder separately, noise generator included, from a `.fxlatent` file
(`LatentModel::parse`). No
dependency and no allocation while playing, so it is in core and not in the
optional `FxmeNeural` target (the amp models), although both use the include
path `<FxmeTools/neural/...>`. First user: BTrave, whose `training/convert.py`
writes the files. Test: `core/tests/CoreLatentCodecTests.cpp`.

## New: `util/LatestValue.h` (core) (2026-11-29)

Additive, **no consumer action**. `fxme::LatestValue<T>`: a wait-free triple
buffer handing the latest value of a trivially copyable `T` from one thread to
another (`write` on one side, `read` on the other: true when a value was
written since the last read, never a torn mix of two writes). For snapshots of
audio-thread state that an editor redraws at its own rate. First user:
VocalSynth (vocal-tract contours, audio thread to the tract view). Test:
`core/tests/CoreLatestValueTests.cpp` (two threads, 500 000 writes).

## FxmeNet telemetry: stereo taps and blocks of floats (2026-12-09)

Additive. **No consumer action.** Two kinds of telemetry channel, for plugins whose
editor shows more than meters (first user: Camshaft).

- `TelemetryRegistry::addTap (name, StereoTap&)`: a stereo scope or vectorscope,
  streamed frame by frame as the other taps are (left, then right, at most
  `maxTapSamplesPerFrame` frames a tick). `StereoTap` gained the remote-metering pair
  `setEnabled` / `isEnabled` (the source's registry enables it while its editor shows;
  **enabled from the start**, so a plugin that does not use FxmeNet sees no change)
  and `readSince (from, destL, destR, maxCount)`.
- `TelemetryRegistry::addBlock (name, count, read, write)`: `count` floats (at most
  `maxBlockFloats`, 16384) in one channel; `read (float* dest)` fills them on the
  source, `write (const float* src)` stores them on the mirror. Each channel costs
  a 12-byte header in every frame, so a display with a thousand values
  (Camshaft's voice ranges, curve playheads, modulated knob values) goes as one
  block, not a thousand scalars.
- `ChannelKind::stereoTap = 6`, `block = 7`; same codec version: a reader skips a
  kind it does not know, as before. A stereo tap costs 8 bytes a frame (a mono
  signal too: the same samples go twice), 384 kB a second at 48 kHz for each
  tap: register only what the editor shows.
- Tests: `core/tests/CoreNetTelemetryTests.cpp` (StereoTap, Block).

## `tests/`: doctest 2.5.3 (2026-11-28)

Only for a project that builds FxmeTools' own tests (`add_subdirectory
(${FXMETOOLS_DIR}/tests ...)`, TeAr alone, with `TEAR_BUILD_TESTS`): doctest
is fetched at `v2.5.3` instead of `v2.4.11`, whose
`cmake_minimum_required(VERSION 3.0)` CMake 4 refuses to configure. Same
`doctest::doctest` target and header layout; `FxmeToolsTests` and TeAr's
`TeArStateTests` pass unchanged. TeAr gets it when its FxmeTools pin moves
past this commit; until then, `-DCMAKE_POLICY_VERSION_MINIMUM=3.5` works
around it.

## FxmeNet ABI 2: events from the mirror to the source (2026-11-27)

Additive. **No consumer action** for a plugin that has nothing to send.
`net/NetAbi.h`: `abiVersion` is 2; `INetPlugin` gains `readEvents` (mirror)
and `writeEvents` (source), appended after `getStateChangeCount`. A host
calls them only when `getAbiVersion() >= 2`, so plugins built against
version 1 keep working. `net/NetBridge.h`: `postEvent (data, size)` queues
an event in a mirror (false elsewhere: act locally), `onEvent` receives it
on the source, on a host thread. For editor actions that are neither
parameters nor state, such as a click striking ModalDish's plate. See
`doc/fxmenet-howto.md`, section 3.

A plugin rebuilt against this version is not affected otherwise: its
vtable gains two entries at the end.

## `melody::ParameterInfo::help` (2026-11-20)

- A sentence or two on what a maker's setting does, for a window's tooltip; `phrase` fills it for
  each of its settings. Added at the end of the struct: brace initializers that stop before it compile
  unchanged. Otomatotamoto's melody window and `tear` show it.

## Pattern language: `< … >`, the chord's own tones (2026-11-21)

- Syntax 3: digits between `<` and `>` count the host's chord, from its root (`<1 2 3 4>`: root,
  its next tone…; past the last, an octave up). `+` `-` cycle within the tones, `?` draws among them.
  Balanced, not nested; errors `'<' without its '>'`, `'>' without its '<'`, `'<' inside '<…>'`.
- `ScaleKind::Tones` (new), `Context::toneCount` (new, 0 by default). **A host that leaves
  `toneCount` at 0 (TeAr) gets `ScaleKind::Chord` notes: the brackets are ignored**, nothing to change.
- Otomatotamoto gives the tones (its `/oto/harmony/chord`); its `doc/pattern-language.md` §6.3.

## New: `Arpeggiator::setLinks (bool)` (2026-11-16)

Additive. Links `~` and `^` play by default, as before. `setLinks (false)` ignores them: `1~3`
plays as `1 3`, two attacks, with or without MPE. For a host whose MPE is optional: without
MPE, overlapping notes only blur a polyphonic synth. Real time: allocates nothing; change it
between blocks, after `turnOff()`. Test: "links off: …" in `CoreArpeggiatorTests.cpp`.

- TeAr: uses it (links play only with its MPE option on), `doc/mpe-plan.md`.

---

## New: `midi/MelodyMaker.h`, melody makers that write pattern-language texts (2026-11-11)

Additive. `fxme::melody`: a `Maker` gets a `Context` (the chords of one cycle: dates, chord scales from each chord's root, chord tones as degrees, roots), a set of `Values` by parameter id and a seed, and returns a `Melody`, one pattern-language text per bar (`byBar()`: `m8 [bar | bar…]`; `flat()`: one long pass). `find (id)`, `all()`; the first maker is `phrase` (form, rhythm by metric weight, pitches by range, proximity and contour, approach notes, the best of twelve candidates). Each maker declares its parameters (`ParameterInfo`), for a host's knobs. `phrase` writes velocities (`dynamics`: a `V` level per bar, `v` on the notes that differ) and, with `passing`, passing tones in the context's key scale (`Context::key`, between double quotes). Header-only, C++17, not real-time.

Design: Otomatotamoto's `doc/melody-generator.md`. Tests: `CoreMelodyMakerTests.cpp`.

- Otomatotamoto: done (the conductor's melodies, `oto-melody`). Pin FxmeTools in its `cmake/FxmeToolsCore.cmake` once this is committed.
- TeAr: nothing to do. A "Generate" button could call a maker with an empty context (one chord) and write `flat()` into a pattern.

---

## New: `midi/Mpe.h`, `midi/HeldNotes.h`, `midi/PassNotes.h`; `Arpeggiator` plays through them (2026-11-09)

Additive, with one thing to do for a host of `Arpeggiator` that turns on MPE. Moved from Otomatotamoto so that every player of pattern passes shares them:

- `fxme::MpeOut`, `fxme::MpeIn`: MPE both ways. The output is any object with `noteOn (time, channel, note, velocity)`, `noteOff (time, channel, note)`, `pitchBend (time, channel, value)`, `controller (time, channel, number, value)`, channels 0-based.
- `fxme::HeldNotes`: a source's sounding notes, their ends, links `~` and `^`.
- `pattern::playEvent`, `pattern::tiedBeats`: one event of a pass through `HeldNotes`, for any clock.
- `Arpeggiator::setMpeOut (MpeOut*)`, off (`nullptr`) by default. Its notes go through `HeldNotes` on a beat clock of its step boundaries; the golden recordings are unchanged. It now plays links: with MPE, glides by bend; without, overlapping notes.
- `ArpMidiEvent` gained `kind` (`Note`, `PitchBend`, `Controller`) and `value`. **Without `setMpeOut`, every event stays a `Note`.**

Tests: `CoreMpeTests.cpp`, "with MPE: …" in `CoreArpeggiatorTests.cpp`.

- TeAr: nothing to do until it wants MPE: `doc/mpe-plan.md` in TeAr. A host that turns it on must read `kind`.
- Camshaft: `fxme::MpeIn` when it wants MPE: `doc/mpe-plan.md` in Camshaft.
- Otomatotamoto: done; `tear` no longer uses `Arpeggiator`.

---

## Pattern language: `~` and `^` are links between two steps (2026-11-07)

**Breaking for a host that read `Event::glide`** (none did: no player played it).
In syntax 3, `~` (glide) and `^` (legato) are written **between** two steps, not as
prefixes: `3~5`, `3^5`, `3___~__4`. The step written just before the sign is where a
glide starts; the next sound is not attacked. `Event::glide` is replaced by
`Event::link` (`None`, `Glide`, `Legato`), `Event::linkStart` (beats from the
event's onset to where the move starts) and `Event::linkAcrossRest` (a rest lies
between: players of notes drop the link, players of values still glide).
`Info::legato` says a text has `^`. Errors: a sign with no step before it, after a
prefix, two in a row; a sign at the end of the text is ignored with a warning (no
link across passes). Syntax 2 is unchanged (the signs stay ignored characters).
Design: Otomatotamoto's `doc/archive/melody-generator-discussion.md` §11. Tests: "links: …".

- TeAr: nothing breaks. `fxme::Arpeggiator` plays links since 2026-11-09 (above).
- Otomatotamoto: done (the `steps`, `player` and `tear` sources; the clip carries the link).

---

## New: `presets/EmbeddedData.h`; FxmeNeural: CPU check, size class, per-platform `FXME_NEURAL_ARCH` (2026-11-10)

Additive.

- `fxme::EmbeddedData` (JUCE module, beside `EmbeddedAudio` and
  `EmbeddedImage`): any file's bytes in a state tree (`embed`, `embedFile`,
  `read`, `hasEmbedded`, `getEmbeddedName`, `getStoredSize`,
  `removeEmbedded`), deflated and Base64, exact round trip; or on an element
  of the caller's (`writeEntry` / `readEntry`, e.g. a module preset's
  `<Extra>`). First user: FxmeNeuralAmp, which keeps its model this way.
- `ModelInfo::sizeClass` ("Nano", "Feather", "Lite", "Standard", "A2",
  "LSTM 1x16"...) and `cpuClass()` (light, medium, heavy), from the config.
- `ModelLoader::isCpuSupported()`: with `FXME_NEURAL_ARCH` set on x86, a
  CPU without AVX2 / FMA gets `load()` refusing every model with a message,
  instead of an illegal instruction.
- `FXME_NEURAL_ARCH` per platform: `-march` on Linux x86, `/arch:AVX2` on
  MSVC, only the `x86_64` slice of a macOS universal build
  (`-Xarch_x86_64`); ignored on ARM.
- macOS: FxmeNeural raises its consumer to 10.15 (NeuralAudio uses
  `std::filesystem`), whatever `CMAKE_OSX_DEPLOYMENT_TARGET` says.

- FxmeFX: FxmeNeuralAmp uses all of it (`fxmefx_attach_neural`, which
  defaults `FXME_NEURAL_ARCH` to `x86-64-v3`).

---

## New: `FxmeNeural`, neural amp models (optional target) (2026-11-09)

Additive, and invisible to anyone who does not ask for it: a new, optional,
JUCE-free target beside FxmeCore, `neural/` (include root, same spelling
`<FxmeTools/neural/...>`), added by `fxmetools_attach_neural (<target>)`.
It plays NAM models (`.nam`: WaveNet A1 and A2, LSTM) and Keras models
(`.json`, through RTNeural), on NeuralAudio (MIT), pinned by the consumer:
`fxme_dependency (NeuralAudio https://github.com/odoare/NeuralAudio <sha> SIBLING NeuralAudio)`
(our fork of mikeoliphant/NeuralAudio, until the fix below is merged upstream)
(else a sibling clone, else the pin in `neural/CMakeLists.txt`).

- `fxme::neural::ModelData` (the file's bytes and name, kept in a session as
  they are), `ModelInfo` (metadata: name, gear, rate, loudness, input level).
- `ModelLoader::readInfo`, `ModelLoader::load (data, hostRate, maxBlock)`
  (not real time: 0.1 to 10 ms) returning a `PreparedModel` or an error;
  `makeDry`, `nominalLatency (hostRate)`.
- `NeuralAmpEngine` (mono): `prepare`, `install (model)` from any non-audio
  thread (lock-free; pre-roll, then a 20 ms crossfade, no click),
  `unload`, `collectGarbage` (retired models are freed off the audio
  thread), calibration (input level in dBu, output loudness to -18 dB),
  `process` (no allocation, no free, no lock; NaN-proof).
- The model always runs at the rate it was trained at, inside
  `fxme::ResamplingContainer`; the latency is the same for every model at a
  host rate (0 at 48 kHz, 139 samples at 44.1 kHz, 275 at 96 kHz).
- `FXME_NEURAL_ARCH` (cache): the networks' instruction set. Empty (the
  compiler's default) runs everywhere; `x86-64-v3` (AVX2, FMA) halves the
  WaveNets' cost and needs a CPU from 2013 on.

Tests: `neural/tests/CoreNeuralTests.cpp` (on NAM Core's MIT example models,
read in place; `FXME_NAM_MODELS=<dir>` adds local models to the bench).

**Needs a NeuralAudio fix** (odoare/NeuralAudio `2aeff04`, branch `fxme-no-audio-alloc`, the pin in `neural/CMakeLists.txt`):
upstream (`b98dfbd`, 2026-10-09) its WaveNets allocate on every block
(Eigen temporaries). The test fails without the fix. It lives in our fork,
odoare/NeuralAudio, branch `fxme-no-audio-alloc`, proposed upstream once
FxmeNeuralAmp's first version is done; pin a commit of that branch.

- FxmeFX: phase 3 of the neural plan (FxmeNeuralAmp, `release-notes/v0.6.0.md`).
- Otomato, Camshaft, Mechanodd: nothing until they want it.

---

## New: `dsp/Resampler.h` (core) (2026-11-09)

Additive. JUCE-free sample-rate conversion, no allocation after `prepare()`:

- `fxme::Resampler`: one direction, streaming, any ratio (rational or not):
  `process (in, numIn, out)` returns the outputs completed; each output is
  the input band-limited and read at exactly its own time. Polyphase
  windowed sinc (Kaiser, beta 9, 64 zero crossings, cutoff 0.952 of the
  lower Nyquist, 256 phases linearly interpolated), vectorised without
  fast-math.
- `fxme::ResamplingContainer`: the round trip around a process that must
  run at a fixed rate: `process (io, n, inner)` calls `inner (in, out, m)`
  at the inner rate and returns exactly `n` host samples, delayed by
  `getLatencySamples()`, an exact integer (so a dry / wet mix lines up to
  the sample). A pass-through with no latency at equal rates.

Measured (`core/tests/CoreResamplerTests.cpp`): round trip error -100 dB,
flat to 20 kHz at 44.1 kHz, aliasing under -100 dB, any block sizes, the
round trip around 48 kHz 0.3 to 0.55 % of one core at 44.1 kHz and 1 to 2 %
at 192 kHz; latency 139 samples at 44.1 kHz, 275 at 96 kHz.

First user: FxmeNeuralAmp (`doc/neural-plan.md`), where the model always
runs at its own rate. Usable anywhere a fixed-rate kernel meets a host.

## New: `dsp/TankReverb.h`, `dsp/EarlyReflections.h` (core) (2026-11-06)

Additive. The two halves of an algorithmic reverb, for StairwellToHeaven:

- `fxme::TankReverb`: Dattorro's figure-eight tank, every line a
  `ModDelayLine` (Size glides). Calibrated decay: each branch's loss is the
  gain its length needs for RT60, made frequency dependent by two
  first-order shelves (bass multiplier below the crossover, hfRatio above
  the damping frequency), stable for any setting; `rt60At (settings, hz,
  sampleRate)` gives the decay at any frequency for a display. Modulation
  (quadrature sine plus seeded drift), Freeze (losses ramped to unity, input
  muted, a soft limit as safety net), Shimmer (`SplicePitchShifter` in the
  loop, gain scaled by the loop's headroom), with an optional second voice
  (`shimmer2`, `shimmerSemitones2`) sharing that headroom. `Settings` + `Voicing` (the
  diffusion coefficients and input band-limit a mode chooses). About 5 % of
  a core at 48 kHz. Measured T30 within 1 to 12 % of the setting.
- `fxme::EarlyReflections`: eight taps (time, gain, equal-power pan, a
  low-pass per tap), four patterns (room, hall, plate, stairwell: a
  regular flutter), a time scale; `getTaps (pattern)` for drawing them.

Tests: `core/tests/CoreReverbTests.cpp`.

## New: `dsp/TapeHysteresis.h`, `dsp/TapeEq.h` (core) (2026-11-06)

Additive. The magnetic and equalisation stages of a tape machine, for
FxmeFX's Tape and a later tape delay:

- `fxme::TapeHysteresis`: the Jiles-Atherton magnetisation model in
  normalised units (Ms = 1, a = 1/3), one RK4 step per sample with the alpha
  transform (0.9) for dH/dt. `process (h)` returns M. Run it oversampled.
  `paramsFor (TapeType, bias01)` maps a tape type (modern, vintage, high
  output) and a bias (0.5 calibrated) to its c, k and alpha;
  `headroomDb (type)` and `hissOffsetDb (type)` give each type's level
  offsets, and `approxGain (params)` the gain near the reference level
  (within 0.15 dB of the model over paramsFor's range) for normalising the
  output. About 4 % of a core for stereo at 48 kHz, 2x oversampled.
- `fxme::tape` (TapeEq.h): `Speed` (7.5, 15, 30 ips), `EqStandard` (NAB,
  IEC) and their time constants; `EmphasisFilter`, the record pre-emphasis
  or its exact inverse, the playback de-emphasis (bilinear from the same
  prototype, so the pair cancels to rounding); `headLossDb` /
  `headLossCutoffHz`, the playback head's gap and spacing loss and its -3 dB
  point; `headBumpFor`, the head bump's bell, dip and low roll-off per speed.

Tests: `core/tests/CoreTapeTests.cpp`. First user: FxmeFX's Tape.

## `dsp/BitCrusher.h`, `dsp/Downsampler.h` (core): quantizer laws, dither, jitter (2026-11-06)

Additive; the defaults behave exactly as before.

- `BitCrusher::setMode (Mode)`: `midTread` (the default, the old rounding),
  `midRise` (levels at odd half steps: silence toggles at +-half a step) or
  `muLaw` (mu = 255 companding around a mid-tread quantizer: fine steps near
  0, coarse near full scale). `getStep()` gives the step, and
  `processSample (x, dither)` adds `dither` steps before rounding, in the
  quantizer's domain; the caller draws the noise.
- `Downsampler::setJitter (amount, seed)`: each hold's length is the factor
  times a random amount within +-amount (0..1), drawn at each latch through
  `fxme::detrand` on the seed and a latch counter, so instances with the same
  seed hold in lockstep and `reset()` replays the sequence. 0 (the default)
  is the old fixed hold. Downsampler.h now includes DeterministicRandom.h.

Tests: `core/tests/CoreCrusherTests.cpp`. First user: FxmeFX's Crusher.
Dede uses both classes with their defaults: nothing changes for it.

## New: `dsp/GateStateMachine.h` (core) (2026-11-06)

Additive. `fxme::GateStateMachine`, the open / hold / closed logic of a
noise gate, apart from its ballistics and its gain law: an open threshold, a
close threshold `hysteresisDb` under it (so a decaying note does not make
the gate chatter), and a hold time that rides over the dips between peaks.
Fed a level in dB per sample (`process (levelDb)`), it returns the state;
`isOpen()` is true in hold too. What the caller does with the state (0 dB
unless closed, an expander curve, a ducker's inverse) is its own business.
Tests: `core/tests/CoreGateTests.cpp`.

First user: FxmeFX's Gate. Nothing to do elsewhere.

## New: `dsp/Sanitise.h` (core): `sanitiseSample`, `isOutOfBounds` (2026-11-05)

Additive. Two inline functions that keep NaN and infinities out of a
recursive path (a feedback loop, a delay line fed back into itself, an IIR
filter's state), where one stray sample from upstream otherwise stays for
good and the effect outputs NaN from then on:

- `fxme::sanitiseSample (x, limit)`: x clamped to +-limit, NaN and
  infinities to 0. For what enters the loop. Note that `juce::jlimit` and
  `std::clamp` alone let a NaN through (every comparison with it is false).
- `fxme::isOutOfBounds (x, limit)`: true for |x| > limit, NaN or infinity.
  For a state that went bad anyway; the caller clears it.
- `fxme::sanitiseBlock (data, numChannels, numSamples, limit)`: the first on
  a whole block, in place, and `fxme::kMainPathLimit` (1000, +60 dBFS), a
  limit for a main signal path that changes nothing but NaN and infinities.
  For an effect whose main path itself holds state (filters, level
  detectors, an FFT): cleaning its input is then the whole fix.

First users: all of FxmeFX's effects with state (StereoDelay, Flanger,
Phaser, Chorus, Equalizer, Tube, Oct, Compressor, Transient, Freeze, Cab,
ConvolReverb). Any project with a feedback path or a filter on its main
path may want them; nothing has to change otherwise.

## New: `FxmeSlider::setLogarithmic` (2026-11-05)

Additive. `setLogarithmic (true)` gives a slider logarithmic travel (equal
movements, equal ratios), for frequency knobs: over 20 Hz to 20 kHz, 200 Hz
sits a third of the way along and 2 kHz two thirds, where a linear knob put
everything below 2 kHz in its first tenth.

Only the slider's travel changes. The parameter (its range, values,
automation and host display) is untouched, so turning it on in a shipped
plugin changes nothing in sessions or automation. Works before or after
`setAttachment` (which re-applies it over the range the attachment sets); a
later `setRange` makes the slider linear again. Ignored for a range that is
not positive. The range's interval is kept.

## New: console fader style, `GainReductionMeter`, `LfoPhaseDisplay`; darker panel background (2026-11-04)

Additive, apart from the background. A visual refresh of the FxmeFX dynamics
and modulation panels, tried on Compressor and Chorus first.

- **Visible in every consumer:** `paintComponentBackground` is darker (base
  0x121212 instead of 0x181818, accent mixed in at 12 % and 4 % instead of
  14 % and 5 %). No code change; a plugin picking this up looks slightly
  darker, which is the intent (one family).

- `FxmeLookAndFeel::LinearStyle::console` (or a slider's `"linearStyle"`
  property set to `"console"`): a `LinearVertical` slider drawn as a desk
  fader, a thin recessed slot, a scale in the slider's units on the left
  (ticks in a 1-2-3-5-6 series spaced to fit the height, the origin always
  among them, or the `"scaleTicks"` property, an array of values), a ribbed
  cap crossed by the thumb colour, the value under it with `showLabel`. The
  cap's body is `rotarySliderFillColourId` brightened: set that to a dark
  grey (0xff2b2b2b). A `LinearHorizontal` slider in this style is the same on
  its side: the scale under the slot when the slider is at least 38 px tall
  (ticks only below that), the value on the right. `consoleGeometry (bounds,
  showLabel, vertical)` gives the parts; `FaderGeometry` gained a `scale`
  rectangle (zero in the other styles).
- `components/GainReductionMeter.h`: a dynamics stage's gain as LED
  segments lit from 0 dB (-30 to 0 for a compressor, or a range across 0 for
  a cut-and-boost stage), a held peak segment and value, a dB scale.
  Push-style (`setValue`), no timer, repaints only on change, `setActive`
  greys it. Replaces `VuMeterComponent` as a gain-reduction display, whose
  bar filled from the bottom and so read backwards for a reduction.
- `components/LfoPhaseDisplay.h`: one cycle of an `fxme::Lfo` shape with a
  dot per reader (offset in cycles, label, secondary for extra voices), the
  master phase pushed with `setPhase`, a caption (the rate). For the
  chorus, flanger and phaser, whose voices read one `ModLfo` at offsets.

---

## Several live signals on one plot: `WaveformDisplay::setTaps`, `SpectrogramDisplay::addTrace` (2026-11-04)

Additive. **No consumer action.** For Vibe, which shows two microphones either
alone, overlaid or stacked.

- `WaveformDisplay::setTaps (std::vector<WaveformTap*>)`: realtime monitoring of
  several taps on one plot, tap i drawn as channel i (`setChannelColours`,
  `setChannelNames` and the legend apply). The first tap sets the sample rate
  and the history length. `setTap (t)` is now `setTaps ({ t })`, unchanged in
  behaviour.
- `SpectrogramDisplay::addTrace (tap, colour)` / `clearTraces()`: several taps
  in one image, each in its own hue, the hues added per pixel, every column
  normalised to the loudest bin of all traces. `setTap()` / `setColour()` keep
  their single-trace meaning, and one trace renders exactly as before.
- `SpectrogramDisplay::setFrequencyZoom (zoom)` / `getFrequencyZoom()`: the
  image spans 0 Hz to Nyquist / zoom (1 to 64); changing it blanks the image.

---

## New: `SpectrogramDisplay` (2026-11-03)

Additive. **No consumer action.** `components/SpectrogramDisplay.h`, in the
umbrella header: a scrolling spectrogram over an `fxme::SpectrumTap`, ported
from FxmeJuceTools' `SpectrogramComponent` (same look: one hue, brightness =
magnitude normalised per column, skewed frequency axis, vertical drag for the
contrast). Differences from the original: it reads a tap instead of its own
FIFO (one tap can feed both it and a `SpectrumDisplay`), it uses a Hann
window, and it uses `RealFft` from core rather than JUCE's FFT. Written for
Vibe, which drops its FxmeJuceTools dependency with it.

---

## New: FxmeNet telemetry (`net/`); remote-metering additions to `VuMeter`, `SpectrumTap`, `WaveformTap` (2026-11-02)

Additive. **No consumer action.** Groundwork for FxmeNet (DSP on a LAN server,
the plugin's own editor in the DAW with live meters; see the FxmeNet repo's
`plan.md`).

New in core (`LGPL-3.0-or-later`):

- `net/TelemetryCodec.h`: the little-endian frame and schema format, `idOf()`
  (FNV-1a of a channel name), `ByteWriter` / `ByteReader`.
- `net/TelemetryRegistry.h`: what a processor declares its editor reads
  (`addMeter`, `addValue`, `addScalar`, `addPeak`, `addTap` for both tap
  kinds); `serialise()` on the source side, `apply()` on the mirror side,
  `scalar()` / `takePeak()` for computed and read-and-reset getters.
- `net/NetAbi.h`: `INetPlugin`, the plain-types interface a host reaches
  through the plugin's VST3 component (`netPluginIid`), `Role`;
  `queryNetPlugin (vst3Unknown)` for hosts, which needs no VST3 SDK headers
  (`INetPlugin` derives from `UnknownCompatible`, FUnknown's three methods).
- `doc/fxmenet-howto.md`: how to make a plugin FxmeNet-aware.

New in the module: `net/NetBridge.h`, header-only, depends only on
`juce_audio_processors` and FxmeCore, not in the umbrella header (include it
explicitly). A processor owns one and returns it from
`getVST3ClientExtensions()`.

Added to existing core headers, nothing changed in what was there:

- `VuMeter`: `getRmsGain()`, `getPeakGain()` (linear), `takeMaxGain()`
  (returns and resets the held max), `setLevels (rms, peak)`, `raiseMax (gain)`.
- `SpectrumTap`: `getTotalPushed()` (a monotonic counter, as `WaveformTap`
  already had) and `readSince (from&, dest, maxCount)`. One more atomic per
  tap; `push()` does one more relaxed load and release store.
- `WaveformTap`: `readSince (from&, dest, maxCount)`.

Tests: `core/tests/CoreNetTelemetryTests.cpp` (`FxmeCoreNetTelemetryTests`);
the three `net/` headers are in the header self-containment test.

---

## Pattern language: `p0` never plays and draws nothing in syntax 3 (2026-10-31)

`Realizer::roll` returns false for `p0` without taking a draw, in syntax 3 only. Before,
`p0` also never played but consumed a draw, shifting the draws of the steps after it.
A syntax-3 text that holds `p0` and random steps after it now draws them differently
(once); syntax 2 (TeAr's old presets and projects) is unchanged. Why: Otomatotamoto's
`steps` switches a cell off by writing `p0` before it, and that must not reshuffle the
rest of the pattern. Test: "syntax 3: p0 never plays and draws nothing".

- TeAr: nothing to do (its factory presets have no `p0`).
- Otomatotamoto: nothing to do.

---

## `fxme::Arpeggiator` becomes a player of the pattern language's passes (2026-10-29)

**No breaking change for TeAr (syntax 2 stays the default); breaking for a class
deriving from `Arpeggiator` that touched `scopeStack` / `probGroupStack` (Otomatotamoto's
`Tear::Engine::reserveStacks()`): those protected members are gone.** Inside, the text is
compiled to a `pattern::Program`; the engine realizes one `Pass` at a time and plays its
events (onset, length in beats; several notes at once for chords, note-offs scheduled,
a gate releases inside the step). The old interpreter (`getNext`, cursor, scope stacks) is
removed. Every older public function keeps its meaning; `core/tests/ArpeggiatorGolden.h`
records the old engine's output on 87 deterministic cases (the compiler tests' 37 syntax-2
patterns, the engine's own, the three chord methods, octave wrap, sync to a host position)
and the engine plays them identically (sample offsets, velocities, `getCurrentStepIndex()`).

New API:

- `setPatternSyntax (int)` / `getPatternSyntax()`: 2 (default, TeAr's) or 3. Changing it
  compiles the current text again (and restarts the pattern).
- `setPattern (text)` compiles (allocates: not for the audio thread any more). A text that
  does not compile keeps the previous program playing; `getPattern()` returns the new text
  anyway. `const std::vector<pattern::Diagnostic>& getDiagnostics() const` says why.
- `std::shared_ptr<const pattern::Program> setProgram (std::shared_ptr<const pattern::Program>)`:
  plays a program compiled elsewhere, from its start, taking its syntax and `defaultStepBeats`
  from it. Allocation-free and free-free on the audio thread once `reservePass (program->info())`
  was called (non real-time) for it. The previous program is **returned**, not released: the host
  keeps it and drops it on its own thread. `getProgram()`; `setExpressions (pattern::Expressions*)`
  for `'...'` values in `setPattern()`'s compiler.
- `std::pair<int,int> getCurrentStepSource() const`: the character range of the step that played
  last ({-1,-1} before any). `bool hasFixedLength() const` from the program's `Info`.
- `pattern::Program::options()` (the syntax and default step a program was compiled with).
- `setSeed (s)`: pass k draws from `mix (s ^ mix (k))` and the pass count restarts, so a host
  that reseeds gets identical passes. Without a call the base seed is random per instance and
  is kept by `reset()` (each restart draws differently).

What is kept as it was, and why, for syntax 2: `numSteps()`, `getPatternIndexForStep()`,
`getStepForPatternIndex()` and `getCurrentStepIndex()` count the text's musical steps (a step inside
a probability fallback group reports the group's; the existing tests pin this), so TeAr's highlight
is untouched. Syntax 3 counts the steps of the pass being played. `setOctave()` and the pattern's
`O`/`V` carry over passes in syntax 2 only (syntax 3 resets them at each pass). Hits (`x`) and glides
(`~`) play no note here. At most 32 notes sound at once; chord method 1 keeps cycling `+` / `-` in the
chord's 7 degree slots as before.

---

## New `midi/PatternLanguage.h` (+ `PatternLanguageImpl.h`): the pattern-language compiler and realizer (2026-10-29)

**No breaking change; nothing to do for existing projects.** A new header-only
component in core (no JUCE, C++17, no dependency): `fxme::pattern::compile (text,
options)` turns TeAr's pattern text into a `Program` (syntax 2, TeAr's, or syntax 3,
Otomatotamoto's `doc/pattern-language.md`: chords, `m` note values, generators,
repeats, variations by pass, gates, glides, `'...'` expressions), with diagnostics
and positions; `Program::realize (context, pass, carry)` gives one pass as timed
events (beats, scale degrees, octaves, velocities 0..1) without allocating once the
`Pass` was reserved with `info()`. Draws are `draw (seed, k)` (splitmix64), in the
order documented at the top of `PatternLanguageImpl.h`. `fxme::Arpeggiator` is not
touched yet: it will become a player of these passes in a later change, keeping its
API. Tests: `FxmeCorePatternLanguageTests`, including a step-by-step equivalence with
`fxme::Arpeggiator` on 37 syntax-2 patterns.

---

## `midi/Arpeggiator.h` moves to core: no JUCE, new output type; `setSeed`, `setOctaveWrap`, `Chord::setDegreesDirect` (2026-10-27)

**Breaking for the one consumer, TeAr: done in the same change.** The include
spelling `<FxmeTools/midi/Arpeggiator.h>` is unchanged.

`fxme::Arpeggiator` moved from the module to `core/FxmeTools/midi/`
(licence now LGPL like the rest of core; it was AGPL/commercial only because of
JUCE). What changed for a caller:

- **Output.** `processBlock (numSamples, channel)`, `reset (channel, ppq)` and
  `turnOff (channel)` return `fxme::ArrayView<fxme::ArpMidiEvent>` instead of a
  `const juce::MidiBuffer&`. `ArpMidiEvent { int sample, channel, note,
  velocity; bool noteOn; }`; a note-off has `noteOn == false` and velocity 0.
  Same lifetime rule: valid until the next call to one of the three. Convert
  with a loop (`juce::MidiMessage::noteOn (e.channel, e.note, (juce::uint8) e.velocity)`
  at `e.sample`). A note outside 0..127 (after octave, sharp/flat) is no longer
  emitted, and not remembered as the last played note.
- **Strings.** Patterns are `std::string`: `getPattern()` returns
  `const std::string&`; `makeEuclidianPattern` and `migratePatternV1toV2`
  return `std::string`; `setPattern`, `setPlayNoteOffMode`,
  `patternHasFixedLength`, `migratePatternV1toV2` and the constructor take
  `fxme::StringRef` (a `juce::String` still converts implicitly).
- **Position.** `syncToPlayHead (double ppqPosition)` replaces the
  `CurrentPositionInfo` overload; `reset (channel, double ppqPosition = -1.0)`
  replaces the `Optional<CurrentPositionInfo>` (negative = none).
- `makeRandomPattern (Random& r = systemRandom())`: a seeded `fxme::Random`
  makes a pattern reproducible.
- **New: `setSeed (std::int64_t)`.** Every random choice of a playing pattern
  (`?`, `pN`, `v?`, `o?`) now draws from the engine's own `fxme::Random`
  (seeded randomly at construction, as before: nothing changes unless a host
  calls `setSeed`). With a seed, the same calls give the same events.
- **New: `setOctaveWrap (bool)`**, default off. On, an explicit degree beyond
  the chord's size (`8` on a seven-note scale) is the degree `index % size` an
  octave higher per lap, instead of folding into the same octave. `+`, `-`, `?`
  stay cyclic.
- **New: `MidiTools::Chord::setDegreesDirect (ArrayView<int>)`**: degrees set as
  given (semitones from C, may exceed 11), name "Diatonic", no allocation once
  `ensureCapacity` was called. For hosts that build their own scales.
- `getRandomPresentDegree()` no longer allocates (it allocated a `juce::Array`
  on the audio thread). `Arpeggiator::prepareToPlay` reserves 512/8 events.
- Tests moved from `tests/test_arpeggiator.cpp` (JUCE console app) to
  `core/tests/CoreArpeggiatorTests.cpp` (doctest, fetched for that one target):
  `FxmeCoreArpeggiatorTests`. The remaining JUCE test target is registered with
  ctest as `FxmeToolsTests` (it was `ArpeggiatorTests`).

Checklist: **TeAr** done. Other projects still on an old FxmeTools pointer
(Dede, AmbiRR2, Localizer) do not use the engine; if one starts to, use the
new API.

---

## New: `midi/BlockOverrides.h`, Mango's override language made generic; `StringSequencer::setMaxSteps` (2026-10-20)

Additive. **Mango: done in the same change** (its `OverrideParser.h` is now a
thin layer over it). Nothing to do elsewhere.

- `core/FxmeTools/midi/BlockOverrides.h` (no JUCE, LGPL): the block override
  language of Mango (`key=value` per sequencer block, all-or-nothing, flat POD
  result for the audio thread), with the language described by the caller:
  `OverrideLanguage` lists the keys (each with optional symbols, Mango's
  vowels) and the named variables (with an optional voice digit,
  `mididur2`). `OverrideExpr::eval (source)` takes any object with
  `float variableValue (int variable, int voice) const`. Note-value constants
  (`s8`, `t16`, `d4`), absolute seconds (`1.5s`) and the `*N`, `/N`, `N*`
  forms are built in. Used by Mango and by Otomatotamoto's Mango agents,
  which add harmony and form variables of their own.
- `StringSequencer::setMaxSteps (n)` / `getMaxSteps()`: the window was
  hard-capped at 64 steps; 64 stays the default. A host whose pattern spans a
  longer musical length (a song-form cycle in sixteenths) raises it.
- Tests: `core/tests/CoreBlockOverridesTests.cpp`.

---

## New: `fxmetools_add_clap()`; JUCE 9 (2026-10-15)

CMake only, additive. **Nothing to do for a consumer that does not want CLAP.**

`cmake/FxmeTools.cmake` gains `fxmetools_add_clap(<target> ID <id> FEATURES
<feature>...)`, which adds `<target>_CLAP` (built by `<target>_All` too)
through free-audio/clap-juce-extensions. The consumer pins that repo itself:
`fxme_dependency(ClapJuceExtensions <url> <sha> SIBLING clap-juce-extensions)`
in its `cmake/Dependencies.cmake`, before including `FxmeTools.cmake`. Use
commit `7adee3a` or later: the last tag (0.26.0, 2022) predates JUCE 9 support.

CLAP IDs follow `com.fx-mechanics.<PRODUCT_NAME>` for every plugin, whatever
its `BUNDLE_ID`. They are permanent once released.

The library compiles unchanged against JUCE 9.0.4 (FxmeFX and Camshaft moved
to it) and still against 8.0.12. JUCE 9 on Linux needs `libxi-dev` and
`libegl-dev` at build time.

---

## `MultiModeFilter` formant: make-up gain follows the resonance (2026-10-11)

Behaviour change, audible. **Consumers using the formant type: check levels.**

The formant type lost most of a broadband signal's level (a 110 Hz sawtooth:
7 to 12 dB at resonance 0, 19 to 24 dB at 1, with the fixed x1.6 make-up). Its
make-up gain is now 4.5 x n^0.75, n = 1 + 6 x resonance (the band narrowing),
which keeps that sawtooth within about 4 dB of its input level at any vowel
and resonance. Formant patches are louder than before: 10 to 20 dB depending
on the resonance. Users: Camshaft only (MechanOdd and FxmeSampler were
searched: neither uses it). The file comment documents
the measurement. Pinned in `CoreSynthTests.cpp`.

---

## `FxmeLookAndFeel`: read-outs fitted instead of cut; `drawFittedText()` (2026-10-11)

Behaviour change, visual only. **No consumer action.**

The value inside a knob (both styles) and on a horizontal bar no longer ends in
"..." when it is too wide: the font shrinks to a floor (8 px, 7.5 px on a flat
knob), then the text drops what follows its first space (its unit), and only
then is it drawn at the floor across the whole control. The helper is public
and static: `drawFittedText (g, text, area, spill, maxSize, minSize, bold)`.

---

## New: `CurveAdsr::getSegmentPosition()` (2026-10-11)

Additive. **No consumer action.** Where the current segment (attack, decay or
release) has got to, 0 to 1, for a display (Camshaft's envelope shape view).

---

## New: flat knob style in `FxmeLookAndFeel`; `rotaryGeometry()` (2026-10-11)

Additive. **No consumer action** (the classic style stays the default).

- `setKnobStyle (KnobStyle::flat)` (or a slider's `"knobStyle"` property,
  `"flat"` / `"classic"`): a plain dark disc without the light rim, thicker
  arcs, a bold pointer mark near the rim, the value in the middle and a larger
  bold label, whose size stays the same however tall the knob (so a knob given
  more room grows, its label does not). The disc is the slider's
  `rotarySliderFillColourId`. Meant for small knobs that must stay readable.
  Camshaft uses it everywhere.
- `rotaryGeometry (bounds, showLabel, style)` and `styleFor (slider)`: where a
  knob sits (centre, radius, arc thickness, label area), for a component that
  draws over its knob instead of copying the look-and-feel's arithmetic.

---

## New: `CircularSpectrum`; `StereoLevelMeter::setHorizontal`; `VoiceAllocator::isSustainDown` (2026-10-10)

Additive. **No consumer action.**

- `components/CircularSpectrum.h`: a spectrum as a round gauge (radial bars
  over a 270 degree dial, log frequency, falling peaks, a tilt so music reads
  level), reading a `SpectrumTap` through `SpectrumAnalyzer`; it enables the
  tap while it exists and does nothing while hidden. Included by
  `FxmeTools.h`. Camshaft's dashboard uses it.
- `StereoLevelMeter::setHorizontal (true)`: the channels as two rows filling
  left to right, for a header (vertical stays the default).
- `VoiceAllocator::isSustainDown()`.

---

## Faster synth reading: paired reads, envelope, filters (2026-10-10)

Additive, plus two behaviour notes. **No consumer action.**

- `MipmappedBuffer::readPair()`, `readBlendedPair()`, `readPairScaled()`: both
  channels at once, the position arithmetic shared and the cubic as four
  weights shared by the channels (same result as two `read()` calls, to
  rounding). `levelForLog2Speed()`: `levelForSpeed()` from a logarithm the
  caller already has. `RangeLoop::readPair()`, `wrapStepPair()`,
  `quarterSine()`.
- **Behaviour:** `RangeLoop`'s equal-power crossfade uses `quarterSine()`, a
  polynomial within 4e-6 of `sin (pi / 2 x)`, instead of `sin` and `cos`.
- **Behaviour:** `CurveAdsr` advanced one sample at a time carries its
  exponential by multiplication (one `exp` per segment, time or curve change,
  instead of two per sample); its position in the segment is now a double, so
  a long segment ends on time (it could drift by a few percent in float).
  Pinned: a 10 s attack stays within 2e-5 of the closed form.
- `MultiModeFilter::hasParameters()` (can `setParameters()` be skipped) and
  `copySettingsFrom()` (a second channel set up from the first without
  computing the coefficients again); `TptSvf::copyCoefficientsFrom()`.

Camshaft uses all of it (about 30 % less CPU at the same sound).

---

## New: `BreakpointCurveEditor::setTimeGrid` (2026-10-10)

Additive. **No consumer action** (without a call, the editor draws its eighths
and shift snaps to sixteenths as before).

`setTimeGrid (step, majorStep, snap)`: vertical lines every `step` of normalised
time (stronger every `majorStep`) instead of the eighths, and with `snap` the
points dragged or added (double-click) land on the grid; alt held moves freely.
Shift snaps the time to that grid too when one is set, the value to sixteenths
as before. Camshaft gives it the beat grid of a curve whose duration is in
beats.

---

## New: back-and-forth sustain, host-timeline curve positions; curve editor markers above the plot (2026-10-10)

Additive. **No consumer action** (Camshaft is the only user of these classes).

- `CurveShape::sustainPingPong` (default false, so existing shapes behave as
  before): with `sustainLoop`, the sustain region is played back and forth (from
  its end back to its start, then forwards) instead of wrapping.
  `SharedCurveShape` carries it (flag bit 8).
- `CurvePlayer::setElapsed (shape, elapsed)` and the static `positionAfter()`:
  the position of a note held for `elapsed` (the start once, then the sustain
  region looped, back and forth or held; the whole curve repeated without a
  sustain region). For curves on the host's timeline, which `setPosition()`
  (raw wrapped position) used to repeat whole, ignoring the sustain.
- `BreakpointCurveEditor`: the sustain markers are tabs in a band above the
  plot, clear of the points (the plot is 8 px lower), joined by a line showing
  the mode (an arrow for a loop, two for back and forth).

Pinned in `CoreSynthTests.cpp`: back and forth stays in its region, goes both
ways, never jumps, releases to the end; the host-timeline positions.

---

## New: `BreakpointCurveEditor::onPointHeld` (2026-10-10)

Additive. **No consumer action.**

`onPointHeld (int point, float value)` is called when a breakpoint is pressed,
on every drag of it (with its new value, 0 to 1), and with index -1 when it is
let go. A caller can show what the held value does elsewhere (Camshaft marks
the position it gives a cam's range on the waveform).

---

## New: live range reading (`MipmappedBuffer`, `RangeLoop`, `SourceAnalysis`); `ModulationLfo::noteOn` timing (2026-10-09)

Additive, plus one behaviour change in code only Camshaft uses so far. **No
consumer action.**

- `synth/MipmappedBuffer.h/.cpp`: a recording as an octave pyramid (63-tap
  windowed-sinc decimation), read at any speed without aliasing:
  `levelForSpeed()`, `read()`, `readBlended()` (fractional level, two octaves
  blended). Positions are always level-0 samples.
- `RangeLoop` (same header): a range of it read as one cycle of a loop, the
  overlap crossfaded live, `wrapStep()` + `polyBlep()` for a loop with no
  overlap. Every value may change per sample: a moving range is a continuous
  scan. This is what Camshaft uses instead of `WavetableCache`, whose
  table switching could not be made glitch-free on real audio (the cache stays,
  tested, unused).
- `synth/SourceAnalysis.h/.cpp`: rising zero crossings and a period track of a
  recording, computed once, looked up on the audio thread.
- `WavetableReader::interpolate()`: the linear / cubic / sinc kernel on any
  guarded buffer (the pyramid uses it).
- **Behaviour:** `ModulationLfo::noteOn()` no longer sets the phase itself; the
  next `advance()` does, from the parameters current then. A caller restarting
  the LFO before setting that block's parameters (the natural order at a
  note-on) used to get the previous note's start phase.

Pinned in `CoreSynthTests.cpp`: the pyramid does not alias at speed 8, its
levels line up with level 0, an overlapped loop wraps without a step, the
period track and zero crossings, the LFO start phase set after `noteOn`, no
phase drift, host-locked phase.

---

## Fix: `EmbeddedAudio::createReader` read freed memory (2026-10-09)

**Silent bug, fixed; no consumer action** beyond picking up the new pointer.

For version 1 payloads (every embed since the float WAV format) the inflate
stream was built on `decoded.getMemoryBlock()`, which returns a copy by value,
without keeping a copy: the stream read a destroyed temporary. Small payloads
usually survived; large ones (a long sample, a long IR) failed to load, or
loaded garbage, intermittently. It now reads the decoded bytes directly.

Affected: every `createReader` caller: FxmeFX's ConvolReverb external IRs (so
FxmeFX, MechanOdd, FxmeSampler, FlowSynth), `dsp/FirFilter.h`, SuperMoTo, and
Camshaft's imported audio (where it showed as "a new file does not load, the
built-in source keeps playing"). Embedding was never affected: what is already
stored in sessions and presets is fine and now reads back reliably.

Also in the synth core, behaviour of new code only (first user Camshaft):
`WavetableBuilder` now phase-aligns every set (rotated so its lowest strong
harmonic starts as a sine at phase 0; `WavetableSet::alignment` records it),
so sets cut from neighbouring positions crossfade without combing; and
`WavetableCache::distance()` exposes the key measure, so a voice can move to a
closer ready set while the exact one is being built. Pinned in
`CoreSynthTests.cpp`.

---

## New: synth building blocks in core; vectorscope, gear button, curve editor in the module (2026-10-09)

Additive, **no consumer action**. Nothing existing changed. Written for
Camshaft (range wavetable synth); everything is generic.

Core (`core/FxmeTools/synth/`, a new folder, JUCE-free):

- `WavetableSet.h`: a band-limited single-cycle table as an 11-level mipmap
  (2048 samples, one level per octave, guard samples for 8-tap readers),
  1 or 2 channels; `levelFor (freq, sampleRate)` picks the level.
- `WavetableBuilder.h/.cpp`: a range of a buffer (`WavetableSource`) turned
  into a `WavetableSet`: optional snap to zero crossings or to a whole
  number of detected periods (`detectPeriod`, normalised autocorrelation by
  FFT), loop overlap (linear / equal power), resampling to a power-of-two
  work length, one forward FFT and one inverse FFT per level. Off the
  audio thread (it allocates on first use).
- `WavetableCache.h/.cpp`: a fixed pool of sets built by a worker thread
  (`WavetableWorker`, a `std::thread`) and read by the audio thread with no
  lock: quantised keys, per-slot sequence counter + reference count, a slot
  held by a reader is never rebuilt, LRU recycling, and per-stream "latest
  request wins" so a swept position costs one build per worker cycle.
- `WavetableReader.h`: linear / 4-point Hermite / 8-tap windowed sinc reads.
- `CurveAdsr.h`: ADSR with a curvature per segment, per sample or per
  control block, retrigger from the current level.
- `ModulationLfo.h`: an LFO with S&H and smooth random on top of `Lfo`'s
  shapes, start phase, delay, fade-in, uni/bipolar, Hz or beats, PPQ lock.
- `BreakpointCurve.h`: `CurveShape` (breakpoints, per-segment curvature,
  sustain region hold / loop, release region), `SharedCurveShape`
  (lock-free hand-over to the audio thread), `CurvePlayer`.
- `VoiceAllocator.h`: poly (released voices stolen first, then the oldest),
  mono and legato with a last-note-priority stack, sustain pedal.
- `ModMatrix.h`: route arithmetic (source x depth x via into a normalised
  offset) and `RouteSet`, routes as atomics for a lock-free hand-over.
- `ModGraph.h`: up to 16 nodes; refuses cycles (self-loops allowed as
  feedback), topological order.

Core (`core/FxmeTools/dsp/`): `MultiModeFilter.h` (LP / HP 12 and 24, band
pass, notch, peak, shelves and a 3-formant vowel filter, all on the TPT SVF
so they can be modulated), `LookaheadLimiter.h` (brick-wall, provably never
over the ceiling, constant latency), `StereoTap.h` (aligned stereo ring for
displays), `MinMaxPyramid.h` (waveform overview at any zoom).

Pinned in `core/tests/CoreSynthTests.cpp` (58 checks), and the new headers
are in `CoreHeaderCompileTest.cpp`.

Module (`FxmeTools/components/`):

- `Vectorscope.h`: Lissajous scope over a `StereoTap`, with a fading trail.
- `GearButton.h`: the settings gear Dede and MechanOdd each draw locally
  (`fxme::GearButton`, `setAccent`). Those local copies can switch to it
  whenever they are next touched; nothing forces it.
- `BreakpointCurveEditor.h`: draws and edits a `CurveShape` (points,
  curvature handles, sustain markers, live playheads).

All of them are in the module umbrella `FxmeTools.h`.

First user: Camshaft.

---

## New: dynamic EQ building blocks in core; dynamics meter, level meter, A/B in the module (2026-10-05)

Additive, **no consumer action**. Nothing existing changed.

Core (`core/FxmeTools/dsp/`, JUCE-free, header-only, realtime safe):

- `RegaliaMitraEq.h`: `fxme::RegaliaMitraEq`, a bell (second-order allpass
  as a Gray-Markel lattice) and low / high shelves (second-order SVF) in the
  Regalia-Mitra form, the gain a scalar outside the recursion, so it can move
  every sample (a dynamic EQ). Zolzer's cut correction makes a cut the exact
  mirror of the boost of the same size; the correction term is continuous at
  0 dB and glides over 0.5 ms (`setCorrectionSmoothing`). Frequency / Q glide
  over 20 ms. Channels share the coefficients: `advance (gain)` once per
  sample, then `process (channel, x)`. `magnitude()` / `magnitudeDb()` give
  the exact response for drawing.
- `TptSvf.h`: `fxme::TptSvf`, the trapezoidal SVF (Cytomic form) with the
  analog-prototype responses, and `fxme::SvfPassCascade`, 12 / 24 / 48
  dB/oct Butterworth high- / low-passes with a gliding cutoff and a
  resonance. Use it rather than `fxme::Biquad` wherever a cutoff moves per
  sample.
- `DynamicGainComputer.h`: `fxme::LevelDetector` (peak, or RMS over a time
  constant; linked stereo), `fxme::GainComputer` (compress, expand, upward
  compress, upward expand; quadratic knee; range clamp; infinite ratio) and
  `fxme::GainBallistics` (attack / release in dB). Not to be confused with
  `BandDynamics.h`, which is the gate / ceiling pair of the band splitters.
- Pinned in `core/tests/CoreDynamicEqTests.cpp` (42 checks): boost / cut
  mirrors within 0.0001 dB for the three shapes, running filters against
  `magnitude()`, transparency at 0 dB, no click when the gain ramps through
  0 dB in 2 ms (also with a frequency jump), the cascades' -3 dB points and
  slopes, every gain-computer mode and its knee, the ballistics' time
  constants at 44.1 and 192 kHz, the detector's levels.

Module:

- `components/DynamicsMeter.h`: a dynamics stage's meter, the detector level
  against a threshold marker on the same dBFS scale (draggable:
  `onThresholdDragStart` / `onThresholdDrag` / `onThresholdDragEnd`) and a
  bipolar gain-change bar. Push model (`update()` from a timer).
- `components/StereoLevelMeter.h`: a compact 1 / 2 channel RMS meter with
  held peaks. Push model.
- `presets/AbComparison.h` + `components/AbCompareBar.h`: A/B of the whole
  APVTS state (owned by the processor; the widget is "A", "B" and a copy
  button).

All of them are in the module umbrella `FxmeTools.h`.

First user: Dynette (the dynamic EQ these were written for).

---

## `SplashOverlay`: a link row, and staying until clicked; `TopBar`: tighter decoration hit area (2026-10-04)

Additive, **no consumer action**; existing calls behave as before.

- `SplashOverlay::setLink (text, url, logo = {})`: a row under the artwork,
  an optional small logo then the text, both opening `url` in the browser
  without dismissing the splash (the text is underlined on hover);
  `setLinkColour`. `show (holdMs)` with a negative `holdMs` stays until
  clicked (an about box), and stops repainting once faded in.
- `TopBar`: the decoration's click area is the image as drawn, no longer
  the whole gap around it, so a click on empty header next to it does not
  fire `onLogoClicked`.
- `TopBar`: the "FX-Mechanics" after the version is a link to
  fx-mechanics.com (brighter and underlined under the pointer).
  **Every plugin using `TopBar` gets it** when it updates FxmeTools;
  `setCompanyUrl ({})` turns it back into plain text, `setCompanyUrl (url)`
  points it elsewhere.

First user: Dede (its splash, with a link to fx-mechanics.com as in
SuperMoTo, opened from the top bar's logo and icon).

---

## Fix: `fxme::AllpassChain` broke at fs/2 - fc (2026-10-03)

**Behaviour change, no source change.** `setFrequency` computed
`a = (1 - t) / (1 + t)`; the section `(a + z^-1) / (1 + a z^-1)` needs
`a = (t - 1) / (t + 1)` (t = tan(pi fc / fs)). The flipped sign mirrors the
response around fs/4, so each section broke at fs/2 - fc: a phaser swept
around a few hundred hertz moved its notches near Nyquist and was all but
inaudible (with Freq at 250 Hz to 1 kHz the dry + wet sum never dipped
below 57 to 97 %; now two notches per four stages around Freq, as
designed). DC and Nyquist gains, stage clamping and the API are unchanged.
Pinned in `core/tests/CoreAllpassChainTests.cpp` (-90 degrees at fc, the
notches either side of it).

Consumers: FxmeFX's Phaser, and whatever embeds it (FxmeSampler,
MechanOdd): **it now sounds as a phaser should, so sessions using it change
sound** (that is the fix). Nothing else uses the class.

---

## New in core: `fxme::ImpulseEnergy` (2026-10-03)

Additive, **no consumer action**. `core/FxmeTools/dsp/ImpulseEnergy.h`
(JUCE-free, header-only): `meanChannelEnergy` (sum of squares, averaged
over channels), `gainFor`, and `normalise (channels, numChannels,
numSamples, targetEnergy = 1)`, which scales an IR in place to unit energy
with one gain for all channels (a stereo IR keeps its balance) and leaves a
silent one alone. A convolution with a unit-energy IR leaves a broadband
input at its RMS level, so every IR plays equally loud. Pinned in
`core/tests/CoreImpulseEnergyTests.cpp` (two IRs 26 dB apart raw come out
within 0.03 dB of each other and of the input).

**Then added, same day: `pinkWeightedEnergy` and `normaliseLoudness (...,
sampleRate)`**, the measure to use for loudness. Flat energy weights every
hertz alike (white noise); music is closer to pink, and an IR boosting the
lows and mids, as reverbs do, still came out loud: the Forest IRs at +5 and
+11 dB on pink noise after a flat normalisation. The pink-weighted energy
averages ten octave bands (31.5 Hz to 16 kHz, RBJ band-passes, each band's
ringing included and compared with a unit impulse's in the same band, so 1
for an impulse at any sample rate). Pinned in the same test file (a dark IR:
+13.1 dB on pink noise with the flat measure, +0.4 dB with this one).

First users: FxmeFX's ConvolReverb and Cab normalise every IR on load, with
`normaliseLoudness`: the built-in reverb IRs come down by 8 to 24 dB (Forest
long -23, Council Chamber -24, Forest short -10, the rooms -8 to -10), the
cabinet IRs by 8 to 15 dB.
Sessions saved before keep their level: their state version (ConvolReverb
2, Cab 3) marks them with a `<prefix>_Rev_LegacyIRLevel` /
`<prefix>_Cab_LegacyIRLevel` state property, which turns the normalisation
off for that session, in every later save too. A plugin embedding these
effects (FxmeSampler) does the same from its own state version with
`markLegacyIRLevel`, `hasLegacyIRLevel` and `setIRNormalisation`; until it
does, its old sessions get the normalised (quieter) level.

---

## `PresetBarComponent`: the browser fits small plugin windows (2026-10-03)

**No consumer action.** The browser the bar's "..." opens is a callout,
which stays inside its parent (the plugin editor): in a window too small for
the requested size (`setBrowserSize`, default 320 x 380) it used to be cut
off. It now shrinks to the room above or below the bar, whichever is larger,
and to the editor's width (never below 220 x 200). Big editors (Dede) are
unchanged. Found with FxmeFX (editors 300 to 400 px high).

---

## Module presets: `ModulePresetLibrary`, `ModulePresetTarget` (2026-10-03)

Additive, **no consumer action** (one behaviour change in `PresetManager`,
below). Phase 3 of `doc/local-presets-plan.md`, where the design is.

- `presets/ModulePresetLibrary.h/.cpp`: the presets of one kind of module
  (name, format version, user folder, factory presets from BinaryData, the
  two lists; read / write / remove / rename; a `ChangeBroadcaster`, plus a
  `Listener` told of renames). Factory resources are kept only when their
  root is `FxmeModulePreset` with the library's `module`.
- `presets/ModulePresetTarget.h/.cpp`: one instance, the APVTS parameters
  whose ID starts with a prefix (minus an optional key filter). A
  `PresetBank`, so `PresetBarComponent` / `PresetComponent` work on it.
  Load sets every parameter in scope (file value, else default; unknown
  keys ignored; one gesture each); `capture()` / `apply()` in memory;
  `onWriteExtra` / `onReadExtra` for non-parameter settings;
  `setCurrentPreset (name, isFactory, isDirty)` for a consumer that copies or
  resets an instance by other means. Current preset kept in the state under
  `<ModulePresets><Target id=... name=... factory=.../>`. Dirty from an APVTS
  listener (atomic, async message), cleared by a load / save and after a
  state replacement.
- `ModulePresetIds` (in `ModulePresetLibrary.h`): the file format's and the
  state bookkeeping's identifiers.
- **Behaviour change, `PresetManager`**: changes under `<ModulePresets>`
  (which module preset an instance shows) no longer mark the global preset
  modified. Nothing used that subtree before, so no plugin sees a
  difference until it uses module presets.
- Both new headers are in the umbrella, both `.cpp` in `FxmeTools.cpp`.
- Tests: `tests/presets/` (`FxmeToolsPresetTests`, no framework to fetch;
  36 checks, all passing), added from a consumer that has registered the
  module (Dede: `-DDEDE_BUILD_PRESET_TESTS=ON`).

First consumer: Dede's region presets (module `SpectralRegion`).

---

## Vendor preset folders and legacy import on `PresetManager` (2026-10-03)

Additive, **no consumer action required**; each plugin moves when it is next
worked on. Phase 2 of `doc/local-presets-plan.md`.

- `PresetManager::vendorFolderName` (`"FX-Mechanics"`),
  `getVendorPresetDirectory (pluginName)` →
  `<user data>/FX-Mechanics/<pluginName>/Presets`, and
  `getModulePresetDirectory (moduleName)` →
  `<user data>/FX-Mechanics/Modules/<moduleName>/Presets`.
- `importLegacyUserPresets (legacyDir)`: copies (never moves) every `*.xml`
  of an older folder that has no file of the same name in the manager's
  user folder, once: it leaves `.imported-to-FX-Mechanics` in the old folder
  (only when every file went across), so a preset deleted afterwards does
  not come back. Rescans and broadcasts when it copied anything; returns the
  count. Call it after constructing the manager on the new folder.
- `getDefaultUserPresetDirectory` is **unchanged** (changing it would have
  orphaned every user's presets); it is now documented as the legacy layout.

To move a project: construct its manager on `getVendorPresetDirectory
("<Name>")` and call `importLegacyUserPresets` with its old folder. Old
folders per project (the plan has the table): `<Name>/Presets` for most;
`FxmeSampler/<JucePlugin_Name>/Presets` for FxmeSampler;
`FXMechanics/<Name>/Presets` (no hyphen) for Localizer and SuperMoTo.

Moved so far: **Dede** (from `Dede/Presets`; checked on a real folder: four
presets copied, the old folder intact with its marker, nothing copied again
on the next run).

---

## Preset widgets on `fxme::PresetBank`; optional browse button on the bar (2026-10-03)

**No consumer action**: every existing call site compiles unchanged (checked
by building Dede, and AmbiRR2 unmodified against this FxmeTools). Phase 1
of `doc/local-presets-plan.md`.

- New `presets/PresetBank.h`: the interface the preset widgets need (lists,
  load, next / previous, save / rename / delete, current name, dirty flag;
  a `ChangeBroadcaster`). `loadFactoryPreset`, `loadUserPreset`,
  `loadNext`, `loadPrevious`, `getCurrentFactoryIndex` and
  `getCurrentUserIndex` have default implementations there.
- `PresetManager` now derives from `PresetBank` (instead of
  `ChangeBroadcaster` directly). Its public API is the same; the six
  members above are inherited instead of its own, with the same behaviour.
- `Preset` moved out of the class to `fxme::Preset`; `PresetManager::Preset`
  still names it.
- `PresetBarComponent` and `PresetComponent` take a `PresetBank&`. Passing
  a `PresetManager` works as before. Their headers still include
  `PresetManager.h`, for code that relied on getting it through them.
- `PresetBarComponent` gains an optional browse button ("..." at its right
  end, inside the bar), **off by default**: `setBrowserButtonVisible (true)`,
  `setBrowserSize (w, h)` (default 320 x 380), `setBrowserAccentColour`,
  and `showBrowser()`. It opens a `PresetComponent` on the same bank in a
  `CallOutBox` anchored on the button, parented to the plugin editor (else
  the top-level component), after a rescan of the user folder.
  `PresetBarComponent.h` now includes `PresetComponent.h`.

Per project: nothing to do. To get the browse button, turn it on and widen
the bar by one height (its buttons are square). Dede did, replacing its own
button and callout.

---

## `SpectrumRegionEditor`: copy-drag, snapping when moved, double-click reset (2026-10-02)

Additive for the API, **no consumer action**, but two behaviours change:

- **Moving a region whole now snaps** too (with `setEdgeSnapPixels`): the
  nearer of its two borders sticks to another region's border, the band
  keeping its width. Before, only a dragged border snapped.
- **A double click on a handle no longer resets the view**: on the gate, the
  ceiling, the gain line or the pan handle it calls the new
  `onHandleDoubleClicked (index, handle)` (Dede resets that value to its
  default). Anywhere else in the plot it still resets the view.

New: `onRegionDuplicate (sourceIndex) -> int`. Ctrl-dragging a body (Cmd on
macOS) asks the consumer, on the first real move, to copy that region into a
free slot and return it (-1 refuses); the copy is then the region dragged
(bracketed by `onDragStart`/`onDragEnd`, its borders through
`onRegionChanged`). The cursor shows a copy while Ctrl is held over a body.
Without the callback, Ctrl-drag moves the region as before. Consumers: Dede.

---

## `SpectrumRegionEditor`: gain and pan dragged separately (2026-10-01)

**Breaking, enum only**: `Handle::gainPan` is replaced by `Handle::gain` (the
horizontal segment: dragging it moves the gain only) and `Handle::pan` (the
round handle on it: dragging it moves the pan only). Before, either one moved
both, so setting one nudged the other. Cursors follow (up-down, left-right),
and the read-out shows the value being dragged. Consumers: only Dede, which
brackets its host gestures by handle (`rgGain` for gain, `rgPan` for pan).

---

## `fxme::SpectralBandEffects`: freeze width, retrigger, keep tracking (2026-09-30)

Additive, **no consumer action**: the new fields default to the previous
behaviour. In `Settings`:

- `freezeWidth` (0..1, stereo bands only): moves each frozen bin's left and
  right phases apart by a deterministic random amount, up to +-pi/2 each.
  Tonal: one amount per peak, shared by its lobe, fixed (partials stay in
  tune and at level). Wash: one per bin and per hop (independent channels at
  full width). No effect through `processBand()` (mono).
- `keepTracking`: runs the analysis while the band is idle, so a freeze
  switched on later captures on its first frame, in tune, instead of passing
  one hop through first. Alone, it leaves the band bit for bit untouched.

And `retriggerFreeze (band)`: a frozen band captures again on its next frame,
its synthesis phases carrying on. Realtime safe. For rhythmic freezes (Dede's
Retrigger mode). Pinned in `core/tests/CoreSpectralEffectsTests.cpp` (6, 7).

---

## New: `fxme::FrequencyShifter` (2026-09-29)

Additive, **no consumer action**. `core/FxmeTools/dsp/FrequencyShifter.h`, in
the umbrella: a Bode frequency shifter, every frequency moved by the same
number of Hz (`setShiftHz`, signed, glides over 20 ms). A Hilbert pair from
two chains of four second-order all-passes (Olli Niemitalo's coefficients)
and a single-sideband mix with a quadrature oscillator. `prepare (sampleRate,
numChannels)`, `processFrame (float*)`, `processSample`; stereo shares one
oscillator. No latency. The mirror sideband is at least 44 dB down from 50 Hz
to 15 kHz. Pinned in `core/tests/CoreFrequencyShifterTests.cpp`.

---

## `fxme::BandGate` renamed `fxme::BandDynamicsProcessor` (2026-09-29)

**Breaking, rename only**: `core/FxmeTools/dsp/BandGate.h` is now
`BandDynamicsProcessor.h` and the class `fxme::BandDynamicsProcessor`, same
API. It compresses and expands as well as gating, so the old name misled.
Entries below keep the old name, as it was then. Consumers: only Dede, which
reaches it through `FilterBankSplitter` and needs no change.

---

## Band dynamics: expander and compressor around the gate and ceiling (2026-09-29)

Additive, **no consumer action**: the defaults are the previous gate and
ceiling, and the global setters still work.

- `core/FxmeTools/dsp/BandDynamics.h` (new, in the umbrella):
  `fxme::BandDynamics` (gate: ratio, range, knee, attack, release; ceiling:
  cut or compressor ratio, knee, attack, release) and `fxme::DynamicsCurve`
  (the static gain of each line for a squared level).
- `SpectralBandSplitter::setBandDynamics (index, dynamics)`: per band, applied
  bin by bin (a spectral expander / compressor). Each bin now has two smoothed
  gains, one per line, with their own time constants; with only one line in
  use the result is as before. `setGateKnee` and `setGateTimes` now set both
  lines of every band (and the defaults of bands prepared later).
- `FilterBankSplitter::setBandDynamics (index, dynamics)` and
  `BandGate::setDynamics (dynamics)`: on the band's level, per sample (a
  multiband expander / compressor). `setKnee` / `setTimes` set both lines.
- `BandGate` starting to gate with only a ceiling now starts open (the
  ceiling's gain at 1) rather than closed.
- The ceiling's attack is how fast it pulls its gain down, its release how
  fast it lets it back up (the gate's are the other way round: opening is
  its attack). A first version had the ceiling's swapped.
- Pinned in `core/tests/CoreDynamicsTests.cpp`.

---

## `SpectralBandSplitter`: touching bands rebuild the input exactly (2026-09-29)

**Visible, no consumer action** (Dede is the only consumer). Bands whose
edges meet, with their gates open, now add up to the input delayed by one
window, to float rounding (core test group 11 in `CoreSplitterTests`:
-137 dB, any window size, any taper). Before, they did not: each band faded
its outermost bins *inside* itself, so two neighbours left a notch at their
shared edge, and the ends of the range cut at 20 Hz and 20 kHz. Filtering in
the STFT is zero-phase within a window, so those notches rang as much before
a transient as after it (measured on a click: -24 dB of pre-echo, spread over
the window): attacks sounded blurred.

- The crossfade at an edge (`setEdgeTaperBins`, default 2) is now centred on
  it, half outside the band, and a band's gain is the step of its lower edge
  minus the step of its upper one, so neighbours sum to exactly 1 at every
  bin, even bands narrower than their own crossfades. A band therefore
  touches `taper / 2` bins beyond each edge.
- A hard edge (taper 0) takes the bins from its lower edge up to, not
  including, its upper one, so a bin exactly on a shared edge belongs to one
  band only (it used to be taken by both).
- An edge at or below `fullRangeLowHz` (20 Hz) reaches DC, one at or above
  `fullRangeHighHz` (20 kHz) reaches Nyquist, as `EdgeBandPass` already did.

What still smears a transient is any actual change: a gate or ceiling closing
bins, or a spectral effect. That is inherent to per-bin processing in a
window, and shrinks with the window size.

---

## Stereo input for the band splitters, with mono detection (2026-09-29)

Additive, **no consumer action**: every new argument defaults to the mono
behaviour, and the mono paths are unchanged (the spectral splitter to float
rounding, the spectral effects and the filter bank bit for bit).

- `SpectralBandSplitter::prepare (..., fftOrder, numInputChannels = 1)` and
  `process (left, right, n)`; `FilterBankSplitter::prepare (..., numBands,
  numInputChannels = 1)` and `process (left, right, n)`; `isStereoInput()`
  on both. In stereo each band keeps its left and right, and every decision
  is taken on the two channels' average (the spectral splitter's gates and
  ceilings per bin, the filter bank's band gate), one gain for both sides.
  With the pan applied (`setApplyPan (true)`), a stereo band is balanced
  (the far side turned down) rather than panned.
- `SpectralBandProcessor::processBandStereo (band, left, right, numBins)`:
  virtual, called instead of `processBand` with stereo input. The default
  runs `processBand` on each side, which only suits a processor keeping no
  per-band state; `SpectralBandEffects` overrides it (peaks on the sum of
  both magnitudes, frequencies from the sum, each side resynthesised with
  its own magnitudes and phase offset to the sum). `beginFrame` is given the
  two channels' average spectrum.
- `BandGate::processLinked (detector, left, right, n)`,
  `LevelMatcher::processFrame (reference, processed, numChannels)` (one gain
  from the channels' average power), `Saturator::processSample (x,
  railDemand)` (the rail follows `railDemand`: give two channels the same one
  and they sag together).
- Pinned in `core/tests/CoreStereoBandsTests.cpp`.

---

## New: `fxme::SplicePitchShifter`; `StereoCrossDelay` loop insert (2026-09-29)

Additive, **no consumer action**.

- `core/FxmeTools/dsp/SplicePitchShifter.h`: a time-domain pitch shifter for
  musical intervals (+-24 semitones), mono or stereo (one set of splices for
  both channels). Each splice is placed by normalised cross-correlation
  (coarse then fine search, +-8 ms) and crossfaded over 10 ms, so a tone
  stays in phase across it. `prepare (sampleRate, numChannels, windowMs = 40)`,
  `setPitchSemitones` / `setPitchRatio` (glides over 20 ms),
  `processFrame (float*)`, `processSample`, `getLatencySamples()` (half a
  window plus 4 samples). At 0 semitones it is an exact delay. About 0.3 % of
  a core per stereo instance at 0 semitones, 0.5 % at +-12, 1 % at +24.
  `fxme::PitchShifter` is unchanged; it stays the right tool for small
  detunes, but at an octave it turns a sine into a comb of lines around the
  target (measured: the target itself up to 67 dB under the strongest line),
  which is why this class exists.
- `StereoCrossDelay::processSample (inL, inR, outL, outR, insert)` and
  `process (..., numSamples, insert)`: template overloads taking a callable
  `insert (float& l, float& r)` applied to the pair entering the lines (input
  plus feedback): it acts on the first echo and on every repeat. The existing
  overloads are unchanged (they call these with an empty insert; output
  identical, sample for sample).
- Pinned in `core/tests/CoreDelayInsertTests.cpp`.

---

## Max-hold: `SpectrumDisplay::setHoldSeconds`, held region levels, band peaks (2026-09-29)

Additive, **no consumer action**: the hold is off by default, and nothing
draws differently until it is turned on.

- `SpectrumDisplay::setHoldSeconds (seconds)` / `getHoldSeconds()`: each point
  of each trace keeps its highest level for that long, then falls at 20 dB/s
  until the trace catches it; drawn as a thin, lighter line under the trace.
  0 is off, infinity holds for good. A new **"hold" badge**, right of "N",
  cycles off, 1, 3, 10 s and infinity; any change starts the held levels
  over, as does a window-size change. `ViewState` gains `holdSeconds` (last
  field, default 0). Not affected by `setMeasurementLocked`: it adds a line,
  it does not change how levels are measured. For subclasses: a protected
  `holdRestarted()` hook and `updateHeld()` helper, so their own markers hold
  the same way.
- `SpectrumRegionEditor::setRegionLevel (index, db, peakDb)` (the two-argument
  form is kept): with the hold on and level markers enabled, the peaks are
  held and drawn as a dashed line in each region.
- Core: `BandGate::takePeakLevelDb()` and
  `FilterBankSplitter::takeBandPeakLevelDb (band)`, the highest detector
  level since the previous call, sample accurate, for a GUI timer that would
  otherwise miss short peaks between reads. Pinned in `CoreFilterBankTests`
  (a 30 ms burst between two reads is caught to 0.1 dB).

---

## New: `fxme::BandGate` and `fxme::FilterBankSplitter`; `SpectrumRegionEditor` level markers (2026-09-29)

Additive, **no consumer action**.

- `core/FxmeTools/dsp/BandGate.h`: a gate and a ceiling on a signal's level,
  per sample, with the spectral splitter's knee (smoothstep over dB) and
  attack/release, and its open/off conventions (`openGateDb` -150,
  `offCeilingDb` 150). Levels read like a `SpectrumAnalyzer` trace for a
  steady tone (a sine of amplitude A reads A/2; level squared = mean square /
  2). `detectorSecondsFor (lowHz)` gives a detector time of about one period
  of the band's lowest frequency, 3 to 50 ms.
- `core/FxmeTools/dsp/FilterBankSplitter.h`: the zero-latency twin of
  `SpectralBandSplitter`, same `SpectralBand` settings and the same outward
  API (`setBand`, `setApplyPan`, `setGateTimes`, `setGateKnee`, `process`,
  `getBandOutput`, `getGateOpenness`, `getLatencySamples` = 0), plus
  `getBandLevelDb (band)`. Per band: `EdgeBandPass`, `BandGate`, gain (and
  pan). No spectral effects. Cost with 8 bands is about that of the spectral
  splitter at 2048 points (about 1 % of a core); run it with denormals
  flushed (a plugin's `ScopedNoDenormals`), or the filters' tails get very
  slow.
- `SpectrumRegionEditor::setLevelMarkersEnabled (bool)` (off by default) and
  `setRegionLevel (index, db)`: a translucent column from the bottom of each
  region up to a solid line at the level given. For a consumer whose gate
  compares something other than the trace.
- Both core classes in the module umbrella. Pinned in
  `core/tests/CoreFilterBankTests.cpp`.

---

## New: `fxme::LevelMatcher`, automatic gain compensation (2026-09-28)

Additive, **no consumer action**. `core/FxmeTools/dsp/LevelMatcher.h`, in the
module umbrella. `process (reference, processed)` returns `processed` at the
RMS level of `reference`: both mean squares follow the same one-pole smoother
(`setTimeSeconds`, default 0.2 s), the gain is the square root of their ratio,
clamped (`setGainRangeDb`, default -24 to +60 dB), and held while either is
silent (under -100 dB).

Written for a saturator's drive: dividing the output by the drive is only
right for small signals, and a clipping signal gets quieter as the drive
rises (26 dB at 36 dB of drive on a -6 dBFS tone). Keep that division and put
the matcher after it. Pinned in `core/tests/CoreLevelMatcherTests.cpp`: every
`fxme::Saturator` model, tones at -6 and -30 dBFS, drives 0 to 48 dB, matched
within 0.01 dB. Consumers with a drive divided back the same way (FxmeFX's
saturation stage, if it does) may want it.

---

## `SpectralBandSplitter` is cheaper per band; gate release lands on zero (2026-09-28)

Same API, same output to float rounding (checked against the previous version
on noise and tones, with moving band edges, bands narrower than a bin,
disabled bands and silence, at 1024 to 8192 points: every difference is at
least 130 dB below the signal). Measured at 2048 points, 8 bands, 48 kHz: 1.3 %
of a core down to 1.0 % with every band open, 1.7 % to 0.5 % with every gate
closed, 0.26 % to 0.12 % with no band enabled.

- Each band only computes its own bins (the frame is zeroed around them), and
  a band whose frame is entirely zero skips its inverse FFT and overlap-add.
  The output loop runs per band over runs of samples up to the next hop
  instead of per sample, and the analysis window reads the history ring
  without a modulo.
- **Visible, tiny, no consumer action.** A per-bin gate gain now snaps to 0
  once its release falls under -100 dB, instead of approaching 0 forever. A
  gated band therefore goes exactly silent (and skips its transform) about a
  second after its signal falls under the gate, rather than carrying a
  -100 dB residue.
- **Visible to a `SpectralBandProcessor`, no action for existing ones.** The
  frame handed to `processBand()` now only has its first N/2 + 1 bins filled
  in; the upper half is no longer a mirror of them. The interface already
  said only those bins matter, and `SpectralBandEffects` reads nothing else.
  A processor that makes sound from an empty frame (a frozen spectrum, a
  blur tail) is still heard: the skip happens only if the frame is still
  entirely zero after `processBand()`.
- Pinned in `core/tests/CoreSplitterTests.cpp`, group 10.

---

## `SpectrumAnalyzer` uses a periodic Hann window; `SpectrumDisplay::setMeasurementLocked` (2026-09-28)

- **Visible, tiny, no consumer action.** `fxme::SpectrumAnalyzer` now windows
  with a *periodic* Hann (`cos (2 pi i / N)`) instead of a symmetric one
  (`/ (N - 1)`). It is the right window for an FFT, and the one
  `fxme::SpectralBandSplitter` uses, so a level read on a spectrum view is now
  exactly the level the splitter's gates compare against. Traces move by
  about +0.004 dB at 2048 points (+0.008 dB at 1024): invisible. Pinned in
  `core/tests/CoreSplitterTests.cpp` (the analyser reads a bin-centred tone at
  the gate's level to 0.001 dB, at 1024 to 16384 points; the old window
  failed at the small sizes).
- **Additive.** `fxme::SpectrumDisplay::setMeasurementLocked (bool)`, off by
  default: locks the detector (avg/peak) and temporal-averaging badges like
  `setFftSizeLocked` locks the window size (clicks ignored, badges dimmed,
  `setViewState` leaves them alone). For a view that must show exactly what
  some DSP compares against: set the measurement first (for a per-bin gate:
  peak detector, no averaging), then lock. Dede does.

---

## `SpectrumRegionEditor::setEdgeSnapPixels`: borders stick to other regions' (2026-09-28)

Opt-in, **no consumer action**: off by default, nothing changes until it is
called.

`setEdgeSnapPixels (px)`: while a region's border is dragged, it sticks to the
nearest border of another active region once the pointer is within `px` of it,
landing on exactly that frequency (the two regions then meet with no gap and
no overlap), and stays there until the pointer moves further than `px`. A thin
full-height line marks the wall while it holds. Only border drags snap, not
moving a whole region. Dede uses 8 px.

---

## `SpectralBandSplitter::getGateOpenness`, `SpectralBandEffects::resetBand` (2026-09-28)

Additive, **no consumer action**.

- `fxme::SpectralBandSplitter::getGateOpenness (band)`: how much of a band's
  energy its gate and ceiling let through in the last frame, 0 to 1, for a
  meter. Energy-weighted (each bin's gate gain weighted by its energy), so a
  loud tone passing in a wide band reads near 1 although few bins are open;
  a plain average of the gains would read near 0 there. 1 with no level
  gating, 0 for a disabled or silent band. Written once per hop through
  relaxed atomics (allocated in `prepare()`), readable from any thread.
  Tested in `core/tests/CoreSplitterTests.cpp` (4 checks).
- `fxme::SpectralBandEffects::resetBand (band)`: forgets one band's freeze
  capture, blur state and phase history, for a slot being reused. Realtime
  safe.
- `fxme::RealFft::performFrequencyOnlyForwardTransform`: a local shadowing
  the `size` member (left from the WDL change) removed. No behaviour change.

---

## `EdgeBandPass`: a band-pass following moving edges (2026-09-28)

New, additive, **no consumer action**. `dsp/EdgeBandPass.h` (core,
header-only, in the module umbrella): 4th-order Butterworth high-pass at the
lower edge and low-pass at the upper one (two `fxme::Biquad` sections each,
24 dB per octave), mono, for putting a band that was cut out spectrally and
then processed in the time domain back into its range.

- `prepare (sampleRate, smoothingSeconds = 0.02)`, `setEdges (low, high,
  snap = false)`, `process (x, n)` in place, `reset()`. Realtime-safe, no
  allocation.
- Edges glide in log frequency and coefficients are only recomputed when an
  edge moved. An edge at 20 Hz / 20 kHz (or near Nyquist) drops its stage;
  with both dropped the signal passes untouched, bit for bit.
- Limits, documented not compensated: slopes far softer than a spectral mask,
  and a band under about an octave loses some level at its centre (1.9 dB for
  half an octave).
- Tests: `core/tests/CoreEdgeBandPassTests.cpp` (7 checks: pass-through at
  full range, 0.0 dB in band, -51 / -48 dB two octaves out, settling after an
  edge moves, the narrow-band loss).

---

## `SpectralBandProcessor` hook and `SpectralBandEffects` (pitch, freeze, blur) (2026-09-27)

Additive, **no consumer action**. A splitter with no processor installed
behaves exactly as before, and one with `SpectralBandEffects` installed but
every effect off gives bit-identical output (both pinned by tests).

- **`fxme::SpectralBandProcessor`** (in `dsp/SpectralBandSplitter.h`): an
  interface the splitter calls inside each frame, where the FFT is already
  paid for. `beginFrame (spectrum, numBins)` once per hop with the whole input
  spectrum; `processBand (band, frame, numBins)` per enabled band, after its
  mask and gate and before the inverse transform, to modify in place. Both on
  the audio thread, realtime-safe. Installed with
  `SpectralBandSplitter::setBandProcessor (ptr)` (not owned; `nullptr`, the
  default, removes it).
- **`fxme::SpectralBandEffects`** (new, `dsp/SpectralBandEffects.h`, core,
  header-only, in the module umbrella): the first such processor. A phase
  vocoder shared by every band (frequency tracking once per hop), and per band
  pitch shift (fractional semitones), freeze (tonal, or wash with a
  deterministic `detrand` phase stream) and blur (one-pole smoothing of the
  magnitudes). `prepare (fftSize, hop, sampleRate, numBands)` from the
  splitter's getters, `setBand (band, Settings)` per block.
  - Pitch moves each spectral peak's whole region by an integer number of
    bins and sets the exact new frequency through the peak's phase advance
    (Laroche and Dolson). Moving bins one by one instead lost up to 4 dB on
    upward shifts, because a non-integer ratio tears a partial's lobe apart.
  - Synthesis uses identity phase locking. Blur holds each bin's last reliable
    frequency and uses the steady-partial phase pattern (neighbours pi apart)
    in its tails, where the analysis only sees silence.
  - A band passes through untouched for the first hop after the effects wake
    up, until frequencies are tracked (a freeze captured on bin-centre
    frequencies would be up to half a bin out of tune).
- Tests: `core/tests/CoreSpectralEffectsTests.cpp` (23 checks: pitch accuracy
  and level, on-bin and off-bin tones, up and down, fractional; tonal freeze
  holds level and pitch and ignores new input; wash level and
  reproducibility; blur neutral on a steady tone and sustaining a stopped
  one).

---

## `SpectralBandSplitter::setApplyPan`, `Saturator::setDriveGain` (2026-09-27)

Additive, **no consumer action**; defaults unchanged.

- `fxme::SpectralBandSplitter::setApplyPan (bool)` (default `true`, the old
  behaviour). Off, both output channels of a band carry the same mono signal
  with only its gain applied, and `SpectralBand::pan` is left for the consumer
  to apply, typically after processing the band further (a saturator after the
  pan would drive the louder side harder). Realtime-safe; the switch glides
  like a gain change. Tested in `core/tests/CoreSplitterTests.cpp`.
- `fxme::Saturator::setDriveGain (float)`: the drive as a linear gain, for
  callers smoothing it per sample without a `pow` each time. Same effect as
  `setDriveDb`.

---

## `dsp/Reverb.h` builds on Windows without `NOMINMAX` (2026-09-27)

Fix, **no consumer action**. `Reverb.h` includes WDL's `verbengine.h`, which
brings in `<windows.h>` on Windows; its `min`/`max` macros broke the header's
own `std::min`/`std::max` (MSVC C2589) in any consumer that registers the
module directly instead of going through `fxmetools_attach()` (which defines
`NOMINMAX` in CMake). The header now defines `NOMINMAX` around the WDL include
(withdrawing it afterwards if it was its own) and parenthesises its two calls,
`(std::max) (...)`, which no function-like macro can expand.

Still relying on the CMake `NOMINMAX`: `dsp/FirFilter.h` (WDL's
`convoengine.h`). A direct-registration consumer using it should add
`target_compile_definitions(<target> PRIVATE $<$<CXX_COMPILER_ID:MSVC>:NOMINMAX>)`.

---

## Spectral ceiling and gate knee: `SpectralBandSplitter` and `SpectrumRegionEditor` (2026-09-27)

Additive and off by default: **no consumer needs to do anything**, and a
consumer that does nothing gets bit-identical splitter output (pinned by
`core/tests/CoreSplitterTests.cpp`).

**`fxme::SpectralBandSplitter` (core).**

- `SpectralBand::ceilingDb`: the gate's mirror, bins *louder* than it are
  muted. Default `1000`, and anything at or above
  `SpectralBandSplitter::offCeilingDb` (+150) is off and skipped. With a gate
  and a ceiling, a band keeps only the bins whose level lies between them; a
  ceiling at or under the gate passes nothing.
- The field is **last in the struct** on purpose: brace-initialisation such as
  `{ true, 200.0f, 2000.0f, -60.0f, 0.0f, -0.5f }` keeps meaning gain and pan.
  Keep it last if the struct grows again.
- `setGateKnee (float db)`, 0 to `maxGateKneeDb` (48), shared by both lines and
  every band. 0 (default) is the old hard switch, exactly. Wider, a bin's
  target gain is a smoothstep over its level in dB across a window `db` wide,
  centred on the line. Realtime-safe; cheap with an unchanged value, so it can
  be called every block. The attack and release still apply on top.
- Internally the per-bin test still compares squared magnitudes; a logarithm is
  only taken for bins inside a knee.

**`fxme::SpectrumRegionEditor` (module).**

- `setCeilingEnabled (bool)` (default off) shows a dotted ceiling line on every
  region; `setCeilingRange (min, max)` (default -100 to 0 dB), whose top reads
  as "ceiling off". `Region::ceilingDb` (last in the struct, default 1000,
  shown clamped to the range).
- **`Handle` gained `ceiling`**, at the end. A consumer that `switch`es over
  `Handle` without a `default` gets a `-Wswitch` warning and should handle it.
  A drag of the gate or of the ceiling can push the other line (they are kept
  10 px apart while dragging), so a consumer bracketing host gestures should
  cover both parameters for either handle (Dede does).
- **The hit test changed for every consumer**, ceiling or not: the horizontal
  lines of a region (gate, gain line, ceiling) are now chosen by proximity,
  where the gate used to win whenever it was in reach. Between the gate and the
  ceiling, the side of their midpoint decides.
- With the ceiling enabled, the gate's value label moves *under* its line (the
  ceiling's is over its own) so they never collide. Without it, nothing moved.

---

## `SpectrumRegionEditor` highlights the handle under the pointer (2026-09-27)

Visible, but no API change: **no consumer needs to do anything.**

The handle a press would grab (a border, the gate line, the gain line with its
pan disc) is now drawn thicker and brighter than the rest, in the region's own
colour, and shows its value: frequency for a border, level for the gate, gain
and pan for the gain handle. This works on any region, not only the selected
one, and the label may spill past a narrow region's borders (it stays inside
the plot). While dragging, the dragged handle keeps the highlight even when the
pointer leaves it. The region owning a highlighted handle is drawn on top, so
the handle is never hidden under another region's lines.

The component already tracked the hovered handle but never drew it; it also
never cleared it when the pointer left the component. Both are fixed
(`mouseExit` is now overridden and chains to `SpectrumDisplay::mouseExit`).
A subclass overriding `mouseExit` or `mouseUp` should keep calling the base.

---

## `fxme::RealFft` runs on WDL's real FFT (2026-09-26)

Found while profiling Dede's spectral band splitter: `RealFft` was feeding N
real samples to the scalar complex `Fft`, so every analyser, the band splitter
and the spectrum display paid for a slow kernel doing twice the necessary work.

### What changed

- For orders 2 to 15 (4 to 32768 points), `RealFft` now calls `WDL_real_fft`,
  about 10x faster than before for a forward + inverse pair at 2048 and 8192
  points. Orders 0, 1 and 16 upward, and builds without the WDL submodule
  checked out, stay on the scalar path. `isWdlBacked()` says which one an
  instance got.
- The bins are unchanged: natural order, forward unscaled, all N written (the
  upper half by conjugate symmetry), inverse scaled by 1/N. The core tests pin
  every order from 0 to 16 against the scalar `Fft`, so the analyser/splitter
  level match noted under the split below still holds.
- `fxme::Fft` (complex) is untouched; `SynchronizedSweep` keeps its unlimited
  size.

### Silent, but worth knowing

- **`RealFft` now has out-of-line code** (`core/FxmeTools/util/Fft.cpp`). A
  target that used `<FxmeTools/util/Fft.h>` from its include path alone must
  now link `FxmeCore`. Everything going through `fxmetools_attach()` or the
  module already does.
- **`FxmeCore` links WDL's `fft.c`** (target `FxmeCoreWdlFft`, privately) when
  the submodule is present, so a consumer's link line gains that static library
  automatically. Consumers that also compile `fft.c` themselves
  (`fxmetools_attach()` does, for the convolution engine) are fine: the
  linker takes their copy and skips the archive's.
- **WDL must stay single precision.** Defining `WDL_FFT_REALSIZE=8` for a target
  that compiles its own `fft.c` would silently hand `RealFft` a double-precision
  transform. `Fft.cpp` asserts on this at compile time for its own translation
  unit, but cannot see a consumer's copy.
- After `performRealOnlyInverseTransform`, the second N floats of the buffer
  are zero on the WDL path instead of the (near-zero) imaginary parts. They
  were never meaningful output.

### Per project

Nothing to do beyond bumping the submodule pointer. Projects that use the band
splitter, the spectrum analyser or the spectrum display get the speed-up for
free.

---

## `components/WaveformDisplay.h` — a decibel amplitude axis

Purely additive: one enum, one setter and two getters, default `linear`, so
**no consumer needs to do anything**.

**What it is.** `setAmplitudeScale (AmplitudeScale::decibels, floorDb)` swaps
the signed linear vertical axis for the magnitude in dB below the amplitude
range, with the floor where the axis bottoms out (default -80 dB, clamped to
-160..-10). `getAmplitudeScale()` and `getFloorDb()` read it back.

Three things follow the mode rather than needing their own switches: the
horizontal grid becomes dB steps, the vertical mouse-wheel zoom moves the floor
instead of the reference (so zooming out digs further into the tail), and the
cursor read-out prints dB.

**How it draws.** Every pixel column is a bar from the floor up to the largest
magnitude in it, so the trace reads as its own envelope. Drawing the dB of the
individual samples instead would plunge towards minus infinity at every zero
crossing, which is a hairy blob rather than a decay; that is also why the
zoomed-in polyline branch is skipped in this mode.

**Why.** The last 40 dB of anything — a room's reverberant tail, a filter's
ringing, the noise floor under a measurement — is a flat line against zero on a
linear axis. Reading a decay, or judging where a measurement stops being signal,
needs a log axis, and that is what every acoustics tool shows an impulse
response on.

**Per project:** SuperMoTo's Analysis pane is the first consumer, for the raw
impulse-response view its reverberation-time estimate is read from. Nothing
else is affected.

---

## `components/SpectrumDisplay.h` — `setBadgesVisible()`

Purely additive: one member function and one flag, default `true`, so **no
consumer needs to do anything**.

**What it is.** `setBadgesVisible (false)` hides the four read-out badges (the
window size, the averaging switch, its frame count and the avg/peak detector)
and, with them, their click handling: `overBadge()` reports false, so the plot
area they sat on pans and zooms like the rest.

**Why.** The display is also useful with no taps at all, as a log-frequency
grid a subclass draws a static curve over through `paintOverTraces()`. There is
then no analysis behind the badges: they describe an FFT that never runs, and
invite clicks that change nothing visible.

**Per project:** SuperMoTo's target-curve pane is the first consumer. Nothing
else is affected.

---

## `presets/EmbeddedAudio.*` — a versioned storage format, and new writes are float WAV rather than FLAC

**Additive and backward compatible.** No signature changed and no consumer has
to do anything. Entries now carry a `version` attribute, `embedFile()` writes
version 1 (a deflated 32-bit float WAV), and `createReader()` reads both
version 1 and version 0, the original un-versioned FLAC. Every preset and
session already in the field, factory presets compiled into binary data
included, keeps loading exactly as before.

**Why the format changed.** FLAC is integer-only and clamps anything beyond
full scale. Correction impulse responses go beyond it as a matter of course — a
minimum-phase filter concentrates its energy in its first samples, and the two
measured in SuperMoTo peaked at +4.5 and +6.0 dBFS — so a state round trip
returned a *different filter* than the one designed, with no error anywhere.
Measured in a room, a minimum-phase correction came back about 4 dB low with
2 dB of ripple, and it took a three-way A/B against an uncorrected run to find.
Float32 holds the samples exactly, and is exact for 16- and 24-bit sources too.

**Size, which matters for long audio.** Float PCM deflates by only a few
percent, where FLAC reached roughly 60% on the same impulse responses. A 2048-
tap filter grows from about 4 KiB to 10 KiB of Base64 per slot, which is
nothing. **Seconds-long embedded audio is a different matter**: a plugin
embedding samples rather than impulse responses (FxmeSampler) will see its
presets roughly double once it bumps the submodule. If that is unwelcome, the
fix is a per-file choice of container — FLAC when the source is integer or
peaks at or below full scale, float otherwise — recorded as a new version
value. Say so and it can be added; nothing in version 1 forecloses it.

**Reading a version 0 entry does not repair it.** The clamping happened when
the data was stored. Re-embedding the source file is what fixes an affected
slot, and any new write is at version 1.

**Per project:** SuperMoTo is the only consumer of embedded FIRs (`outFirN`
slots); its presets and sessions saved before this change carry clamped
minimum-phase filters and should be re-applied from the group analysis or
re-imported from the exported wavs. FxmeSampler and FxmeFX read their existing
embedded audio unchanged — see the size note above before bumping FxmeSampler.

---

## `components/SpectrumDisplay.h` — `ViewState`, `getViewState()`, `setViewState()`

Purely additive: a nested struct and two member functions. No existing symbol
changed, so **no consumer needs to do anything** to keep building. Subclasses
(`SpectrumRegionEditor`) inherit both and need nothing either.

**What it is.** Everything a user changes on the display with the mouse, as a
value: the avg/peak detector, the window size, the temporal averaging and its
frame count, the dB and frequency windows, and which traces the legend hides.
The traces, the colours and the SPL calibration are not part of it: the host
sets those up itself.

**Why.** A display lives as long as its editor, so closing a plugin editor used
to reset all of it. The host keeps what `getViewState()` returns (typically in
its destructor, since the display has no change callback) and hands it to
`setViewState()` once the traces are added. Restore only a state taken from a
display: a default-constructed `ViewState` carries the class defaults, which
`setDbRange()` may have moved. `setViewState()` leaves a locked window size
alone and ignores hidden flags beyond the current trace count.

**Per project:** SuperMoTo is the first consumer (the matrix view's analyzer
and the calibration pane's spectrum keep their view when the editor closes).

---

## `components/ChecklistPopup.h` — a new component, not a change

Purely additive: a new header-only `fxme::ChecklistPopup`, included by the
module umbrella. No existing symbol touched, so **no consumer needs to do
anything** to keep building.

**What it is.** A title, an optional wrapped description, a list of rows
(a few text columns each, with a checkbox in front) and All / None / Cancel /
OK. `onOk` receives the checked state of every row; Cancel, Escape and a click
outside the callout call nothing, so a host never has to undo anything. An
optional `validate` callback returns the reason a selection is refused, which
disables OK and is shown in place of the "n of m checked" summary. A click
toggles a row, shift/cmd-click selects a range for Space to toggle, Return
presses OK, and each row's tooltip shows all its columns in full.

**Launching.** `ChecklistPopup::showAsCallOut (std::move (popup), anchor)`
puts it in a `juce::CallOutBox` inside the anchor's top-level component, so
it stays within a plugin editor. It also closes itself inside a
`juce::DialogWindow` launched with `LaunchOptions::launchAsync`. There is no
synchronous variant, deliberately: a plugin must not run a modal loop.

**Colours** come through `setColours()`, with the same dark defaults as
`InfoButton` plus a `warning` colour for the refusal reason. The buttons take
the host's look-and-feel by inheritance, like any child component.

**Per project:** SuperMoTo is the first consumer (Group analysis, choosing
which measurement runs of a loaded folder feed the analysis).

---

## `math/DenseLinearAlgebra.h` — `symmetricEigenSolve`, and the projected problem stops dominating

Additive: one new function, plus two loops rewritten inside
`subspaceEigenSolve`, which now calls it in place of `jacobiEigenSymmetric`.
**No consumer API change.** The same call returns the same modes, three times
faster on a fine mesh.

**Why.** Profiling the modal computation while fixing a progress bar turned up
something the architecture did not suggest. At Grid 32 (n = 2195, 256 modes,
block size p = 384) `jacobiEigenSymmetric` on the projected p-by-p problem was
**78% of the entire computation**, and the serial dense block containing it 88%.
Everything the finite-element side does (assembly, the profile factorisation,
the inverse-power solves, the sparse products) came to under 7% between them.
All the effort the sparse path spends was going into feeding a small dense
problem that then cost seven times as much as everything else put together.

Cyclic Jacobi costs `O(p^3)` per sweep and needs of the order of ten sweeps.
Householder tridiagonalisation followed by implicit-shift QL is a single pass of
that order.

| New function | What it is |
|---|---|
| `fxme::math::symmetricEigenSolve (double* a, double* V, int p)` | the same contract as `jacobiEigenSymmetric`: eigenvalues on the diagonal of `a`, eigenvectors as the columns of `V`, unordered |

`jacobiEigenSymmetric` is **not** deprecated and is not going anywhere. It is
the reference the new routine is tested against, and it is its fallback: the
reduction runs on the output buffer, so the input matrix is still intact, and a
QL that fails to converge falls back to Jacobi rather than returning an error
for the caller to handle. The new routine therefore always returns the
decomposition.

**What it measures.** Same machine, same meshes, the default ellipse:

| Grid | n | modes | before | after | |
|---:|---:|---:|---|---|---|
| 16 | 554 | 92 | 196 ms | 132 ms | 1.5x |
| 24 | 1243 | 207 | 3.26 s | 1.34 s | 2.4x |
| 32 | 2195 | 256 | 10.9 s | 3.21 s | 3.4x |

The routine on its own, against Jacobi on the same matrix: 5.9x at p = 120,
**19.6x at p = 384**. The end-to-end figure is smaller because the bottleneck
moves rather than disappearing.

**A third of that was cache, not arithmetic**, and it is the part worth knowing
before touching the file. Both cubic loops (unrolling the Householder
reflections into the accumulated transform, and the QL Givens rotations) walk
*columns* of the transform in their textbook form, which in row-major storage is
a stride of p and a cache miss per element. Holding the transform transposed, by
eigenvector rather than by component, makes both contiguous for two `p^2`
transposes. That alone was 158 ms to 113 ms at p = 384, and it is the reason the
reduction is split into `reduceToTridiagonal` and `accumulateReflections`: the
transpose happens between them, and neither half is useful without the other.

**Two triangular solves in `subspaceEigenSolve` went the same way**, once the
profile promoted them. Forming `B = L^-1 Ap L^-T` and back-substituting the
Ritz vectors both solved one column at a time, walking the Cholesky factor with
a stride of p; both now solve all p columns at once, a row at a time. The
division by the diagonal is kept as a division rather than a multiplication by a
reciprocal, which costs `p^2` divisions out of `p^3/2` flops and buys
**bit-identical output**, verified. Worth about 11%.

**One behavioural note.** A different algorithm rounds differently, so the modal
eigenvalues are no longer bit-identical to the Jacobi ones. They agree to
**4.8e-13** relative across all 141 modes of a Grid 20 solve, six orders below
the 1e-6 the iteration is asked to converge to, and `FxmeCoreMathTests` still
converges in the same 13 iterations to the same 8e-14 against the closed form.
Eigenvector signs are arbitrary in both routines and some do differ; that is a
gauge choice, and mode shapes enter a synthesis as products of pairs.

**Where the time goes now**, same solve, as a share of the sweep:

| | share of the sweep |
|---|---|
| before | Jacobi 78%, `B = L^-1 Ap L^-T` 7%, projection 5%, recombination 5%, rest 5% |
| after | eigensolve 39%, `B = L^-1 Ap L^-T` 20%, projection 16%, recombination 14%, rest 11% |

Balanced, where it used to be one function. The two serial blocks (the
eigensolve and the construction of `B`) are the obvious next target at 59%
between them, while the projection and the recombination are already parallel.
Cutting the block size `p` would reduce all four at once, since every one of
them is `O(p^3)` or `O(p^2 n)`; it is currently `wanted + max(8, wanted / 2)`,
which is generous.

**New test:** `testDenseEigensolvers` in `FxmeCoreMathTests` runs both routines
on the same unstructured matrix and checks that the spectra agree (2e-14), and,
independently of Jacobi, that the QL eigenpairs satisfy `A v = lambda v` (2e-15)
with unit norm (4e-15).

**Per project:** ModalDish is the only consumer of `math/` today and needs no
source change, only a rebuild of `FxmeCore`. Everyone else gains one function
they can ignore.

---

## `progress` callbacks report an estimate rather than an iteration count

Behavioural, no signature change. `ModalOptions::progress` and
`SubspaceOptions::progress` still take a `float` in 0..1 and are still called
from the worker thread. What the number means has changed, and a consumer
displaying it needs no edit.

**Why.** ModalDish's progress bar crept a little and then stood still until the
computation ended. It was reporting faithfully; the trouble was that it reported
two things that had nothing to do with elapsed time.

`computePlateModes` gave the first quarter of its range to degree-of-freedom
numbering, assembly and the factorisation, which together take **0.04%** of a
Grid 32 run (8 ms of 18.5 s). And `subspaceEigenSolve` reported
`(iter + 1) / maxIterations` with `maxIterations` at 60, while solves converge
in six to eight sweeps, so the solver only ever walked an eighth of its own
range. Between them the bar arrived at a quarter in the first frame and then
crossed nine percentage points over the remaining eighteen seconds.

**What changed.** The pre-solve phases now carry 1, 2 and 4% of the range,
which is roughly what they cost. The eigensolver reports the fraction of the
walk to convergence it has made: subspace iteration converges linearly, so the
distance to tolerance falls by a roughly constant factor per sweep and its
logarithm approaches zero in close to a straight line, which self-calibrates to
whatever convergence rate the mesh in hand actually has. The iteration count
stays underneath as a floor for a solve whose distance refuses to fall, the
first sweep (which has no history to estimate from, and is a fifth of the
running time on a large mesh) uses a nominal sweep count, and the reported value
is clamped monotone. An estimate may be wrong; a progress report that goes
backwards is a bug in the eye of whoever is watching it.

The convergence test itself was rewritten as a maximum over the requested modes
rather than a loop short-circuiting on the first failure, because the estimate
needs the worst mode rather than the first bad one. It is the same predicate and
the eigenvalues are unchanged, bit for bit.

**What it measures.** Grid 32, the bar's reading against the fraction of the
run actually elapsed:

| | bar reading / fraction of the run elapsed |
|---|---|
| before | 25% at 0.04% elapsed, then 26% to 34% over the remaining 99.96% |
| after | 16/13, 28/26, 50/39, 68/51, 75/63, 83/76, 90/88, 97/99 |

**Per project:** ModalDish needs no source change (it stores the value in an
atomic and polls it from the editor's timer). Any other consumer of
`computePlateModes` or `subspaceEigenSolve` gets a better estimate for free.

---

## New `acoustics/FemView3DComponent.h` — the plate mesh as a deformed surface

Purely additive: one new component, one new header in the module umbrella.
**No consumer needs to do anything.**

**Why.** `FemViewComponent` draws a mesh and a nodal field flat, as banded
contours. That is the right picture for comparing mode shapes and for pointing
at a position on the plate, and the wrong one for seeing a plate *move*: from
directly above, a bump and a dip differ only in colour. The new component draws
the same mesh and the same field as a heightfield, orbited with click-and-drag.

| Type | What it is |
|---|---|
| `fxme::acoustics::HeightFieldProjection` | orthographic orbit camera over a heightfield — `setViewport`, `setOrientation`, `project(x, y, z, &depth)` |
| `fxme::acoustics::FemView3DComponent` | the component: `setMesh`, `setField`, `setFieldScale`, `setHeightScale`, `setColours`, `setSurfaceColour`, `setShowGrid`, `setOrientation`, `setZoom`, `paintOverlay` |

The setter names deliberately mirror `FemViewComponent`, so a caller already
animating one can feed the other from the same code — ModalDish switches between
them from a combo box and shares its whole field-refresh path.

**Two things worth knowing before using it.**

The mesh is stroked over each facet as it is filled (`setShowGrid`, on by
default). Stroking inside the depth-sorted loop rather than in a pass of its
own is what removes the wireframe's own hidden lines — a nearer facet drawn
later covers the edges behind it, where one pass over all edges at the end
would draw the whole mesh through the plate. Shared edges are stroked twice,
once per adjacent triangle, and that is the mechanism rather than waste: the
stroke that survives belongs to the nearer facet.

Drag orbits, the wheel zooms about the centre of the view. There is no pan:
zooming well in leaves the plate's edges off screen, and turning it is the
gesture that stands in for one. `setZoom` is public so a caller can offer its
own control.

It has **no `onPlateClick`**, and that is not an omission. The drag gesture is
the camera, and more importantly a screen point in a deformed view is not a
plate point: the surface folds over itself, so the mapping is neither
single-valued nor invertible. Anything that needs pointing at belongs in the
flat view. `projection()` is exposed for callers that want to draw *into* the
scene, which is the well-defined direction.

The projection is **orthographic on purpose**. A perspective divide makes the
near edge of a flat plate larger than the far one, which the eye reads as the
plate being wedge-shaped rather than as depth.

`setColours` takes the flat view's four colours so one call themes both, but
the undeflected surface is drawn in a neutral *derived* from the background
rather than in the background itself — a diverging map centred on the
background makes a flat or quiet plate invisible, leaving only its silhouette.
`setSurfaceColour` overrides that neutral.

**Cost** is one `fillPath` per triangle per repaint, software-rendered with a
painter's-algorithm depth sort — exact here, since a heightfield cannot
self-intersect, and it needs nothing but `juce::Graphics`. It scales with the
mesh rather than the window; a few thousand triangles at 30 Hz is comfortable,
and a very fine mesh is better viewed flat.

**Per project:** ModalDish adds two view-selector entries. Any other consumer
gets a new component and can ignore it.

---

## `math/BandwidthOrdering.h`, `math/SkylineCholesky.h` — the factorisation goes sparse too

Additive: two new headers, and `computePlateModes` now renumbers and
factorises inside an envelope on its sparse path. **No consumer API change** —
the same call returns the same modes, considerably faster and far smaller.

**Why.** The previous change made the assembled matrices sparse but left the
shifted operator `A + sigma M` factorised densely, which capped the win at
about 3x. That was not for want of a sparse Cholesky: Cholesky *fills in*, and
the factor of a sparse matrix numbered as a mesh generator happens to produce
it is a dense matrix. The fix is a better numbering, not a cleverer
factorisation.

| Header | Contents |
|---|---|
| `math/BandwidthOrdering.h` | `reverseCuthillMcKee`, `invertPermutation`, `profileSize`, `firstStoredColumn` |
| `math/SkylineCholesky.h` | `SkylineCholesky` — profile (envelope) Cholesky, an `SpdSolver` like the dense one |

Also on `SparseSymmetricMatrix`: `addScaled` (fast path when two matrices share
a pattern) and `values()`.

**Two things to know if you use these directly.**

`reverseCuthillMcKee` returns a permutation and stops. `SkylineCholesky`
factorises whatever numbering it is given and its envelope is only narrow if
someone made it so — handing it an unordered matrix is not wrong, merely
pointless. Where to apply the permutation is a real decision: for a
finite-element assembly it belongs in the degree-of-freedom map, before
anything is assembled, so that every matrix, every eigenvector and every
exported nodal value is in the new numbering already and nothing is permuted
back. `PlateModes.cpp` does exactly that, in four lines. Applying it closer to
the solver means threading it through each of those steps, which is how one
gets plausible-looking wrong eigenvectors.

`SkylineCholesky::solveInPlace` is `const` and uses no scratch, so any number
of threads may solve different right-hand sides against one factor at once —
which is what a block eigensolver wants, and why the permutation is not applied
there.

**What it measures.** Same machine, same meshes, dense against the current path:

| n | modes | dense | sparse + profile | |
|---:|---:|---|---|---|
| 2149 | 64 | 13.1 s / 125 MB | 0.45 s / 7 MB | 29x / 17x |
| 3841 | 128 | 114.8 s / 419 MB | 3.6 s / 25 MB | 32x / 17x |
| 6029 | 128 | 335.5 s / 1.0 GB | 5.5 s / 39 MB | 61x / 26x |
| 15381 | 256 | (7.6 GB, would not run) | 48.4 s / 196 MB | |
| 23865 | 256 | (18.2 GB, would not run) | 83.8 s / 309 MB | |

The gain is bigger than the `O(n^3/3)` factorisation alone explains, because
the factorisation was never the expensive part: the `p` triangular solves *per
iteration* were, and they drop from `O(n^2)` to `O(n^1.5)` with it. Nothing in
the solve is quadratic in `n` any longer, and the leading term is now the
iteration block, `4 p n` doubles — so cost is set by the number of modes asked
for, not by the mesh.

**One behavioural note.** Changing the elimination order changes the rounding,
so sparse and dense no longer agree bit for bit end to end. They agree to
whatever the iteration was asked to converge to, and the split is sharp: on a
24-mode solve the first twelve (held to 1e-6) agree to 1e-14 in the eigenvalue
and 4e-6 in shape, while the last few (entitled to 1e-4) differ by 1e-5. The
storage layer is still bit-identical — that claim was about `multiply`, and
still holds.

**New test target:** `FxmeCoreMathTests` in `core/tests/`, covering the math
layer against closed-form answers with no acoustics involved.

**Per project:** ModalDish needs no source change. Its Grid knob stops at 48 for
a reason that no longer exists (the dense solver needed 737 MB there), so that
cap is now a product decision rather than a numerical one.

---

## New `core/FxmeTools/math/` — linear algebra split out of the plate solver, and sparse matrix storage

Additive, with one behavioural default changed inside `computePlateModes`.
**No consumer API breaks**, but the plate solver now stores its matrices
sparsely by default, which changes its memory footprint (down) and its speed
(up) without changing a single returned number.

**Why.** `acoustics/PlateModes.cpp` had grown a private dense linear algebra
library inside its anonymous namespace: Cholesky, symmetric matrix-vector
product, Jacobi eigensolver, a 6x6 inverse, a thread splitter, and a subspace
iteration. None of that is about plates, all of it is generally useful, and
keeping it hidden meant it could not be tested, reused or replaced
independently of the physics.

It now lives in `core/FxmeTools/math/`:

| Header | Contents |
|---|---|
| `math/LinearOperator.h` | `SymmetricOperator`, `AssemblableMatrix`, `SpdSolver` |
| `math/DenseLinearAlgebra.h` | `DenseSymmetricMatrix`, `DenseCholesky`, `choleskyFactorInPlace`, `jacobiEigenSymmetric`, `invertMatrix<N>` |
| `math/SparseMatrix.h` | `SparsityPattern`, `SparsityBuilder`, `SparseSymmetricMatrix` |
| `math/SubspaceEigensolver.h` | `subspaceEigenSolve (A, M, shiftedSolver, options)` |
| `math/ParallelFor.h` | `parallelFor`, `defaultWorkerCount` |

The eigensolver never sees a matrix: it multiplies through
`SymmetricOperator` and solves through `SpdSolver`. That is what makes the
storage a call-site choice rather than a rewrite.

**What changed behaviourally.** A Morley plate element couples each degree of
freedom to about eleven others whatever the mesh density, so the assembled
matrices were mostly zeros in dense storage. `ModalOptions::storage` now
selects `MatrixStorage::sparse` (the default) or `MatrixStorage::dense`, and
`ModalResult` reports `solverBytes` (measured, not estimated) and
`storageUsed`.

The shifted operator `A + sigma M` is still factorised densely, so the working
set went from `4 n^2` doubles to `n^2` plus the iteration block, rather than
the two orders of magnitude a sparse factorisation would give. Measured back
to back, same mesh both ways:

| n | modes | dense | sparse |
|---:|---:|---|---|
| 2149 | 64 | 13.1 s / 125 MB | 7.3 s / 36 MB |
| 3841 | 128 | 114.8 s / 419 MB | 59.9 s / 122 MB |
| 6029 | 128 | 335.5 s / 1.0 GB | 171.0 s / 287 MB | Making the factorisation
sparse as well (bandwidth-reducing ordering plus a profile Cholesky) is the
next step, and it plugs in as another `SpdSolver` with nothing else moving.

Both paths produce **bit-identical** results, not merely equal-to-round-off
ones: compressed rows keep their column indices sorted, so a sparse row walk
sums the non-zeros in the same order a dense row walk does. ModalDish's
`FemTests` asserts this, which turns "the two storage paths agree" into a test
sharp enough to catch an indexing slip.

**Per project:** ModalDish is the only consumer of `acoustics/` so far and needs
no source change — the default simply got cheaper. A consumer wanting the old
behaviour exactly sets `options.storage = MatrixStorage::dense`. Anything that
needs a symmetric generalized eigenproblem solved can now use `math/` directly
without pulling in the plate code.

---

## `acoustics/FemViewComponent.h` — `setFieldScale()`, and a field that can animate

Purely additive: one new method, and an internal rewrite of the rasteriser.
The default behaviour is unchanged, so **no consumer needs to do anything.**

**Why.** ModalDish now draws the live plate displacement in the same contour
view it draws mode shapes in, refreshed from a 30 Hz timer. Two things in
`renderFieldImage()` made that impossible:

- it normalised every field on its own maximum, which is right for a still
  picture (a mode shape has no natural scale) and wrong for an animation:
  a decaying ring would look eternal and silence would come up as amplified
  noise. `setFieldScale (maxAbsValue)` lets the caller hold the reference
  across frames; `0`, the default, keeps the old self-normalisation.
- it cost a `std::round`, a `std::pow` and a `Colour` interpolation per
  *pixel*, plus a fresh `juce::Image` allocation per update. The colour map
  is quantised into `2*levels-1` bands, so those colours are now built once
  per render into a `PixelARGB` table and looked up, written straight through
  `BitmapData::getPixelPointer`, into an image that is reused whenever the
  size has not changed.

The visible output is identical band for band; only the cost and the
normalisation control changed.

**Per project:** ModalDish is the only consumer of `acoustics/` so far. Any
future one gets the speed-up for free and can ignore `setFieldScale()`.

---

## `components/FxmeNumberBox.h` — a new control, not a change

Purely additive: a new `fxme::FxmeNumberBox` component, registered in the
module manifest. No existing symbol touched, so **no consumer needs to do
anything** to keep building.

**Why.** Mango's denser effect panels (Grain, Gater, AuxSend and others
picked up several new knobs each in the recent std-deviation work) started
running into knobs too small to keep their name and value legible. A
`FxmeSlider` subclass — a bordered box with the parameter's name and value as
text and a thin fill strip along the bottom, dragged like a rotary knob
(`RotaryVerticalDrag`'s relative delta mapping, not a linear track's absolute
position, which would make a box this small unusably twitchy) and right-click
editable exactly like `FxmeSlider` already is. `paint()` is the only thing
it overrides; attachments, ranges, `setCentralValue()`, `setShowLabel()`
are all inherited.

**Drop-in for an existing knob.** It reads the same `Slider` ColourIds a
knob already has themed — `rotarySliderFillColourId` (body),
`rotarySliderOutlineColourId` (border), `trackColourId` (fill strip),
`thumbColourId` (value text) — so swapping `fxme::FxmeSlider` for
`fxme::FxmeNumberBox` in a consumer is a type change, not a re-theming; any
existing per-control accent-colouring helper keeps working unchanged.

**Per project:** Mango is the first (only, so far) consumer. Nothing else
uses it yet.

---

## `GrainLooper::triggerForPeriod()` — exact-period loops

Purely additive: `trigger()` and `setCrossfade()` are unchanged, so **no
consumer needs to do anything.** New method only, on `dsp/GrainLooper.h`
(core).

**Why.** `trigger()`'s instance *period* is the recorded length minus the
crossfade (see the class comment), not the recorded length itself — by
design, for the overlap that keeps the grain train at unity gain through the
seams. A caller that wants the loop to land exactly on a beat, or exactly on
a pitch, gets one fade's worth of drift instead. This was found auditing
Mango's block-duration sync, and confirmed worse than expected in Bloom:
Bloom's MIDI-tracking grain mode (`grainStep[k] = 1/hz`, `BloomEngine.cpp`)
sets the recorded length to a note's exact period with no crossfade
compensation (it runs on the class's 30 ms default). For any note above
~16.7 Hz — i.e. the entire practical range, including the bottom of an
88-key keyboard — `setCrossfade`'s own half-grain clamp collapses the fade to
exactly half the recorded length, so the loop period is exactly half the
requested one and the effect plays **one octave sharp** of the note held, not
a few cents off.

**`triggerForPeriod (periodSeconds, fadeSeconds)`** records
`periodSeconds + fadeSeconds` and sets the crossfade to match, cancelling the
offset; the fade is capped to `periodSeconds` first so a disproportionately
long fade against a short period shortens the fade rather than reintroducing
a wrong period. Callers that want the current "close, minus one fade"
behaviour keep calling `trigger()` — this is a new option, not a replacement.

**Per project:**

- **Mango** — `GrainDupEffect` switches to it (see the per-project table).
- **Bloom** — **not touched.** Its MIDI-tracking mode is a full octave sharp
  today, confirmed as an existing bug, but its output is still musically "in
  tune" (an octave is a consonant interval), and the fix wasn't applied
  because it's a live, presumably-in-use parameter and this needed thinking
  through first (Bloom's own multi-take staggered scheduling, keyed off the
  *current* period-shortening behaviour in ways not fully understood from
  outside the project, made a blind fix risky). Revisit deliberately, as its
  own piece of work, when picking Bloom back up — don't fix it as a side
  effect of something else.

---

## Licensing split (2026-08-22)

**The most consumer-visible change in this file, and the only one with legal
rather than technical consequences.** The two halves now carry different terms:

| half | SPDX |
|---|---|
| `core/` | `LGPL-3.0-or-later` (unchanged) |
| `FxmeTools/` | `AGPL-3.0-or-later OR LicenseRef-FXME-Commercial` (was LGPL) |

`core/` is framework-free and enforced to stay that way, so it is not a JUCE
derivative and its licence is independent of the framework's. `FxmeTools/` only
builds against JUCE, so it mirrors JUCE 8's own dual licence rather than
fighting it. Full reasoning in `LICENSE.md` at the repository root.

**Nothing breaks at compile time, and no code changed.** What changed is what a
consuming plugin may be distributed under:

- A plugin links the JUCE half, so distributing it means either releasing it
  under the AGPLv3 with sources, or holding both a commercial JUCE licence and
  commercial terms for this module.
- **The plugins in this family currently declare LGPL-3.0 in their own LICENSE
  files and READMEs.** That is now inconsistent with the module they link, and
  each project needs its own decision. This repository cannot make it for them,
  and none of them was edited.
- A target that links **only** `FxmeCore` takes on no JUCE obligation at all and
  needs only the LGPL. Headless tests, offline renderers, Pure Data externals
  and console tools are all in that category. This is the case the split was
  built to make possible, and it is the reason the auxiliary targets were worth
  wiring to `FxmeCore` rather than to the whole module.

A file promoted from `FxmeTools/` into `core/` is re-licensed from
AGPL/commercial to LGPL as part of the move; the header must be changed to
match. See the submodule's `CLAUDE.md`.

## The core/shell split (branch `fxme-core-split`)

FxmeTools is now two halves: `core/`, which has no JUCE at all, and
`FxmeTools/`, the JUCE module. See `core/README.md` for the design and the
repository `CLAUDE.md` for the working rules.

### What did NOT change

**The include spelling.** `<FxmeTools/dsp/Biquad.h>` still resolves whether the
header ended up in core or stayed module-side, because `core/` is a second
include root. No consumer include was edited, and none should be — do not
"fix" an include to point at `core/`.

### Required in every consumer: link FxmeCore

Core is a real static library, so it has to be added and linked. Consumers
going through `fxmetools_attach()` get this for free — it is already wired into
`cmake/FxmeTools.cmake`. Consumers that register the module directly need:

```cmake
# <FXME> is wherever the submodule sits: lib/FxmeTools in most projects,
# Source/libs/FxmeTools in TeAr.
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/<FXME>/core FxmeCore)
juce_add_module(${CMAKE_CURRENT_SOURCE_DIR}/<FXME>/FxmeTools)
target_link_libraries(FxmeTools INTERFACE FxmeCore)   # module sources include core headers
```

and `FxmeCore` in the target's own `target_link_libraries`.

**The trap:** any target that reaches FxmeTools headers *without* going through
`fxmetools_attach()` — a headless test executable, a console tool — has its own
include roots and will stop finding whatever moved into core. SuperMoTo had
three such targets. Give them `${FXMETOOLS_ROOT}` and link `FxmeCore`.

### Source-breaking: `MidiTools` moves into core

`midi/MidiTools.h` is now a core header. It had been the largest remaining
piece of pure music theory stuck on the JUCE side, blocked by nothing but its
text and container types — no file, no image, no `ValueTree` — so it needed
substitutions rather than an abstract interface.

Three new core primitives carry it, and they are worth knowing about because
everything promoted after this will use them too:

| type | header | what it is for |
|---|---|---|
| `fxme::StringRef` | `<FxmeTools/util/StringRef.h>` | a string *parameter*. Converts implicitly from `juce::String`, `std::string` or a literal, so call sites do not change |
| `fxme::ArrayView<T>` | `<FxmeTools/util/ArrayView.h>` | a read-only sequence, in or out. Converts implicitly from `juce::Array<T>` and `std::vector<T>`, and answers to `isEmpty()`, `size()`, `indexOf()` and `[]` the way `juce::Array` does |
| `fxme::trim`, `toLower`, `endsWith`, … | `<FxmeTools/util/StringUtils.h>` | the parsing operations, on `StringRef`, returning `std::string` |

`StringRef` and `ArrayView` use the same structural-conversion trick as
`AudioBufferView`: they detect the JUCE type by its shape (`toRawUTF8()` /
`data()` + `size()`) without including anything from JUCE. That is why almost
nothing had to be edited.

**What actually breaks.** Only the return types, and only where the result is
used as a JUCE type rather than passed straight on:

| was | is now | fix |
|---|---|---|
| `Scale::getScaleTypeNames()` → `juce::StringArray` | `Scale::scaleTypeNames`, `Scale::numScaleTypes` | `juce::StringArray (Scale::scaleTypeNames, Scale::numScaleTypes)` — same as `Lfo` above |
| `Chord::getSortedSet()` → `juce::SortedSet<int>` | `std::vector<int>`, sorted and duplicate-free | assign to `auto` |
| `Chord::getName()` → `const juce::String&` | `const std::string&` | `==` against a literal still works; `.isEmpty()` becomes `.empty()` |
| `getNoteName`, `getFrenchChordName`, the four `getRandom*` → `juce::String` | `std::string` | `juce::String` constructs from it implicitly, so only `.isEmpty()`-style calls on the result need an edit |
| `euclidianRythm()` → `juce::Array<bool>` | `std::vector<char>` | `for (bool b : …)` is unchanged; `std::vector<bool>` was avoided because its proxy references behave unlike every other vector here |
| `isChordEqual (Collection, …)` | `isChordEqual (ArrayView<int>, …)` | it had no callers; a `juce::Array` still binds |

`Scale::getNotes()`, `Chord::getDegrees()` and `Chord::getRawNotes()` return
`ArrayView<int>` instead of `const juce::Array<int>&`, which is deliberately
*not* in that table: every call site kept compiling, including
`for (int n : …)`, `.isEmpty()`, `.size()`, `.indexOf()` and `const auto&`
binding. Binding `const auto&` to the returned view is safe — it extends the
temporary's lifetime, and the view points into a member that outlives it. What
does not work is storing one past the owner's lifetime; use it, do not keep it.

Two JUCE-side signatures moved with it, both inside this repository:

- `ScaleKeyboardComponent::update()` takes `fxme::ArrayView<int>` for its scale
  and input notes, so a core `Scale` binds to it directly. A `juce::Array`
  still converts, so no caller changed.
- `Arpeggiator` needed one edit, at the `getSortedSet()` call.

Also new: `fxme::systemRandom()` in `<FxmeTools/util/Random.h>`, a thread-local
shared generator for free functions with no instance to hold one. Anything
running per block should still own a `Random` member.

Only TeAr uses any of this, and it needed exactly one line changed — the
`scaleType` parameter's name list.

### Source-breaking: `Lfo` choice lists

Three functions returning a JUCE string container became string literals plus a
count, so the header could stop depending on JUCE. `MidiTools` above did the
same thing to `Scale::getScaleTypeNames()` later, for the same reason:

| was | is now |
|---|---|
| `Lfo::shapeChoices()` | `Lfo::shapeNames`, `Lfo::numShapes` |
| `Lfo::syncRateChoices()` | `Lfo::syncRateNames`, `Lfo::numSyncRates` |
| `Lfo::syncDivisionChoices()` | `Lfo::syncDivisionNames`, `Lfo::numSyncDivisions` |

One line per call site, because `StringArray` already has a matching
constructor:

```cpp
// before
auto shapes = fxme::Lfo::shapeChoices();
// after
juce::StringArray shapes (fxme::Lfo::shapeNames, fxme::Lfo::numShapes);
```

The names stayed in core rather than moving JUCE-side because they index into
`syncRateBeats()` and `syncDivisionBeats()`, which are core. Each beats table
now carries a `static_assert` tying its length to the matching name list.

### Behavioural: `fxme::Random` default seeding

Not a compile error — read this one even if everything builds.

`fxme::Random()` originally seeded from a fixed constant, so every instance in a
process and every run produced the identical stream. JUCE's default constructor
seeds randomly. Two noise sources sharing a sequence are not independent noise:
they sum coherently, +6 dB instead of +3, and collapse to the centre of the
image instead of spreading.

`fxme::Random()` now seeds from a process-wide counter, the object's address and
the clock, as JUCE's does. `fxme::Random(seed)` is unchanged and remains exactly
reproducible.

Two consequences:

- **Anything that default-constructed and relied on a repeatable stream no
  longer gets one.** Nothing currently does; use `Random(seed)` if you need it.
- **`Random(seed)` produces a different sequence than JUCE's `Random(seed)` for
  the same seed** — same LCG family, so identical statistical character, but a
  different stream. Only matters where a specific rendering was being matched.

The default constructor reads a clock, so construct at prepare time, not on the
audio thread. The seeded constructor stays audio-thread safe.

### Silent, but worth knowing

- **`AmbixToStereo::process`** now takes `ConstAudioBufferView` / `AudioBufferView`
  instead of `AudioBuffer<float>` references, and **`CracksGenerator::prepare`**
  takes `fxme::ProcessSpec`. Both convert implicitly from the JUCE types, so no
  call site changes. This is by design — do not add adapters or overloads.
- **Leak detectors were removed** from `RmsMeter`, `SignalGenerator`,
  `SpectralBandSplitter`, `SpectrumAnalyzer`, `SynchronizedSweep` and
  `WaveformTap`, which have no core equivalent. The classes are still
  non-copyable, via deleted copy operations. Debug-time leak reporting for these
  is gone.
- **`SpectrumAnalyzer` and `SpectralBandSplitter` now share `fxme::RealFft`.**
  Their levels match because both use the same transform with the same scaling
  — the reason the splitter originally used JUCE's FFT. That coupling is real
  and would break silently: if you change the FFT under one, check the other.
- **`WaveformTap::getTotalPushed()`** returns `std::int64_t` rather than the JUCE
  alias. Same type; the spelling changed.

### New in core, available to everyone

`fxme::Fft` / `fxme::RealFft` (radix-2, JUCE's exact semantics — natural bin
order, forward unscaled, inverse scaled by 1/N; no size ceiling, unlike WDL's
32768; `RealFft` has since moved onto WDL up to that ceiling, see above),
`fxme::SmoothedValue` (linear, JUCE's ramp arithmetic step for step),
`fxme::AudioBuffer` (owning counterpart to `AudioBufferView`), `fxme::StringRef`
+ `StringUtils.h` and `fxme::ArrayView` (see the `MidiTools` section above),
`fxme::systemRandom()`, and the existing `Math.h` / `Random.h` /
`ProcessSpec.h` helpers.

---

## Per-project checklist

**Fourteen** projects on this machine embed FxmeTools: eleven directly, and
three that reach it *through FxmeFX*. **Nothing breaks in any of them until its
submodule pointer moves forward** — the split is only visible once a project
bumps. So the breakage arrives one project at a time, months apart, which is
what this file is for.

As of 2026-08-20, ten are through plus this repository's own test suite. The
four outstanding ones are all direct consumers that wire the module by hand
(AmbiProbe, AmbiRR2, Bloom, Localizer); they are also the only ones left that
need real CMake work rather than a pointer bump.

### Direct consumers

Their own `.gitmodules` names FxmeTools.

| project | submodule path | state | last built against the split |
|---|---|---|---|
| AmbiProbe | `lib/FxmeTools` | CMake safe, **never built** | — |
| AmbiRR2 | `lib/FxmeTools` | CMake safe, **never built** | — |
| Bloom | `lib/FxmeTools` | CMake safe, **never built** | — |
| Dede | `lib/FxmeTools` | done (wired by hand) | 2026-08 |
| Dynette | `lib/FxmeTools` | done (wired by the helper), **not built yet** | — |
| ModalDish (was FemPlate) | `lib/FxmeTools` | done | 2026-08 |
| FxmeFX | `lib/FxmeTools` | done (Pd externals needed core) | 2026-08 |
| Localizer | `lib/FxmeTools` | CMake safe, **never built** | — |
| Mango | `lib/FxmeTools` | done | 2026-08 |
| Neorix | `lib/FxmeTools` | done | 2026-08 |
| SuperMoTo | `lib/FxmeTools` | done | 2026-08-20 |
| TeAr | `Source/libs/FxmeTools` | done | 2026-08-20 |

### Transitive consumers, through FxmeFX

**These do not appear in any search for a FxmeTools submodule.** They embed
FxmeFX and use the FxmeTools nested inside it, reaching it as
`<FxmeFX path>/lib/FxmeTools`. They also compile FxmeFX's effect sources
straight into their own target by path, so they inherit its source changes too.

| project | FxmeFX at | reaches FxmeTools as | state | last built against the split |
|---|---|---|---|---|
| Camshaft | `lib/FxmeFX` | `lib/FxmeFX/lib/FxmeTools` | new (2026-10-09), wired by the helper, **not built yet** | — |
| FlowSynth | `lib/FxmeFX` | `lib/FxmeFX/lib/FxmeTools` | done | 2026-08-20 |
| FxmeSampler | `FxmeFX` | `FxmeFX/lib/FxmeTools` | done | 2026-08-20 |
| Mechanodd | `lib/FxmeFX` | `lib/FxmeFX/lib/FxmeTools` | done | 2026-08-20 |

All three are through. What each actually cost, because the spread is the
interesting part:

- **FxmeSampler**: one submodule pointer. No source edit, no CMake edit. All
  four of its targets (three kits plus the `FxmeSamplerDev` host) already called
  `fxmetools_attach()`, so `FxmeCore` arrived on its own.
- **Mechanodd**: one pointer plus two lines. Its `ModEngine` wrapped
  `Lfo::shapeChoices()` and `syncRateChoices()` behind its own accessors, so
  fixing the two forwarders fixed all five call sites.
- **FlowSynth**: one pointer, four source edits and a CMake change. Its
  `ModEngine` has the same two forwarders, but two further call sites bypass the
  wrapper and reach `fxme::Lfo::syncRateChoices()` directly
  (`Analysis/AnalysisBank.cpp`, `UI/AnalysisPanelComponent.cpp`). Its
  `FlowSynthVideoTest` console target also compiles a FxmeTools source by path
  with only the module include root, so it gained `${FXMETOOLS_CORE_DIR}` and
  `FxmeCore` — preventative, since nothing it compiles reaches core today.

**Two traps specific to the transitive layout.** A grep for `shapeChoices` in
FlowSynth returns sixteen hits, but eleven belong to its own
`params::shapeChoices()`, which names terrain shapes and has nothing to do with
the LFO: match on `fxme::Lfo::` rather than the bare name. And because these
projects compile FxmeFX's effect sources by path, a bump brings effect
*behaviour* changes as well as library ones (IR loading moved off the audio
thread, the shared biquad, the look-and-feel retrofit), which no compiler
checks. Load one in a DAW after bumping.

Two things follow that do not apply to the direct consumers:

- **The bump is two levels deep, and it is ordered.** They pin FxmeFX, which
  pins FxmeTools. FxmeFX has to commit and push its own FxmeTools pointer
  before any of them can pick the split up at all — so FxmeFX is a hard
  prerequisite, not merely "one of the fourteen".
- **Their wiring is already right.** All three
  `include(.../lib/FxmeTools/cmake/FxmeTools.cmake)` and call
  `fxmetools_attach()`, so `FxmeCore` arrives with no CMake edit. That makes
  them *less* work than AmbiProbe and friends, not more — what remains is the
  renamed-API sweep and a build.

To find every consumer, search `.gitmodules` for FxmeTools **and** FxmeFX. A
search for FxmeTools alone finds eleven of the fourteen, which is how these
three were missed on the first pass.

Not consumers, despite using the `fxme::` namespace: MoTo, Vibe, MapSynth,
Mercator, PictOSC, VanDerPol, 3body-problem and Gloubiboulga. Those are
Projucer-era projects on the predecessor library FxmeJuceTools, and are
untouched by any of this.

**"CMake safe" is a claim about wiring, not about sources.** It means the
project includes `cmake/FxmeTools.cmake` and so gets core with no edit. It says
nothing about whether a renamed API breaks a call site, and that is the failure
mode that actually bites: the `Lfo` rename went through five consumers cleanly
and then broke this repository's own test suite, which only TeAr builds. Treat
the four never-built projects (AmbiProbe, AmbiRR2, Bloom, Localizer) as
unverified.

"Safe" means the project does `include(.../cmake/FxmeTools.cmake)`, which adds
the core subdirectory and hangs it off the module, so linking `FxmeTools` pulls
core in with no edit. Calling `fxmetools_attach()` is not required for this —
merely including the helper is enough.

"Breaks" means the project calls `juce_add_module()` directly and never includes
the helper, so it never gets core at all. Those three need the three lines above.

### The auxiliary-target trap

Worth checking in any project, because it is invisible until it bites: a target
that reaches FxmeTools headers **without linking the module** — a console test,
an offline render check — has its own include roots and stops finding whatever
moved. Linking `FxmeCore` fixes it, or add the second root by hand.

Known instances: SuperMoTo had three (fixed). FxmeFX had thirteen — every one
of its Pure Data externals (fixed). Mango has two. ModalDish had one, whose
case was worse than a missing header (fixed) — see below.

The FxmeFX case is the one worth internalising, because the target was *right*
to avoid the JUCE module and still broke. A Pd external is headless DSP: it
deliberately omits `FxmeTools` and reached the header-only helpers through a
bare `lib/FxmeTools` include dir. That dir covers the module half only, so every
migrated header disappeared from it at once. The fix is not to add a second
include path but to link `FxmeCore` — DSP without a framework is exactly what
core is, so a Pd external is its ideal consumer. One line in the shared helper
covered all thirteen.

**Rule of thumb:** if a target uses FxmeTools DSP but not FxmeTools GUI, it
should link `FxmeCore`, not add include paths.

### Per project

**SuperMoTo** — done. Three offline test targets were given `${FXMETOOLS_ROOT}`
and `FxmeCore` explicitly. Builds and runs; `Tests/SweepTest` passes against
`fxme::Fft`. One open item: it uses `fxme::SignalGenerator` in `SplMeterEngine`,
so its stimulus noise differs from before — not a regression, but worth a listen.

**Dede** — done. Registers the module directly, so it was wired by hand.
`Reverb.h`, previously an uncommitted file in Dede's own checkout, is now in
core. Compiles, links and runs.

**FxmeFX** — migrated and building; **not yet committed or listened to**.

Two changes were needed. Twelve `Lfo` call sites across six files (Chorus,
Flanger, Phaser — each a processor and a component), the split's only
source-breaking change. And `Source/PdCommon/PdExternal.cmake` now links
`FxmeCore`, which fixed all thirteen Pure Data externals at once — see the
auxiliary-target trap above; `<FxmeTools/dsp/VuMeter.h>` was what broke first.

The plugin CMake itself needed nothing: including `cmake/FxmeTools.cmake` was
already enough, even though FxmeFX never calls `fxmetools_attach()`.

Result: 13 plugins and 13 Pd externals build clean. As the heaviest user of
`dsp/` it exercises far more of the moved code than SuperMoTo or Dede, which
makes it the strongest evidence the split is sound — but it is a compile, not a
listen. Chorus, Flanger and Phaser drive `ModLfo`/`Lfo`, and Freeze drives
`SpectralFreeze`; those are worth hearing before the branch merges.

**ModalDish** (renamed from FemPlate in 2026-08) — done. It was the
worst-affected: it needed the CMake wiring, *and* its `FemTests` target
compiled two FxmeTools sources by path:

```cmake
lib/FxmeTools/FxmeTools/acoustics/FemMesh.cpp
lib/FxmeTools/FxmeTools/acoustics/PlateModes.cpp
```

Both had moved to `core/FxmeTools/acoustics/`, which failed as a missing *file*
at configure time rather than as a missing header — a louder failure than the
rest, at least. Fixed by linking `FxmeCore`, which already compiles both, and
deleting the two lines rather than repointing them. All four of its test
targets now link `FxmeCore` on their own line.

It is still the only consumer of `acoustics/`, and it has since contributed
back to it: `simplifyPolygon` / `simplifyPolygonTo` in `FemMesh` (closed-polygon
Douglas-Peucker, used to take a 128-point spline outline down to something a
person can drag by hand) came out of its shape editor, with
`tests/CoreGeometryTests.cpp` alongside.

**Mango** — done. Plugin, Standalone and VST3 all link (0 undefined symbols,
core archive members verifiably pulled into the bundle), and both test suites
pass: `ctest` 2/2, 26,769 checks. Its CMakeLists and test fixes were left
uncommitted for the author to land.

The most core-dependent consumer so far: *every* FxmeTools header it uses — the
dsp/ kernels, DeterministicRandom, the midi/ sequencing, SpectralFreeze — has
moved to core. It needed the three CMake lines, plus `FxmeCore` on `MangoTests`.
`MangoRenderTest` needed nothing: it links the module and gets core transitively.

`MangoTests` is worth noting as the third distinct shape of the auxiliary-target
trap. SuperMoTo's were JUCE console apps; FxmeFX's were Pd externals; Mango's is
a plain `add_executable` with **no JUCE linked at all** — "unit tests for the
JUCE-free pieces". That is core's ideal consumer, and linking `FxmeCore` is not
a workaround there but the natural expression of what the target already was.

Its seed-determinism test is **not** affected by the `fxme::Random` change, now
confirmed by running it: Mango draws through `fxme::detrand::u01 (seed, lane,
block, draw)`, a pure function of its arguments, which moved to core untouched.

Two `MangoTests` failures surfaced, **both pre-existing and unrelated to the
split** — proven by running the identical test source, flags and `fft.o` against
Mango's pre-sync FxmeTools (`bb324dd`), where they failed on the same two lines.
Both are now resolved, but in opposite ways, and the difference is the point:

- `testDownsampler` was a **real bug, since fixed**. `Downsampler.h` latched on
  the *last* sample of each group instead of holding from the first
  (0,0,0,**3**,3,3,3,**7**… where the test wants 0,0,0,0,**4**,4,4,4…): with
  `phase` starting at 1 so the first input is taken immediately, incrementing
  before the test left `phase` at `inc` rather than `0`, costing the opening
  group a sample. Fixed by latching before advancing. **This changes how the
  decimator sounds** — one sample per group — so presets leaning on the old
  timing shift slightly.
- `testSpectralFreezeMulti`: `rmsRatio = 0.3909` against a required 0.7–1.4.
  Read that number carefully — it is **not** an 8 dB level error, which is what
  it looks like at first glance. The test compares the *first* wash block at
  width 0 against the *second* wash block at width 1, and the wash level swings
  by a factor of ~2.7 from block to block at a fixed width (randomised-phase
  resynthesis, plus the capture->wash crossfade making block 1 low). Measured
  like for like, block 1 vs block 1, width 0 sits **1.8 dB** below width 1 —
  consistent at block 2 vs block 2 as well.

  And even the 1.8 dB was measurement noise. Averaged over 40 identities and 8
  wash blocks the blend is flat to within 0.09 dB from width 0 to width 1 — the
  `a² + b² = 1` normalisation in `setWidth` is correct and was never touched.
  **The only defect here was in the test**, which has been fixed to capture two
  instances, advance them in lockstep, skip the crossfade block and average
  before comparing; the tolerance is now 0.9-1.1 rather than a 0.7-1.4 that only
  ever accommodated an untrustworthy measurement.

  Worth remembering as a method, not just an outcome: a single block of a
  randomised-phase wash says nothing about level, because it varies 2.7x on its
  own. Two such measurements agreeing says almost nothing either. This was read
  as an 8 dB bug, then a 1.8 dB bug, before averaging showed there was none.

Neither is fixed here: both are audible behaviour in shipped effects, so
changing them changes how existing presets sound. `Downsampler.h` is in core
now, so a fix lands in this repository.

Note how they stayed hidden: `MangoTests` is opt-in (`MANGO_BUILD_TESTS=OFF`)
and its `main()` returned on the first failure, so the Downsampler bug masked
every test after it — the three SpectralFreeze cases included. That harness now
runs all 19 cases and reports them together, verified by injecting failures into
an early and a late case and confirming both are reported.

**Neorix** — needs the CMake wiring. Nothing else; no `Lfo` calls, no `Random`.

**TeAr** — CMake-safe, but special in one way: it is the **only** project that
builds FxmeTools' own `tests/` directory (`add_subdirectory(.../tests)`, opt-in
via `TEAR_BUILD_TESTS`). That `CMakeLists.txt` needed the core include root
adding, because `ModDelayLine.h` and `AllpassChain.h` moved while `ModLfo.h` did
not — the change is already made, but TeAr is the only place it is ever
exercised. Also the only project on the older `Source/libs/` layout.

**AmbiProbe, AmbiRR2, Bloom, Localizer** — CMake-safe, no `Lfo` calls, nothing
special found. AmbiRR2 has one `Random` use worth a glance when it bumps. None
have been built against the split; they are pinned well behind it.
