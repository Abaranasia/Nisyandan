# Tasks: Plugin Filter Wiring

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | ~765; ~1020 with test overshoot (Unit 1: 380-505, Unit 2: 385-515) |
| Budget | Project 800; skill default 400 |
| Suggested split | PR 1 (core) then PR 2 (plugin) |
| Delivery strategy | single-pr-default |

Decision needed before apply: Yes
Chained PRs recommended: Yes
Chain strategy: size-exception
400-line budget risk: High

Resolved: single PR with `size:exception`, approved by the maintainer.

### Suggested Work Units

| Unit | Goal | PR | Focused test | Runtime harness | Rollback boundary |
|---|---|---|---|---|---|
| 1 | Guard, engine | 1 | `ctest --test-dir build -C Debug --output-on-failure` | Debug and Release core; plugin build | Core, `tests/`, README core text |
| 2 | Playable plugin | 2 (after 1) | `ctest --test-dir build-plugin -C Debug --output-on-failure` | Standalone and VST3 host check | `Source/plugin`, `tests/plugin`, `.gitattributes`, README plugin text |

Commands: see README. Each unit ends green. `[P]`: parallel with the other `[P]` group (shared CMake files need one writer); all else sequential.

## Unit 1: Core

- [x] 1.1 [P] RED (FG-1): in `tests/CMakeLists.txt`, add excluded fast-math probes for `SvfFilter.h`, `ParamSmoother.h`, `Lfo.h`; ctests require `NISYANDAN_FP_GUARD`.
- [x] 1.2 [P] GREEN (FG-1): create `FpGuard.h`; include it from `SvfDesign.h`, `ParamSmoother.h`, `Lfo.h`.
- [x] 1.3 [P] (FG-2): add PUBLIC contraction-off option in `Source/core/CMakeLists.txt`; inspect flags (no RED test: MSVC needs none).
- [x] 1.4 [P] RED (FE-1, FE-2, FE-3): stub `FilterEngine.{h,cpp}`; in `tests/test_filter_engine.cpp` test snap, reset, block/rate bit-exactness, hostile input, mono/null/empty.
- [x] 1.5 [P] GREEN: implement 32-sample grid, latching, lifecycle.
- [x] 1.6 [P] RED (FE-3): octave glide, monotonicity, 500 ms settling, random automation.
- [x] 1.7 [P] GREEN: add smoothers and `effectiveCutoffHz()`.
- [x] 1.8 [P] RED (FE-4): linear blend, click bound, automation during fade, rapid switching.
- [x] 1.9 [P] GREEN: per-cell mode fade with latched next mode.
- [x] 1.10 Update `README.md` core status, architecture row, guard; verify harness.

## Unit 2: Plugin

- [x] 2.1 (PS-2) Before any plugin source edit: add `[.golden-write]` to `test_plugin_state.cpp`, capture `golden/state_v1.bin`, mark `*.bin binary`; commit first.
- [x] 2.2 RED (PF-1): replace empty-layout test with IDs, order, ranges, defaults, choices, 632.5 Hz midpoint.
- [x] 2.3 RED (PS-1, PS-2, PS-3): v1 golden over non-defaults, round-trip, schema 3, rejected data, bad values.
- [x] 2.4 GREEN: add three parameters and schema 2 in `ParameterLayout.{h,cpp}`.
- [x] 2.5 GREEN: sanitise state and comment v1->v2 migration in `PluginProcessor.cpp`.
- [x] 2.6 RED (PF-2, PF-3, PF-4): replace pass-through tests in `test_plugin_audio.cpp`: engine equality (oversize block), layouts, reset, tail, generic editor.
- [x] 2.7 GREEN: wire engine, atomics, mono/stereo, `reset()`, 3 s tail in `PluginProcessor.{h,cpp}`.
- [x] 2.8 GREEN: use generic editor; delete `PluginEditor.{h,cpp}`, update `Source/plugin/CMakeLists.txt`.
- [x] 2.9 RED then capture (PS-2): v2 load test (2500 Hz, 0.5, Notch); run writer for `state_v2.bin`.
- [x] 2.10 Update `README.md`: status, parameters, loud resonance, golden regeneration, bypass required before release.
- [x] 2.11 Verify Debug/Release tests; manual controls, automation, recall in a host. Host check passed (maintainer, 2027-01-01): filter modes, cutoff automation, recall after reopening.

## Verify Remediation

- [x] 3.1 (FG-1, verify C1) RED: add the `fp_guard_Adsr` probe; GREEN: include `FpGuard.h` in `Adsr.h`, merged from main without it; update README, FG-1 header list and the stale status in `openspec/config.yaml`.
