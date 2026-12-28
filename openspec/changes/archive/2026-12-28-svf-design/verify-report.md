# Verify Report: svf-design

Mode: hybrid, Strict TDD. Verdict: PASS WITH WARNINGS (0 CRITICAL, 3 WARNING, 3 SUGGESTION).

## Evidence
- Debug: cmake configure + build exit 0 (/W4 /WX clean), ctest -C Debug 43/43 pass. `[svf]`: 31 cases, 14636 assertions pass.
- Release: build exit 0, ctest -C Release 43/43 pass. `[svf]`: 31 cases, 14636 assertions pass.
- Tasks 19/19 checked. core_links_no_juce passes. SvfDesign.h/.cpp contain no JUCE include (only a comment word "JUCE-free").

## Compliance matrix (all runtime-verified)
| REQ | Scenario | Test | Status |
|---|---|---|---|
| 1 | Aggregate layout | SvfCoeffs aggregate layout | COMPLIANT |
| 2 | noexcept (9 fns) | svf functions are noexcept (static_assert) | COMPLIANT |
| 2 | No JUCE | core_links_no_juce | COMPLIANT |
| 3 | Bounds at common rates | clampCutoffHz bounds at common rates | COMPLIANT |
| 3 | Non-finite / invalid | clampCutoffHz non-finite input | COMPLIANT |
| 3 | Sub-1 Hz fs | clampCutoffHz sub-1Hz and invalid fs; makeSvfCoeffs sub-1Hz rate falls back; svfResponse invalid arguments | COMPLIANT |
| 4 | Octave doubling | cutoffHzFromOctaves doubling | COMPLIANT |
| 4 | Degenerate | cutoffHzFromOctaves degenerate input | COMPLIANT |
| 5 | Endpoints/midpoint | resonanceToQ endpoints and midpoint | COMPLIANT |
| 5 | Clamps/monotonic | resonanceToQ clamps and monotonic | COMPLIANT |
| 6 | Exact mix table | svfMix exact table | COMPLIANT |
| 6 | Safe defaults | svfMix safe defaults | COMPLIANT |
| 7 | Reference values | makeSvfCoeffs reference values | COMPLIANT |
| 7 | Clamp reflected in g | makeSvfCoeffs cutoff clamp reflected in g | COMPLIANT |
| 7 | Octave step | makeSvfCoeffs octave step | COMPLIANT |
| 7 | Always finite | makeSvfCoeffs always finite | COMPLIANT |
| 8 | z-domain reference | svfResponse matches z-domain reference | COMPLIANT |
| 8 | Closed forms at fc | closed forms at fc | COMPLIANT |
| 8 | DC and Nyquist | closed forms at DC and Nyquist | COMPLIANT |
| 8 | Cutoff clamps | closed forms at cutoff clamps | COMPLIANT |
| 8 | Approach to Nyquist | approach to Nyquist | COMPLIANT |
| 8 | Allpass flat | allpass is flat | COMPLIANT |
| 8 | LP phase sign | lowpass phase sign | COMPLIANT |
| 8 | Invalid arguments | svfResponse invalid arguments (+ overflow, catch-all cases) | COMPLIANT |
| 9 | Notch null | notch null is finite at -200 dB | COMPLIANT |
| 9 | dB conversion | svfMagnitudeDb dB conversion | COMPLIANT |
| 9 | Wrapper consistency | magnitude, dB and phase wrappers are consistent | COMPLIANT |
| 9 | NaN magnitude -> -200 | not reachable via public API (svfResponse never returns NaN); code uses !(mag > floor) | PARTIAL (by construction) |

## Maths spot-check (SvfDesign.cpp vs spec): all match
Mix table incl. Peak (-1,k,2), BP (0,k,0); Q = 0.5*50^r with NaN->0; clamp 5..0.49*fs, NaN fc -> 5, upper bound wins; fs valid = finite and >= 1 else 48000; shared tan prewarp for g and Omega; DC (m0+m2), Nyquist (m0), invalid g/k -> (1,0); dB floor via !(mag > 1e-10) -> -200; every public fn noexcept; no allocation (no containers/new); no JUCE.

## Mutation sanity (scratch copy under scratchpad\verify-mut, real tree untouched)
Note: incremental MSBuild in the Temp dir was stale (MSB8029), the first batch falsely survived; redone with --clean-first.
| Mutation | Result |
|---|---|
| Peak -> (1,-k,-2) | CAUGHT (5 tests) |
| 50^r -> 40^r | CAUGHT (2) |
| floor 1e-10 -> 1e-300 | SURVIVED |
| fs valid >= 1 -> > 0 | CAUGHT (3) |
| drop m0*k in numerator imag | CAUGHT (7) |
| Nyquist >= -> > | CAUGHT (2) |
| clamp ratio 0.49 -> 0.5 | CAUGHT (6) |
| fs isfinite -> !isnan (inf allowed) | CAUGHT (3) |

## Strict TDD
- Apply evidence is prose (obs 930 + tasks.md Apply notes), not a formal per-task TDD Cycle Evidence table. It states which RED were genuine and which were characterization; test files exist; all GREEN confirmed now.
- Reference in test_svf_response.cpp is independent (own g, k, literal mix, z-domain); no production calls besides svfMix in gridCoeffs (spec-mandated). Worst error 0.056 of tolerance; tolerances equal the spec (1e-9, 1e-12, 0.05).
- Assertion audit: no tautologies, no ghost loops (grids non-empty and fixed). Characterization tests (layout, noexcept) cannot fail at runtime, declared as such.

## Findings
CRITICAL: none.
WARNING
1. The 1e-10 magnitude floor value is not pinned (mutation survived): the notch null evaluates to exactly 0, and no test has a magnitude between 1e-300 and 1e-10 or exactly 1e-10. Add a hand-built coefficient test with magnitude ~1e-11 (-> -200 exactly) and ~1e-9 (-> -180).
2. apply-progress lacks a formal TDD Cycle Evidence table (per-task RED/GREEN/TRIANGULATE/SAFETY NET).
3. REQ-9 "NaN magnitude gives -200" is not directly testable; the test at the end asserts 0.0 for the flat fallback, which does not exercise the NaN branch. Acceptable by construction but spec text is not literally demonstrated.
SUGGESTION
1. Header gives SvfCoeffs default member initialisers and adds public SvfMix, constants not in spec REQ-1 (still an aggregate in C++14+); document in design.
2. Plugin build not re-run (no plugin files changed, per task 4.2).
3. Build in a Temp directory yields stale incremental builds; use a non-Temp location for CI-like scratch builds.

## Post-verify addendum (2026-12-28)

The verdict and findings above are unchanged. Their status after the post-verify fixes:
- WARNING 1 (1e-10 floor not pinned): resolved. Test `svfMagnitudeDb floor value is 1e-10` now fails under the 1e-300 mutation.
- WARNING 2 (no formal TDD Cycle Evidence table): resolved by the TDD Cycle Evidence table in `openspec/changes/archive/2026-12-28-svf-design/tasks.md`.
- WARNING 3 (NaN magnitude branch not demonstrated): resolved by spec wording. The REQ-9 NaN arm is defensive-only and unreachable via the public API.
- Final suite: 44 tests (32 `[svf]` cases, 14640 assertions). The counts of 43 tests and 31 `[svf]` cases above predate the post-verify test.
