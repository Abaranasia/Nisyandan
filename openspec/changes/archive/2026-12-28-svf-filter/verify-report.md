# Verify Report: svf-filter (slice 1: F1 + constant-coefficient SvfFilter)

Branch feat/svf-filter @ 4767916 (A 59d1f74 docs, B e6dbc35 F1, C 4767916 SvfFilter). Mode: hybrid, Strict TDD, Catch2/CTest.

## Verdict: PASS WITH WARNINGS (0 CRITICAL, 6 WARNING, 4 SUGGESTION)

## Completeness
tasks.md: all B.1-B.4, C.1-C.11, V.1-V.2 checked (17/17). No pending tasks.

## Runtime evidence (fresh scratch build, VS 2026 generator, `--clean-first`, Catch2 from local source)
| Config | Build | ctest | Catch2 |
|---|---|---|---|
| Debug | exit 0 | 67/67 passed (66 Catch2 cases + core_links_no_juce), exit 0 | 66 cases, 117025 assertions, all passed (55 tagged [svf]) |
| Release | exit 0 | 67/67 passed, exit 0 | all passed |
Compiler warnings: none (/W4 /WX). Only MSB8029 (scratch dir under %TEMP%), environmental, not code.

## Spec compliance matrix (all covering tests passed at runtime)
| Req | Scenario | Test(s) | Status |
|---|---|---|---|
| SF-1 | noexcept + trivially copyable | "SvfFilter is noexcept and trivially copyable" (STATIC_REQUIRE) | COMPLIANT |
| SF-1 | No JUCE | ctest core_links_no_juce | COMPLIANT |
| SF-2 | Defaults pass through | "A fresh or prepared filter passes samples through bit-exactly" | COMPLIANT |
| SF-2 | Reset keeps coefficients | "reset keeps the coefficients and zeroes the state" | COMPLIANT |
| SF-2 | Snap keeps state | "setCoeffs snaps at the next sample and keeps the state" | COMPLIANT |
| SF-2 | Empty and null args | "Empty and null arguments...", "Empty calls do not change the state", null-channel part in "Channels are independent..." | COMPLIANT |
| SF-3 | Match double biquad (grid G) | "Output matches the double reference biquad on grid G" | COMPLIANT |
| SF-3 | Measured sine gain | "Measured sine gain matches svfMagnitude" | COMPLIANT |
| SF-4 | Impulse and step; exact silence | "Impulse start, step settling and exact silence" | COMPLIANT |
| SF-5 | NaN/Inf burst | "Non-finite input is processed as zero" | COMPLIANT |
| SF-5 | Huge finite input | "Huge finite input gives finite output" + "The output is clamped to the finite float range" | COMPLIANT (see W1: clamp not observable in the first) |
| SF-6 | Provable flush | "Denormals flush: exact zero from index 700..." | COMPLIANT |
| SF-6 | Ceiling and floor values | "The ceiling is 1e6...", "The floor is 1e-20..." | COMPLIANT |
| SF-6 | Recovery after overload | "Overload bursts are cleared by the ceiling and the filter recovers" | COMPLIANT |
| SF-7 | Independence; third channel | "Channels are independent...", "Channels beyond the second are left untouched" | COMPLIANT |
| SF-8 | Chunk sizes | "Output does not depend on the block size" | COMPLIANT |
| SF-9 | Extremes | "Extreme constant coefficients stay finite and bounded" | COMPLIANT |
| SF-10 | Flat response | "Invalid coefficients behave as the default" (g,k in NaN/0/-1/inf; m1 NaN) | COMPLIANT (m0/m2 non-finite untested, W4) |
| svf-design REQ-3 | Bounds; non-finite; sub-1Hz | existing clampCutoffHz tests | COMPLIANT |
| REQ-3 | fs above 1e9 invalid | "Sample rate above 1e9 is invalid" (test_svf_design) + "svfResponse invalid arguments" (test_svf_response) | COMPLIANT |
| REQ-7 | Reference, clamp, octave, always finite (extended product), extreme valid rate | "makeSvfCoeffs always finite", "makeSvfCoeffs extreme valid rate", existing | COMPLIANT |

## TDD compliance
B and C are single commits each (tests + code together), so RED-before-GREEN cannot be proven from history; it rests on the apply notes. Tests are consistent with the claims: B tests anchor to literals (the fc=30000 equality is the true RED), C tests pin both sides of every guard with an unguarded double model, and characterization tests (SF-1, SF-7, SF-8, SF-9) are labelled as such. Commit B and C are each green independently (B touches only SvfDesign + tests).

## Mutation spot-check (scratch copy, Debug, --clean-first each; 17 mutants)
Killed: floor removed; floor 1e-25; floor 1e-15; ceiling removed; ceiling 1e9; ceiling 1e3; input isfinite removed; invalid check removed (`true ||`); `k>=0`; `g>=0`; F1 1e9->1e12; F1 `<` instead of `<=`; output clamp removed (killed ONLY by "The output is clamped..." m0=4 test, 1 test case failed).
Survivors: (S1) drop `isfinite(m2)` from isValid; (S2) NaN branch in toOutput removed; (S3) ceiling `<=` instead of `<` (boundary |x|==1e6 exactly). The build-mut dir was not created in the repo; scratch only.

