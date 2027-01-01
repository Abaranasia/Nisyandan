# Nisyandan

A JUCE + C++ realtime multi-mode filter plugin (effect, VST3 + Standalone) with two LFOs modulating cutoff and
resonance. Planned: an envelope and a live frequency-response chart.

## Status

Playable filter, unreleased: the plugin filters mono or stereo audio with eleven automatable parameters, recalls
them with the session and shows JUCE's generic editor. Two LFOs modulate cutoff and resonance; there is no envelope,
custom UI or bypass parameter yet. A bypass parameter is required before the first release.

| Parameter ID | Range | Default |
|---|---|---|
| `filterCutoff` | 20 Hz to 20 kHz, logarithmic | 1000 Hz |
| `filterResonance` | 0 to 100 % | 8.86 % (Q 0.707) |
| `filterMode` | Low Pass, High Pass, Band Pass, Notch, Peak, All Pass | Low Pass |
| `lfo1Rate`, `lfo2Rate` | 0.01 to 50 Hz, logarithmic | 1 Hz |
| `lfo1Shape`, `lfo2Shape` | Sine, Triangle, Saw Up, Saw Down, Square, Sample & Hold | Sine |
| `lfo1CutoffDepth`, `lfo2CutoffDepth` | -8 to +8 octaves | 0 |
| `lfo1ResonanceDepth`, `lfo2ResonanceDepth` | -100 to +100 % | 0 |

Warning: high resonance is loud (about +28 dB at the cutoff in Low Pass and High Pass, +34 dB in Peak). There is
no output gain or limiter, so lower your monitoring level before turning resonance up. Resonance modulation reaches
the same levels without the resonance knob moving.

Modulation: the effective cutoff is the `filterCutoff` value times `2^(depth * LFO)` summed over both LFOs, kept
within 20 Hz to 20 kHz; the effective resonance adds the resonance offsets, kept within 0 to 100 %. The parameters
themselves never move. With all depths at 0 the output is the unmodulated filter. The LFOs are free-running: they
start when playback is prepared or reset and do not follow the host position or tempo, so renders are not
song-locked.

The reported tail is 3 seconds. Saved state uses schema version 3; version 1 states load with default values, and
version 2 states keep their filter values with the LFO parameters at their defaults.

Core: the state-variable filter design maths and analytic frequency response (`SvfDesign.h`: parameter mappings,
coefficients, mode mixes, response/magnitude/dB/phase) and the per-sample processor `SvfFilter.h` (up to two
channels) are in and tested. `SvfFilter::setCoeffs` snaps to new coefficients; `SvfFilter::setTarget(coeffs, n)`
ramps `g`, `k` and the mix linearly over `n` samples and lands exactly on the target (`n <= 0` snaps, repeating
the current target is a no-op). The caller owns the control grid and should smooth the cutoff in octaves, because
`g` is steep near 0.49 * fs.

`FilterEngine.h` is that caller and drives the plugin. It updates on a fixed 32-sample
grid carried across blocks (output does not depend on the host block size), glides the cutoff in octaves and the
resonance linearly, crossfades mode changes over about 5 ms, and applies the current parameters at once on the
first block after `prepare` or `reset`.

`FilterModulation.h` holds the two LFOs and their depths (10 ms glide). The engine ticks it once per 32-sample cell
and adds the offsets to the smoothed base values, so square and sample-and-hold steps are ramped across one cell.

Floating-point guard: the filter, smoother, LFO, ADSR and modulation headers include `FpGuard.h`, directly or
indirectly, so a build using them with `/fp:fast`, `/fp:contract` or `-ffast-math` fails with a `NISYANDAN_FP_GUARD` error (the
`fp_guard_*` ctests check this). Non-MSVC and clang-cl builds get contraction switched off by `nisyandan_core`;
MSVC older than Visual Studio 2022 is rejected.

The control-rate LFO `Lfo.h` is in and tested (sine, triangle, saw up/down, square with pulse width, phase offset,
retrigger, seeded sample-and-hold; JUCE-free, one value per control tick). Sample-and-hold is reproducible from the
seed and the cycle index. The seed defaults to 0, so give each LFO a distinct one or their sequences are identical.

