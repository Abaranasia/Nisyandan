# Tasks: SVF Filter Processor (slice 1: F1 + constant coefficients)

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | B: code ~8, tests ~30. C: code ~110, tests ~330, CMake/README ~5. Total ~483 (~609 with 35% test overshoot) |
| 800-line budget risk | Low to Medium (~76% of budget at the overshoot case; exceeds the generic 400 guideline) |
| Chained PRs recommended | No |
| Suggested split | One PR, three commits: A docs (orchestrator), B F1 fix, C SvfFilter |
| Delivery strategy | single-pr |
| Chain strategy | none |

Decision needed before apply: No (holds only while the forecast stays under 800; re-forecast if commit C tests pass ~450 lines)
Chained PRs recommended: No
Chain strategy: none
400-line budget risk: High (generic guideline exceeded; the project budget is 800, risk Low to Medium)

Per commit: B code ~8 + tests ~30 (~38). C code ~110 + tests ~330 (~440, ~570 at overshoot) + CMake/README ~5. B and C each get a separate bounded review and must be independently green.

### Suggested Work Units

| Unit | Goal | Commit | Focused test command | Runtime harness | Rollback boundary |
|------|------|--------|----------------------|-----------------|-------------------|
| 1 | F1: fs > 1e9 invalid | B | `build\tests\Debug\nisyandan_tests.exe "[svf]"` | N/A, no consumer | `SvfDesign.h/.cpp`, two test files |
| 2 | `SvfFilter` + tests | C | same `"[svf]"` tag (all new tests carry it) | N/A, nothing calls the filter | `SvfFilter.h`, `test_svf_filter.cpp`, CMake line, README |

Verify (core): `cmake -S . -B build && cmake --build build --config Debug && ctest --test-dir build -C Debug --output-on-failure`

## Commit B: F1 fix

- [ ] B.1 RED (`tests/test_svf_design.cpp`): "Sample rate above 1e9 is invalid" (REQ-3): `nextafter(1e9,+inf)`, 2e9, 1e300, 1e308, `DBL_MAX` with `fc` 1000 and 30000 must equal `fs`=48000 results (`==`); the `fc`=30000 equality is the true RED (finiteness already holds for most rates); `fs`=1e9 valid, `fc`=1e9 gives exactly `0.49*1e9`; `makeSvfCoeffs` equals the 48k value.
- [ ] B.2 RED: extend "always finite" product with `fs` 1e9, `nextafter(1e9,+inf)`, 1e308, `DBL_MAX`; add "extreme valid rate" (`fs`=1e9, `fc` 5 and 1e9; `g` within 1e-12, `< 40`). Characterization if it passes at once; record which.
- [ ] B.3 RED (`tests/test_svf_response.cpp`): `svfResponse` at `fs` > 1e9 `==` its 48k result. Run, confirm failures are equality mismatches.
- [ ] B.4 GREEN: `SvfDesign.h` add `inline constexpr double kSvfMaxSampleRate = 1.0e9;`; `SvfDesign.cpp` `effectiveSampleRate` adds `&& sampleRate <= kSvfMaxSampleRate`; update comments stating the old rule. Run core suite Debug: green.

## Commit C: SvfFilter

- [ ] C.1 Scaffold: create `Source/core/include/nisyandan/SvfFilter.h` per design interface; stub `process` fills samples with a non-zero sentinel (0.5f), so pass-through and silence tests cannot pass vacuously. Create `tests/test_svf_filter.cpp` (LCG noise, double reference biquad, all tests tagged `[svf]`); add to `tests/CMakeLists.txt`.
- [ ] C.2 (characterization, compile-time, no runtime RED) SF-1: `static_assert` noexcept per member and `is_trivially_copyable_v`; `core_links_no_juce` still passes.
- [ ] C.3 RED SF-2/SF-10: defaults and invalid-coeff pass-through (bit-exact, never feed `-0.0f`), reset, snap keeps state, empty/null args. GREEN: `prepare/reset/setCoeffs/isValid/derive` and argument guards.
- [ ] C.4 RED SF-3/SF-4: grid G vs reference biquad (1e-5), sine gain vs `svfMagnitude`, impulse, step (200000), exact silence. GREEN: recursion per the design. Silence may be vacuous against a zero stub; the sentinel avoids it.
- [ ] C.5 RED SF-5: NaN/Inf burst vs zeros (bit-exact); FLT_MAX finite for all modes; output clamp case `SvfCoeffs{1,2,4,0,0}` with FLT_MAX in gives exactly FLT_MAX. GREEN: sanitise input, `toOutput`.
- [ ] C.6 RED SF-6: 1e-20 flush asserts exact `0.0f` from index 700 plus no subnormal anywhere; 1e6 ceiling: alternating burst then `0.0f` from index 900 of the zeros; recovery after FLT_MAX burst (zero from 2048). No exact silence at 5 Hz/96 kHz. GREEN: `guardState`.
- [ ] C.7 RED SF-7/SF-8: channel independence, third channel untouched, chunks 1/7/512/4096 bit-exact. GREEN: channel collection, sample-outer loop. Mostly characterization once C.4 is done; record which fail.
- [ ] C.8 SF-9 stability, `res`=1, `fc` in {5, 0.49*fs}, `|y| <= 1e3`: characterization of C.4's recursion (cannot fail at runtime on a correct recursion).
- [ ] C.9 REFACTOR: dedupe test helpers, cite Zavalishin and Simper, check `/W4 /WX` and no `/fp:fast`; rerun suite.
- [ ] C.10 Mutation sanity, scratch copy in `H:\Proyectos\Juce\Plugins\Nisyandan\build-mut` (never the real tree), `--clean-first` each time: mutate (a) guard bounds (1e-20, 1e6), (b) output clamp, (c) the F1 threshold (commit B); each must make a test fail. Then delete `build-mut`.
- [ ] C.11 README.md core status line: SvfFilter (constant coefficients) added; ramping pending (`svf-filter-ramp`).

## Final verification

- [ ] V.1 Full core suite in Debug and Release, no warnings.
- [ ] V.2 Plugin build once: `cmake -S . -B build-plugin -DNISYANDAN_BUILD_PLUGIN=ON -DNISYANDAN_JUCE_DIR=<local JUCE 9.0.7>`, build and ctest (Debug).

## Notes

- Archive-time only (not now): apply the svf-design spec delta (Conventions, REQ-3, REQ-7, remove Known limitations) to `openspec/specs/svf-design`.
- Out of scope: F2..F5 and `svf-filter-ramp` (`setTarget`, ramps).
- Always record in apply notes which tests were true RED and which were characterization.
