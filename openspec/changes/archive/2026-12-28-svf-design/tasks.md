# Tasks: SVF Design Maths and Analytic Response

Spec amendment (applied in this phase): a valid sample rate is finite and `>= 1.0` Hz; NaN, inf, `<= 0`, subnormal and `(0, 1)` fall back to 48000. Added scenario "Sub-1 Hz sample rate is invalid" (REQ-3); REQ-8 invalid-args extended. Design's `> 0` assumption is superseded.

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | Code + tests ~600 (commit 2); SDD artifacts ~650 (commit 1, docs-only) |
| 800-line budget risk | Medium (code and tests ~75% of the budget); docs-only commit under a recorded size exception |
| Chained PRs recommended | No |
| Suggested split | One PR, two commits: (1) docs-only SDD artifacts, (2) code + tests |
| Delivery strategy | single-pr |
| Chain strategy | size-exception |

Decision needed before apply: No (resolved by the user: two commits, one PR)
Chained PRs recommended: No
Chain strategy: size-exception
800-line budget risk: Medium

Honest numbers: whole PR is ~1250 lines (docs ~650 + code/tests ~600). Against 800 it only fits if reviewers exclude the docs-only commit; code + tests stay under 800 even with ~30% overrun (~780). The two-commit split and size exception are confirmed.

> **Correction (2026-12-28):** the code + tests figures above (~600, ~780 worst case) are superseded. Actual changed lines for code, tests, README and CMake were 818 (804 in the four new source and test files). A recorded size exception was accepted by the user on 2026-12-28.

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Docs-only SDD artifacts | PR 1, commit 1 | N/A (docs) | N/A, no code | `openspec/changes/svf-design/` |
| 2 | Design maths + response + tests | PR 1, commit 2 | `build\tests\Debug\nisyandan_tests.exe "[svf]"` (every new test carries the Catch2 tag `[svf]`; a ctest `-R` name filter would miss names without "svf"), or the full suite | N/A, no consumer yet | SvfDesign.h/.cpp, two test files, two CMake lines |

Characterization tests: tests that cannot fail at runtime against the stubs (compile-time `static_assert`, or properties already fixed by the header such as `noexcept` and the aggregate layout) are marked as such; their RED is not a runtime failure.

Note: finite but extreme hand-built coefficients can reach the `(1, 0)` catch-all guard (overflowing sums); covered by one small test in 3.3.

Verify command (core, Debug): `cmake -S . -B build && cmake --build build --config Debug && ctest --test-dir build -C Debug --output-on-failure`

## Phase 1: Scaffold

- [x] 1.1 Create `Source/core/include/nisyandan/SvfDesign.h` (types, constants, declarations; REQ-1) and `Source/core/src/SvfDesign.cpp` with neutral stubs (private `effectiveSampleRate`); add `src/SvfDesign.cpp` to `Source/core/CMakeLists.txt`. Verify: core builds, `/W4 /WX` clean.
- [x] 1.2 (characterization: compile-time/header-fixed, cannot be RED at runtime) Create `tests/test_svf_design.cpp` with `TEST_CASE("SvfCoeffs aggregate layout")` (REQ-1) and `TEST_CASE("svf functions are noexcept")` (REQ-2 static_assert); add file to `tests/CMakeLists.txt`. Verify: build + ctest green, `core_links_no_juce` passes.

## Phase 2: Design maths (`tests/test_svf_design.cpp`)

- [x] 2.1 RED REQ-3: `clampCutoffHz bounds at common rates`, `clampCutoffHz non-finite input`, `clampCutoffHz sub-1Hz and invalid fs`. Confirm assertion failures.
- [x] 2.2 GREEN: `effectiveSampleRate` (finite and `>= 1`) and `clampCutoffHz` (explicit NaN test, no `std::clamp`).
- [x] 2.3 RED REQ-4: `cutoffHzFromOctaves doubling`, `cutoffHzFromOctaves degenerate input`.
- [x] 2.4 GREEN: `cutoffHzFromOctaves` (base [1e-3, 1e6], offset [-32, 32]).
- [x] 2.5 RED REQ-5: `resonanceToQ endpoints and midpoint`, `resonanceToQ clamps and monotonic`.
- [x] 2.6 GREEN: `resonanceToQ`.
- [x] 2.7 RED REQ-6: `svfMix exact table`, `svfMix safe defaults` (NaN/0/-1/1e9 k, mode 99).
- [x] 2.8 GREEN: `svfMix` plus shared `k` clamp helper.
- [x] 2.9 RED REQ-7: `makeSvfCoeffs reference values`, `cutoff clamp reflected in g`, `octave step`, `makeSvfCoeffs always finite` (full product, incl. fs 1, sub-1Hz).
- [x] 2.10 GREEN: `makeSvfCoeffs`; shared `prewarp`. Verify core ctest.