## Design coherence
Matches design.md: API, header-only, derive() in setCoeffs, validation outside the hot loop, recursion identical, guard after output and on state only, channel collection, no `/fp:fast`. Deviations: none functional. Doc-only: design.md "Output clamp" row and Line Forecast narrative are stale (see W1, W5).

## Issues
CRITICAL: none.
WARNING
- W1 False doc claim: spec.md ~L94 and design.md ~L127/L144 state the clamp is observable in "Huge finite input". Mutation proves it is not: with the clamp removed, that test still passes; only the m0=4 test fails. Fix the docs (the clamp is pinned by the `SvfCoeffs{1,2,4,0,0}` test alone).
- W2 Stale comments in tests/test_svf_filter.cpp L160, L174, L190, L333, L377, L449: "stub", "sentinel", task ids C.4..C.8, "RED against..." describe history, not the code.
- W3 RED/GREEN not verifiable from git (squashed commits B, C); relies on apply notes.
- W4 Mutation survivors S1 (m0/m2 non-finite untested although SF-10 lists g,k,m0,m1,m2), S2 (NaN from inf-inf with hand-built huge mix untested). Add cases with m0/m2 NaN and DBL_MAX mixes.
- W5 Stale forecasts: tasks.md L7-19, proposal L58/L92, design L142-149 say C ~440 / total ~483-609; actual C = 645 added lines (tests 543 vs ~330, +65%), contrary to tasks.md "re-forecast if tests pass ~450".
- W6 tasks.md V.2 command text is not a runnable command (`-DNISYANDAN_JUCE_DIR=pinned JUCE 9.0.7 (...)`); the default is an empty JUCE_DIR with the pinned download.
SUGGESTION
- S-a Tests lack SF-n ids in names/comments (only a few have them); add `// SF-x` or tag.
- S-b Magic numbers repeated (12000.0/50.0 pin setting x3, 1e-5 tolerance, 48000/1000/0.707 grid picks); name them.
- S-c Duplicated helpers across test files (kPi/kNaN/kInf, mode lists in test_svf_design.cpp and test_svf_filter.cpp).
- S-d Ceiling boundary (S3) is an effectively equivalent mutant; optional exact-1e6 state test.

Next (superseded): sdd-archive after the optional doc fixes (W1, W5, W6) and comment cleanup (W2); no CRITICAL. DONE: the fixes landed in cleanup commit D (below) and the change was archived on 2026-12-28 (see `archive-report.md`).

## Resolution (cleanup commit D, batch 3)
- W1 fixed: spec.md SF-5 and design.md now state the clamp is not observable in "Huge finite input"; it is pinned by `SvfCoeffs{1,2,4,0,0}` and the inf - inf NaN case.
- W2 fixed: process-history comments removed from tests/test_svf_filter.cpp; banners are per requirement SF-1..SF-10 and every test carries its `[SF-n]` tag.
- W3 accepted: squashed commits B and C cannot show RED/GREEN; unchanged.
- W4 fixed: tests for non-finite m0/m1/m2 (S1), the inf - inf NaN output (S2); both fail against their mutants and pass on the real code.
- W5 fixed: forecasts in proposal.md, tasks.md and design.md refreshed to the delivered sizes. Budget statement (identical in proposal, design, tasks and this report): delivered A+B+C ~706 lines; with cleanup commit D (+334/-192 gross, net +142: code 10, tests net +55, docs 77) the PR totals about 848 net lines, so the single PR EXCEEDS the 800-line budget by about 6%. Recorded as a budget exception. Counting basis: net changed lines as recorded during apply and cleanup, not recomputed from git at archive time. **Superseded by the git-measured figures in archive-report.md (Size and budget exception).**
- W6 fixed: tasks.md V.2 is now a runnable command.
- S-a done (SF tags).
- S-b partly done: the tolerance literals (1e-6 / 1e-4) remain inline; the pin setting is held twice, as `kPinFc` / `kPinQ` / `kPinFs` and as the hand-written `kPin` coefficients, with 0.02 / 3000 / 2000 still inline. (An earlier version of this line overstated it as "one pin setting, one tolerance".)
- S-c not done: the helpers shared with test_svf_design.cpp stay duplicated (separate translation units; a shared test header is out of scope).
- S-d done as a legitimate test: state exactly 1e6 (g = 1, k = 2, impulse 2e6) is cleared; the float just below 2e6 (state 1e6 - 0.0625) is kept. The `<=` mutant is killed. A state of the largest double below 1e6 is not reachable from a float impulse, so the lower neighbour is the largest float-grained value.
- Accepted follow-ups (not blocking): (1) the strict-IEEE (no fast-math) assumption of the NaN/Inf tests should be guarded in CI/CMake later; (2) the strict-ceiling test follows the `kStateCeiling` constant rather than pinning the literal 1e6.
