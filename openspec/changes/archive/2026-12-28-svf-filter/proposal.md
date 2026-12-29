# Proposal: SVF Filter Processor

## Intent

The core can design an SVF (`SvfDesign`) but cannot process audio. Add a real-time-safe processor that later envelope/LFO work can drive. Close F1 first, because the processor relies on REQ-7 ("always finite").

This change is **slice 1 only** (orchestrator decision, to limit the PR size and keep the single-PR rule): F1 plus the constant-coefficient filter. Coefficient ramping is the planned follow-up change `svf-filter-ramp`.

## Scope

### In Scope
- `SvfFilter.h`: header-only, JUCE-free, `noexcept`, allocation-free; `prepare`/`reset`/`setCoeffs` (snap)/`process`; up to two channels, in-place `float**`
- Its test suite (see Success Criteria)
- F1: valid sample rates are finite and in `[1, 1e9]` Hz, else the 48 kHz fallback, with a delta to the main spec (Conventions, REQ-3, REQ-7; Known limitations removed)

### Out of Scope
- Slice 2 (`svf-filter-ramp`): `setTarget(coeffs, rampSamples)`, per-sample interpolation, ramp bit-exactness with retargeting, zipper bound
- LFO, envelope, mod matrix, UI/chart, APVTS/plugin wiring, 24 dB cascade, drive/oversampling
- F2..F5 (separate chore; this overrides the archive report, which suggested F2 here)

## Capabilities

### New Capabilities
- `svf-filter`: per-sample SVF processing at constant coefficients, state guards, input sanitising, block-size independence

### Modified Capabilities
- `svf-design`: valid sample rate becomes finite and in `[1, 1e9]` Hz, else the 48 kHz fallback. Affects Conventions, REQ-3 and REQ-7 (including scenarios); removes the F1 known limitation

## Approach

- Implement from the Simper/Zavalishin equations only; no third-party code.
- `double` state per channel, float I/O in place, sample-outer/channel-inner.
- `setCoeffs` snaps and keeps state. No internal control grid; the caller owns it.
- State guard: keep if `1e-20 < |x| < 1e6`, else 0. Non-finite input becomes 0. Output is clamped to the finite float range.
- F1: one check in `effectiveSampleRate`, which also covers `svfResponse`.

Defaults settled by the spec:
- Invalid coefficients (any non-finite field, `g <= 0` or `k <= 0`) act as `SvfCoeffs{}` (H = 1), matching REQ-8.
- Huge finite input gives a finite float output (clamped to +/-`FLT_MAX`); the guard covers state only.
- Channels beyond two stay untouched; `numSamples <= 0`, `numChannels <= 0`, null `channels` are no-ops; a null channel is skipped.
- Tolerances: biquad match `1e-5 * max(1, peak|yref|)` per sample; sine gain `1e-4 * max(1, |H|)`; impulse sample 0 `1e-6`; step final value `1e-5`; stability bound `|y| <= 1e3`; bit-exact means `memcmp`-equal within one build.
- Denormal test setting: LowPass, 48 kHz, `fc` 1000, `res` 0 (double pole 0.877, state below 1e-20 within 500 samples). Low `fc` with high Q is not required to flush within the test length (5 Hz, Q 25, 96 kHz needs far more than 1e6 samples).

## Affected Areas

| Area | Impact | Description |
|------|--------|-------------|
| `Source/core/include/nisyandan/SvfFilter.h` | New | Processor |
| `Source/core/include/nisyandan/SvfDesign.h`, `Source/core/src/SvfDesign.cpp` | Modified | F1 bound |
| `tests/test_svf_filter.cpp` | New | Filter tests |
| `tests/test_svf_design.cpp`, `tests/test_svf_response.cpp`, `tests/CMakeLists.txt` | Modified | F1 tests, registration |
| `README.md` | Modified | Status line, if needed |

## Risks

| Risk | Likelihood | Mitigation |
|------|------------|------------|
| Slice 1 exceeds the 800-line budget | Realised | Forecast ~483 (~609 with +35% test overshoot); delivered A+B+C ~706 (tests overshot +65%); with cleanup commit D the PR totals about 848 net, about 6% over 800. Recorded as a budget exception (see Review Workload Forecast). **Superseded by the git-measured figures in archive-report.md (Size and budget exception).** |
| The 1e6 guard hides instability | Med | Stability test asserts `|y| <= 1e3`, far below 1e6 |
| 1e6 zeros is too short for exact silence at low cutoff and high Q | High if untuned | Spec fixes the flush setting by decay time (above) |
| Bit-exactness differs by build | Low | Run Debug and Release; compare within one build |
| Slice 2 API clashes with slice 1 | Low | `setCoeffs` stays the snap path; `setTarget` is purely additive |

## Rollback Plan

Nothing calls the filter yet: revert the filter commit(s) with no plugin, parameter or state impact. F1 is a separate commit, revertable only after the filter; reverting it restores the known limitation.

## Dependencies

- `feat/svf-design` (this branch is stacked on it)

## Success Criteria

- [ ] F1: coefficients and response are finite for `fs` just above 1e9, 1e308 and `DBL_MAX` (fallback), and at exactly 1e9
- [ ] All modes match an independent double biquad at constant coefficients
- [ ] Measured sine gain matches `svfMagnitude`; impulse/step limits are correct
- [ ] Silence in gives exact silence out
- [ ] Output is bit-exact for chunks 1/7/512/4096 at 44.1/48/96 kHz with constant coefficients
- [ ] Extreme constant coefficients (res 1, fc 5 Hz and 0.49 fs) stay finite and bounded
- [ ] Denormals flush, NaN/Inf bursts recover, huge finite input stays finite, channels are independent
- [ ] `core_links_no_juce` passes; no `/W4 /WX` warnings

(Outcome at archive: all met, see `verify-report.md`.)

## Review Workload Forecast

Previous change: ~600 lines forecast, 818 actual (+36%); tests caused the overshoot.

| Part | Expected | With +35% on tests |
|---|---|---|
| Code (`SvfFilter.h` ~110, F1 ~8) | ~118 | ~118 |
| Tests (filter ~330, F1 ~30) | ~360 | ~486 |
| CMake, README | ~5 | ~5 |
| **Total** | **~483** | **~609** |

**Delivered and budget statement (identical in proposal, design, tasks and verify-report).** Counting basis: net changed lines (added minus removed) per commit, as recorded during apply and cleanup; not recomputed from git at archive time (see `archive-report.md`). Delivered A+B+C ~706 lines (B ~57, C ~645, rounded recorded figures; C's recorded parts code 102 + tests 543 + CMake/README ~6 sum to 651, so the parts are only good to about 6 lines; tests overshot the ~330 forecast by +65% because of the value-pinning tests). Cleanup commit D after verify: +334/-192 gross, net +142 (code 10, tests net +55, docs 77 = the verify report). With D, the single PR totals about 848 net lines, so it EXCEEDS the 800-line budget by about 6%. This is recorded as a budget exception. It also exceeds the generic 400-line guideline. **Superseded by the git-measured figures in archive-report.md (Size and budget exception).**

- 800-line budget risk: Exceeded (~848 net, about 6% over); budget exception recorded. **Superseded by the git-measured figures in archive-report.md (Size and budget exception).**
- 400-line budget risk: High (exceeded; the project budget is 800)
- Chained PRs recommended: No for this change (single PR; SDD docs stay in a separate docs-only commit)
- Decision needed before apply: No

Slice 2 (`svf-filter-ramp`, ~280 lines, ~355 with overshoot) is a separate change stacked on this one: `setTarget`, ramp, bit-exact-with-retarget, stability and zipper tests.
