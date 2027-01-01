# Tasks: Plugin LFO Wiring

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | ~890 (750-1050); excludes golden blob and SDD docs |
| 400-line budget risk | High (project budget 800 also likely exceeded) |
| Chained PRs recommended | Yes (not adopted: delivery is single PR) |
| Suggested split | Single PR with `size:exception`; else Unit 1 then Unit 2 |
| Delivery strategy | single-pr |
| Chain strategy | size-exception |

Decision needed before apply: No (`size:exception` approved)
Chained PRs recommended: Yes
Chain strategy: size-exception
400-line budget risk: High

`size:exception` approved by the user: single PR.

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|---|---|---|---|---|---|
| 1 | Core modulation, phases 1-2 (~570) | PR 1 | `ctest --test-dir build -C Debug` | N/A: not reachable from plugin | `Source/core`, `tests/*` |
| 2 | Plugin and docs, phases 3-4 (~320) | PR 2 | `ctest --test-dir build-plugin -C Debug` | pluginval, host listening | `Source/plugin`, `tests/plugin`, docs |

Strict TDD: see each RED fail first. Phases are sequential; `[P]` tasks may run in parallel within a phase.

## Phase 1: Core modulation

- [x] 1.1 RED: add `FilterModulation` to the `fp_guard` list in `tests/CMakeLists.txt` (FG-1).
- [x] 1.2 RED: create `tests/test_filter_modulation.cpp`, register it: `Lfo`+`ParamSmoother` oracles, first-tick snap, late depth, distinct S&H, reset (FM-1, FM-4).
- [x] 1.3 RED: same file: per-destination active flags and clearing cell, depth crossing 0, clamps, NaN/Inf (FM-2, FM-3).
- [x] 1.4 GREEN: create `Source/core/include/nisyandan/FilterModulation.h`, including `FpGuard.h`.

## Phase 2: Engine

- [x] 2.1 RED: `tests/test_filter_engine.cpp`: zero depths bit-exact under automation (FE-2, FE-3).
- [x] 2.2 RED: `SvfFilter` oracle, blocks 1/7/512/4096 at three rates, reset repeats (FM-1, FM-4).
- [x] 2.3 RED: per-destination limits, 5 Hz kept, extremes, return to base, square step (FM-2, FM-3, FM-5).
- [x] 2.4 GREEN: `FilterEngine.{h,cpp}`: `setModulation`, `updateCell` steps 3-5; `prepare()`/`reset()` call `modulation_.prepare()`/`reset()`.
- [x] 2.5 Refactor; build and run the whole core suite, including `core_links_no_juce`.

## Phase 3: Plugin

- [x] 3.1 [P] RED: 11-parameter layout in `test_plugin_state.cpp`, text in `test_plugin_parameters.cpp` (PF-1).
- [x] 3.2 [P] RED: `test_plugin_audio.cpp`: output equals modulated engine, parameters untouched, 8 sliders/3 combos (FM-1, PF-4).
- [x] 3.3 RED: extend `setNonDefaults` in `test_plugin_state.cpp` with non-default values for all eight LFO parameters; extend checks. Must precede 3.7.
- [x] 3.4 RED: schema 3, newer schema 5, v1/v2 give LFO defaults (preset non-defaults first) (PS-1, PS-2).
- [x] 3.5 GREEN: `ParameterLayout.{h,cpp}`, `PluginProcessor.{h,cpp}`: parameters, atomics, schema 3.
- [x] 3.6 RED: v3 golden test expecting the `setNonDefaults` values (PS-2).
- [x] 3.7 GREEN: with layout final, set `NISYANDAN_GOLDEN_DIR` to `tests/plugin/golden`, run `NisyandanPluginTests "[golden-write]"`; commit `state_v3.bin`.

## Phase 4: Docs and verification

- [x] 4.1 [P] `README.md`: parameters, schema 3, free-running (renders not song-locked), resonance loudness.
- [x] 4.2 [P] `openspec/config.yaml`: status (LFOs wired, schema 3; ADSR not).
- [x] 4.3 Run `cmake --build build-plugin --config Debug`, then again with `--target nisyandan_plugin nisyandan_plugin_tests`, then `ctest --test-dir build-plugin -C Debug --output-on-failure`. Never use `--clean-first`.
- [x] 4.4 Run `C:/Users/ran_k/tools/pluginval/pluginval.exe --strictness-level 5 --validate <built .vst3>`.
- [x] 4.5 User: manual host listening check (sweeps, Square/S&H clicks, loud resonance, old session unchanged). Result: no clicks in any LFO mode, both LFOs work as expected. Old-session check by ear not reported; covered by the golden state tests.
