# Tasks: SVF Design Maths and Analytic Response

Spec amendment (applied in this phase): a valid sample rate is finite and `>= 1.0` Hz; NaN, inf, `<= 0`, subnormal and `(0, 1)` fall back to 48000. Added scenario "Sub-1 Hz sample rate is invalid" (REQ-3); REQ-8 invalid-args extended. Design's `> 0` assumption is superseded.

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | Code + tests ~600 (commit 2); SDD artifacts ~650 (commit 1, docs-only) |
| 400-line budget risk | High vs 400; Medium vs project budget 800 (code alone ~75% of it) |
| Chained PRs recommended | No |
| Suggested split | One PR, two commits: (1) docs-only SDD artifacts, (2) code + tests |
| Delivery strategy | single-pr |
| Chain strategy | size-exception |

Decision needed before apply: Yes
Chained PRs recommended: No
Chain strategy: size-exception
400-line budget risk: High

Honest numbers: whole PR is ~1250 lines (docs ~650 + code/tests ~600). Against 800 it only fits if reviewers exclude the docs-only commit; code + tests stay under 800 even with ~30% overrun (~780). Confirm the two-commit split and size exception before apply.

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Docs-only SDD artifacts | PR 1, commit 1 | N/A (docs) | N/A, no code | `openspec/changes/svf-design/` |
| 2 | Design maths + response + tests | PR 1, commit 2 | `ctest --test-dir build -C Debug -R "svf" --output-on-failure` | N/A, no consumer yet | SvfDesign.h/.cpp, two test files, two CMake lines |

Verify command (core, Debug): `cmake -S . -B build && cmake --build build --config Debug && ctest --test-dir build -C Debug --output-on-failure`

## Phase 1: Scaffold

- [ ] 1.1 Create `Source/core/include/nisyandan/SvfDesign.h` (types, constants, declarations; REQ-1) and `Source/core/src/SvfDesign.cpp` with neutral stubs (private `effectiveSampleRate`); add `src/SvfDesign.cpp` to `Source/core/CMakeLists.txt`. Verify: core builds, `/W4 /WX` clean.
- [ ] 1.2 Create `tests/test_svf_design.cpp` with `TEST_CASE("SvfCoeffs aggregate layout")` (REQ-1) and `TEST_CASE("svf functions are noexcept")` (REQ-2 static_assert); add file to `tests/CMakeLists.txt`. Verify: build + ctest green, `core_links_no_juce` passes.

## Phase 2: Design maths (`tests/test_svf_design.cpp`)

- [ ] 2.1 RED REQ-3: `clampCutoffHz bounds at common rates`, `clampCutoffHz non-finite input`, `clampCutoffHz sub-1Hz and invalid fs`. Confirm assertion failures.
- [ ] 2.2 GREEN: `effectiveSampleRate` (finite and `>= 1`) and `clampCutoffHz` (explicit NaN test, no `std::clamp`).
- [ ] 2.3 RED REQ-4: `cutoffHzFromOctaves doubling`, `cutoffHzFromOctaves degenerate input`.
- [ ] 2.4 GREEN: `cutoffHzFromOctaves` (base [1e-3, 1e6], offset [-32, 32]).
- [ ] 2.5 RED REQ-5: `resonanceToQ endpoints and midpoint`, `resonanceToQ clamps and monotonic`.
- [ ] 2.6 GREEN: `resonanceToQ`.
- [ ] 2.7 RED REQ-6: `svfMix exact table`, `svfMix safe defaults` (NaN/0/-1/1e9 k, mode 99).
- [ ] 2.8 GREEN: `svfMix` plus shared `k` clamp helper.
- [ ] 2.9 RED REQ-7: `makeSvfCoeffs reference values`, `cutoff clamp reflected in g`, `octave step`, `makeSvfCoeffs always finite` (full product, incl. fs 1, sub-1Hz).
- [ ] 2.10 GREEN: `makeSvfCoeffs`; shared `prewarp`. Verify core ctest.

## Phase 3: Response (`tests/test_svf_response.cpp`)

- [ ] 3.1 Create file with independent z-domain reference helper (own `g`, `k`, literal mix table; no production calls) and RED `svfResponse matches z-domain reference` (REQ-8 grid, worst-error tracking); register in `tests/CMakeLists.txt`.
- [ ] 3.2 GREEN: `svfResponse` interior path (expanded numerator, `Omega = prewarp / g`).
- [ ] 3.3 RED: `closed forms at fc` (Q/phase table), `closed forms at DC and Nyquist` (exact), `closed forms at cutoff clamps`, `approach to Nyquist`, `allpass is flat`, `lowpass phase sign`, `svfResponse invalid arguments` (fs 0/-1/NaN/<1, f NaN/-5/-inf/+inf, bad g/k), `Omega overflow and NaN mix stay finite`, `LP+HP+BP=1`, `LP at fs/4 Q=0.5 is cos^2`. Some may pass at once; record which.
- [ ] 3.4 GREEN: guards (`f<=0`/NaN to DC, `f>=fs/2` to `(m0,0)`, `Omega > 1e100`, invalid g/k to `(1,0)`, final finite guard, `+0.0` imaginary fix).
- [ ] 3.5 RED REQ-9: `notch null is finite at -200 dB`, `dB conversion`, `wrapper consistency`.
- [ ] 3.6 GREEN: `svfMagnitude`, `svfMagnitudeDb` (`!(mag > floor)` to -200), `svfPhase`.
- [ ] 3.7 REFACTOR: dedupe helpers, comments citing Zavalishin and Simper; rerun full suite.

## Phase 4: Docs and final verification

- [ ] 4.1 Update `README.md` Status section (SVF design maths and analytic response added; filter engine pending). Touch `AGENTS.md` only if a layout rule changed (expected: no).
- [ ] 4.2 Final full suite: core verify command above, all green, no warnings. Plugin build not required (no plugin files touched).
