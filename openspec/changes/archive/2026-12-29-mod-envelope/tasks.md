# Tasks: Control-Rate ADSR Envelope Core

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | 535-750 (project budget 800) |
| 400-line budget risk | High |
| Chained PRs recommended | No (within 800; exception accepted) |
| Suggested split | Single PR |
| Delivery strategy | exception-ok |
| Chain strategy | size-exception |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: size-exception
400-line budget risk: High

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Tested `Adsr` core, README | PR 1 | `ctest --test-dir build -C Debug -R ENV- --output-on-failure` | N/A: header-only, no callers | `Adsr.h`, `test_adsr.cpp`, CMake line, README lines |

**Commit rule:** stage explicit paths only. Never commit `openspec/changes/mod-envelope/` before archive.

Test names start with `ENV-n`, tagged `[adsr]`; keep tests table-driven. Models never call `Adsr`, `tau` or `k`. Each RED must fail before its GREEN.

## Phase 1: Foundation

- [x] 1.1 Create stub `Source/core/include/nisyandan/Adsr.h` (full API, outputs `2.0f`, never committed as stub); register `tests/test_adsr.cpp` before `test_identity.cpp` in `tests/CMakeLists.txt`.

## Phase 2: TDD Core (sequential)

- [x] 2.1 RED: ENV-1 static/purity checks; ENV-2 defaults, prepare/reset, copies, unusable `cr`.
- [x] 2.2 GREEN: enum, state, `prepare`, `reset`, `value`, `level`, `stage`, `tick`.
- [x] 2.3 RED: ENV-3 full cycle (1500, 1378.125; exact transition tick rule), full-scale timing, 60 s segments, 1e9 Hz no-stall, `S` 0/1; ENV-4 all zero.
- [x] 2.4 GREEN: `expm1` coefficients, `L` constants, `N <= 1` gives `k = 1`, `advance()` with clamping.
- [x] 2.5 RED: ENV-5 retrigger/early release in every stage, idle, lost pulse, off+on between ticks.
- [x] 2.6 GREEN: `gateOn`, `gateOff`.
- [x] 2.7 RED: ENV-6 edit mid-segment, sustain glide up/down, decay retarget, `S` set to current level.
- [x] 2.8 GREEN: setters recompute coefficients; glide keeps `Sustain`.
- [x] 2.9 RED: ENV-7 NaN, ±inf, -1, 1e308, denormal for every setter and `prepare`.
- [x] 2.10 GREEN: clamp times and sustain.
- [x] 2.11 RED: ENV-8 chunks 1/7/64/512 with gate/edit events, model-checked run, null/`n <= 0`.
- [x] 2.12 GREEN: `process`.

## Phase 3: Verification

- [x] 3.1 Run the design's mutant list, including every test that passed against the stub; strengthen survivors (`1 - exp` may survive); revert all mutants.
- [x] 3.2 REFACTOR: contract comment in `Adsr.h` (IEEE maths, lost gates, timing consequences).
- [x] 3.3 Build and `ctest` Debug and Release: no `/W4 /WX` warnings, `core_links_no_juce` passes.

## Phase 4: Docs and Commits

- [x] 4.1 Update `README.md`: Status sentence (ADSR core only, not wired) and `Source/core` row (add `Adsr`). Keep edits small (`feat/mod-lfo-sample-hold` conflict).
- [x] 4.2 (Deferred: the orchestrator makes one commit after archive.) Commit `Adsr.h`, `tests/test_adsr.cpp`, `tests/CMakeLists.txt`: `feat(core): add control-rate ADSR envelope`.
- [x] 4.3 (Deferred: the orchestrator makes one commit after archive.) Commit `README.md`: `docs: document ADSR envelope core`.

Order: all sequential (shared files); only 4.1 can run alongside 3.x.