The control-rate ADSR envelope `Adsr.h` is in the core and tested (exponential segments, gate on/off, one level per
control tick). It is not wired into the plugin yet.

## Build and test

Default build: core and tests only, no JUCE needed (Catch2 is fetched at a pinned commit).

```
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

Plugin build (opt-in, separate directory). By default the pinned JUCE 9.0.7 (`cmake/JucePin.cmake`) is
downloaded. A local JUCE is opt-in via `-DNISYANDAN_JUCE_DIR=<checkout>`; it bypasses the pin and CMake
warns about it. On Windows CMake picks the Visual Studio 18 2026 generator by default.

```
cmake -S . -B build-plugin -DNISYANDAN_BUILD_PLUGIN=ON
cmake --build build-plugin --config Debug
cmake --build build-plugin --config Debug --target nisyandan_plugin nisyandan_plugin_tests
ctest --test-dir build-plugin -C Debug --output-on-failure
```

Run both build commands before `ctest`. The first builds the core and its tests, the second the plugin, its
formats and its tests, which are excluded from the default build. `ctest` runs both sets, so skipping one
leaves test binaries missing or out of date.

`NISYANDAN_JUCE_DIR` is a cached variable: to return to the pinned download, pass `-DNISYANDAN_JUCE_DIR=`.
Other options: `-DNISYANDAN_JUCE_FETCH=OFF`, `-DNISYANDAN_USE_SYSTEM_CATCH2=ON`, `-DNISYANDAN_SANITIZE=ON` (clang/gcc).

Target names: real targets are `nisyandan_core` (core library), `nisyandan_tests` (core tests),
`NisyandanPlugin` / `NisyandanPluginTests` (JUCE plugin and its tests; CamelCase follows JUCE's
`juce_add_plugin` naming). `nisyandan_plugin` and `nisyandan_plugin_tests` are lower-case convenience
aliases: custom targets that only depend on the real ones, so they can be built with `--target` and show up
in Visual Studio solutions.

### Golden states

`tests/plugin/golden/state_v<schema>.bin` holds one saved state per schema version. Tests only read them. To add the
blob of a new schema (the writer is hidden from ctest and never overwrites):

```
NISYANDAN_GOLDEN_DIR=<absolute path to tests/plugin/golden> NisyandanPluginTests "[golden-write]"
```

The writer always saves the current schema, so an older blob cannot be recreated by a newer build.

## Architecture

| Path | Contents |
|---|---|
| `Source/core` | `nisyandan_core`: JUCE-free, real-time-safe C++17 static library (namespace `nisyandan`): `ParamSmoother`, `Identity`, `SvfDesign`, `SvfFilter`, `FilterEngine`, `FilterModulation`, `Lfo`, `Adsr`, `FpGuard` |
| `Source/plugin` | `NisyandanPlugin` (VST3 + Standalone): processor, parameter layout. The only code that may use JUCE |
| `tests` | Catch2 v3 tests for the core, plus guards that the core links no JUCE and rejects fast-math |
| `tests/plugin` | Opt-in Catch2 tests of the real processor, audio, state, identity and editor (needs `NISYANDAN_BUILD_PLUGIN=ON`) |
| `cmake` | Warning policy, pinned JUCE fetch (`JucePin.cmake`), JUCE-link guard script |
| `docs/research` | Research notes |
| `troubleshooting` | Solved-bug knowledge base |

Rules: DSP lives in the JUCE-free core; parameter IDs are permanent once shipped; plugin identity is frozen once
released. See [AGENTS.md](AGENTS.md).

## Licensing

TODO: licensing is undecided and there is intentionally no LICENSE file yet. JUCE is AGPLv3 or commercial, so
the choice must be made (and confirmed against the current JUCE and VST3 SDK terms) before any distribution.
Filters from other projects (Surge, Vital, sst-filters, ...) are reference only; no code is copied.