## Phase 3: Response (`tests/test_svf_response.cpp`)

- [x] 3.1 Create file with independent z-domain reference helper (own `g`, `k`, literal mix table; no production calls) and RED `svfResponse matches z-domain reference` (REQ-8 grid, worst-error tracking); register in `tests/CMakeLists.txt`.
- [x] 3.2 GREEN: `svfResponse` interior path (expanded numerator, `Omega = prewarp / g`).
- [x] 3.3 RED: `closed forms at fc` (Q/phase table), `closed forms at DC and Nyquist` (exact), `closed forms at cutoff clamps`, `approach to Nyquist`, `allpass is flat`, `lowpass phase sign`, `svfResponse invalid arguments` (fs 0/-1/NaN/<1, f NaN/-5/-inf/+inf, bad g/k), `Omega overflow and NaN mix stay finite`, `LP+HP+BP=1`, `LP at fs/4 Q=0.5 is cos^2`, plus `finite extreme coefficients can reach the catch-all guard`. Several are characterization locks of 3.2's interior path and pass at once; record which.
- [x] 3.4 GREEN: guards (`f<=0`/NaN to DC, `f>=fs/2` to `(m0,0)`, `Omega > 1e100`, invalid g/k to `(1,0)`, final finite guard, `+0.0` imaginary fix).
- [x] 3.5 RED REQ-9: `notch null is finite at -200 dB`, `dB conversion`, `wrapper consistency`.
- [x] 3.6 GREEN: `svfMagnitude`, `svfMagnitudeDb` (`!(mag > floor)` to -200), `svfPhase`.
- [x] 3.7 REFACTOR: dedupe helpers, comments citing Zavalishin and Simper; rerun full suite.

## Phase 4: Docs and final verification

- [x] 4.1 Update `README.md` Status section (SVF design maths and analytic response added; filter engine pending). Touch `AGENTS.md` only if a layout rule changed (expected: no).
- [x] 4.2 Final full suite: core verify command above, all green, no warnings. Plugin build not required (no plugin files touched).

## Apply notes

- Core Debug suite: 43/43 pass (31 new test cases, 14636 assertions in `[svf]`). Plugin suite: 23/23 pass.
- True RED proven at runtime for 2.1, 2.3, 2.5, 2.7, 2.9, 3.1, 3.3 (DC/Nyquist exact, invalid args, overflow/NaN mix), 3.5. Characterization (no runtime RED): 1.2; in 3.3 `closed forms at fc`, `at cutoff clamps`, `approach to Nyquist`, `allpass is flat`, `lowpass phase sign`, `LP+HP+BP=1`, `cos^2` passed at once on 3.2's interior path. `svfMix safe defaults` first passed vacuously against the zero stub and was strengthened with literal anchors before its RED.
- Test correction (not a tolerance change): non-finite `m1`/`m2` only reach the result on paths that use them, so the flat fallback is asserted there only; finiteness is asserted everywhere.
- Worst z-domain reference error is 0.056 of the 1e-9 tolerance; no tolerance was loosened.
- Post-verify: added `svfMagnitudeDb floor value is 1e-10` (characterization, passed at once). Mutation of `kSvfMagnitudeFloor` 1e-10 -> 1e-300 (clean rebuild) made it FAIL (-220 vs -200); original restored and diffed identical.

### TDD Cycle Evidence

| Task | Test file | RED observed | GREEN | Notes |
|---|---|---|---|---|
| 1.2 | test_svf_design.cpp | characterization | Y | compile-time/layout, cannot fail at runtime |
| 2.1/2.2 | test_svf_design.cpp | Y | Y | REQ-3 clamp |
| 2.3/2.4 | test_svf_design.cpp | Y | Y | REQ-4 |
| 2.5/2.6 | test_svf_design.cpp | Y | Y | REQ-5 |
| 2.7/2.8 | test_svf_design.cpp | Y | Y | safe defaults first vacuous on zero stub, strengthened before RED |
| 2.9/2.10 | test_svf_design.cpp | Y | Y | REQ-7 |
| 3.1/3.2 | test_svf_response.cpp | Y | Y | z-domain reference grid |
| 3.3/3.4 | test_svf_response.cpp | Y for DC/Nyquist, invalid args, overflow/NaN mix; characterization for fc, clamps, Nyquist approach, allpass, LP phase, LP+HP+BP, cos^2 | Y | catch-all guard case: RED not recorded |
| 3.5/3.6 | test_svf_response.cpp | Y | Y | REQ-9 |
| 3.7 | all | n/a (refactor) | Y | full suite rerun |
| 4.1/4.2 | n/a | n/a | Y | docs and final run; safety-net baseline not recorded |
| post-verify floor test | test_svf_response.cpp | characterization (mutation-proven) | Y | triangulation of 1e-10 floor value |

