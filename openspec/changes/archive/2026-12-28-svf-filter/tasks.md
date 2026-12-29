# Tasks: SVF Filter Processor (slice 1: F1 + constant coefficients)

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | Delivered A+B+C ~706 lines (B ~57: code ~8, tests ~49; C ~645, rounded recorded figures, C's parts code 102 + tests 543 + CMake/README ~6 sum to 651, so only good to about 6 lines; tests overshot the ~330 forecast by +65%). Cleanup commit D: +334/-192 gross, net +142 (code 10, tests net +55, docs 77 = the verify report). Net counting basis, as recorded during apply and cleanup, not recomputed from git at archive time. **Superseded by the git-measured figures in archive-report.md (Size and budget exception).** |
| 800-line budget risk | Exceeded: with D the single PR totals about 848 net lines, about 6% over the 800 budget (A+B+C ~706 alone was ~88% of it); recorded as a budget exception. Also exceeds the generic 400 guideline. **Superseded by the git-measured figures in archive-report.md (Size and budget exception).** |
| Chained PRs recommended | No |
| Suggested split | One PR, four commits: A docs (orchestrator), B F1 fix, C SvfFilter, D cleanup + verify report |
| Delivery strategy | single-pr |
| Chain strategy | none |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: none
400-line budget risk: High (generic guideline exceeded; the project budget is 800, exceeded by about 6%, see above; **Superseded by the git-measured figures in archive-report.md (Size and budget exception).**)

Per commit (delivered): B ~57. C ~645 (the test file alone is 543 lines, driven by the value-pinning tests). D: +334/-192 gross, net +142 (code 10, tests net +55, docs 77). B and C each got a separate bounded review and are independently green.

### Suggested Work Units

| Unit | Goal | Commit | Focused test command | Runtime harness | Rollback boundary |
|------|------|--------|----------------------|-----------------|-------------------|
| 1 | F1: fs > 1e9 invalid | B | `build\tests\Debug\nisyandan_tests.exe "[svf]"` | N/A, no consumer | `SvfDesign.h/.cpp`, two test files |
| 2 | `SvfFilter` + tests | C | same `"[svf]"` tag (all new tests carry it) | N/A, nothing calls the filter | `SvfFilter.h`, `test_svf_filter.cpp`, CMake line, README |

Verify (core): `cmake -S . -B build && cmake --build build --config Debug && ctest --test-dir build -C Debug --output-on-failure`

Verify result: PASS WITH WARNINGS (0 CRITICAL, 6 WARNING, 4 SUGGESTION), see `verify-report.md`; resolved by cleanup commit D (batch 3, see its Resolution section).

## Commit B: F1 fix

- [x] B.1 RED (`tests/test_svf_design.cpp`): "Sample rate above 1e9 is invalid" (REQ-3): `nextafter(1e9,+inf)`, 2e9, 1e300, 1e308, `DBL_MAX` with `fc` 1000 and 30000 must equal `fs`=48000 results (`==`); the `fc`=30000 equality is the true RED (finiteness already holds for most rates); `fs`=1e9 valid, `fc`=1e9 gives exactly `0.49*1e9`; `makeSvfCoeffs` equals the 48k value.
- [x] B.2 RED: extend "always finite" product with `fs` 1e9, `nextafter(1e9,+inf)`, 1e308, `DBL_MAX`; add "extreme valid rate" (`fs`=1e9, `fc` 5 and 1e9; `g` within 1e-12, `< 40`). Characterization if it passes at once; record which.
- [x] B.3 RED (`tests/test_svf_response.cpp`): `svfResponse` at `fs` > 1e9 `==` its 48k result. Run, confirm failures are equality mismatches.
- [x] B.4 GREEN: `SvfDesign.h` add `inline constexpr double kSvfMaxSampleRate = 1.0e9;`; `SvfDesign.cpp` `effectiveSampleRate` adds `&& sampleRate <= kSvfMaxSampleRate`; update comments stating the old rule. Run core suite Debug: green.

## Commit C: SvfFilter

- [x] C.1 Scaffold: create `Source/core/include/nisyandan/SvfFilter.h` per design interface; stub `process` fills samples with a non-zero sentinel (0.5f), so pass-through and silence tests cannot pass vacuously. Create `tests/test_svf_filter.cpp` (LCG noise, double reference biquad, all tests tagged `[svf]`); add to `tests/CMakeLists.txt`.
- [x] C.2 (characterization, compile-time, no runtime RED) SF-1: `static_assert` noexcept per member and `is_trivially_copyable_v`; `core_links_no_juce` still passes.
- [x] C.3 SF-2 argument guards (empty, null): characterization, they hold against the stub (natural no-ops). GREEN: implement `prepare/reset/setCoeffs/isValid/derive`. Not observable without the recursion, so no RED is claimed; their tests are written in C.4.
- [x] C.4 RED against the stub (all fail on the 0.5 sentinel): defaults and `prepare()` pass-through, invalid-coefficient pass-through (bit-exact, never feed `-0.0f`), reset, snap keeps state, empty calls keep state, grid G vs reference biquad (1e-5), sine gain vs `svfMagnitude`, impulse, step (200000), exact silence. GREEN: bare recursion only (no input sanitising, no `toOutput` clamp, no state guard); the channel collection also lands here (design pairs it with C.7).
- [x] C.5 RED SF-5 against the bare recursion: NaN/Inf burst vs zeros (bit-exact), huge finite input finite, output clamp case `SvfCoeffs{1,2,4,0,0}` with FLT_MAX in gives exactly FLT_MAX. GREEN: sanitise input, `toOutput`.
- [x] C.6 RED SF-6 against the recursion without the guard: flush asserts exact `0.0f` from index 700 plus no subnormal; alternating FLT_MAX burst zero from index 900 of the zeros (recovery from index 2048 passes unguarded: characterization); ceiling value pinned (states in (1e6, 1e9) cleared, just below 1e6 kept) and floor value pinned (1e-19 kept, 1e-21 flushed), each side proven by an unguarded double model. GREEN: `guardState`.
- [x] C.7 SF-7/SF-8: channel independence, third channel untouched, chunks 1/7/512/4096 bit-exact: characterization once C.4 is done (cannot be RED).
- [x] C.8 SF-9 stability, `res`=1, `fc` in {5, 0.49*fs}, `|y| <= 1e3`: characterization of C.4's recursion (cannot fail at runtime on a correct recursion).
- [x] C.9 REFACTOR: dedupe test helpers, cite Zavalishin and Simper, check `/W4 /WX` and no `/fp:fast`; rerun suite.
- [x] C.10 Mutation sanity, scratch copy in the repo-relative `build-mut` (never the real tree; not git-ignored, so delete it afterwards and never commit it), `--clean-first` each time. Mutants: (a) remove the flush floor, (b) floor 1e-20 to 1e-25 and 1e-15, (c) remove the ceiling, (d) ceiling 1e6 to 1e9 and 1e3, (e) remove the output clamp, (f) remove input isfinite sanitising, (g) remove the invalid-coefficient check, (h) F1 threshold 1e9 to 1e12. Each must make at least one test fail; add a test for any survivor. Then delete `build-mut`.
- [x] C.11 README.md core status line: SvfFilter (constant coefficients) added; ramping pending (`svf-filter-ramp`).

## Final verification

- [x] V.1 Full core suite in Debug and Release, no warnings.
- [x] V.2 Plugin build once (pinned JUCE download, the default; `NISYANDAN_JUCE_DIR` stays empty): `cmake -S . -B build-plugin -DNISYANDAN_BUILD_PLUGIN=ON && cmake --build build-plugin --config Debug && ctest --test-dir build-plugin -C Debug --output-on-failure`.
- [x] D.1 Cleanup after verify (batch 3): test comments reorganised by requirement SF-1..SF-10 with SF tags, named constants and a shared denominator helper, `SvfFilter::kStateFloor`/`kStateCeiling`, new tests for the three mutation survivors (non-finite m0/m1/m2, inf - inf NaN output, exact-1e6 ceiling), docs corrected (the clamp is not observable in the huge-input scenario), forecasts refreshed.

## Notes

- Archive-time (done at archive, 2026-12-28): the svf-design spec delta (Conventions, REQ-3, REQ-7, removal of Known limitations, Out of scope line) was applied to `openspec/specs/svf-design`, and `openspec/specs/svf-filter/spec.md` was created.
- Out of scope: F2..F5 and `svf-filter-ramp` (`setTarget`, ramps).
- Always record in apply notes which tests were true RED and which were characterization.
