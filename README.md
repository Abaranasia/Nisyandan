# Nisyandan

A JUCE + C++ realtime multi-mode filter plugin (effect, VST3 + Standalone). Planned: an envelope and two LFOs
modulating cutoff and resonance, with a live frequency-response chart.

## Status

Bootstrap only. The plugin is a stereo pass-through with an empty parameter tree, schema-versioned state and an
editor showing only the title. No audio filter and no modulation yet.

Core: the state-variable filter design maths and analytic frequency response (`SvfDesign.h`: parameter mappings,
coefficients, mode mixes, response/magnitude/dB/phase) and the per-sample processor `SvfFilter.h` (up to two
channels) are in and tested. `SvfFilter::setCoeffs` snaps to new coefficients; `SvfFilter::setTarget(coeffs, n)`
ramps `g`, `k` and the mix linearly over `n` samples and lands exactly on the target (`n <= 0` snaps, repeating
the current target is a no-op). The caller owns the control grid and should smooth the cutoff in octaves, because
`g` is steep near 0.49 * fs.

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

## Architecture

| Path | Contents |
|---|---|
| `Source/core` | `nisyandan_core`: JUCE-free, real-time-safe C++17 static library (namespace `nisyandan`): `ParamSmoother`, `Identity`, `SvfDesign`, `SvfFilter`, `Lfo`, `Adsr` |
| `Source/plugin` | `NisyandanPlugin` (VST3 + Standalone): processor, editor, parameter layout. The only code that may use JUCE |
| `tests` | Catch2 v3 tests for the core, plus a guard that the core links no JUCE |
| `tests/plugin` | Opt-in Catch2 tests of the real processor, state, identity and editor (needs `NISYANDAN_BUILD_PLUGIN=ON`) |
| `cmake` | Warning policy, pinned JUCE fetch (`JucePin.cmake`), JUCE-link guard script |
| `docs/research` | Research notes |
| `troubleshooting` | Solved-bug knowledge base |

Rules: DSP lives in the JUCE-free core; parameter IDs are permanent once shipped; plugin identity is frozen once
released. See [AGENTS.md](AGENTS.md).

## Licensing

TODO: licensing is undecided and there is intentionally no LICENSE file yet. JUCE is AGPLv3 or commercial, so
the choice must be made (and confirmed against the current JUCE and VST3 SDK terms) before any distribution.
Filters from other projects (Surge, Vital, sst-filters, ...) are reference only; no code is copied.
