# Proposal: SVF Filter Coefficient Ramping

## Intent

`SvfFilter::setCoeffs` snaps, so stepped cutoff, resonance or mode changes cause zipper noise and clicks. Add a per-sample ramp so a control-rate caller (later: envelope, LFOs) can drive the filter smoothly. Done when ramps land exactly on their target, are independent of block size, and slice-1 output is unchanged.

## Scope

### In Scope
- `setTarget(const SvfCoeffs&, int rampSamples) noexcept` on `SvfFilter`
- Defined retarget, cancel, no-op and invalid-target behaviour
- Tests, header comment, README status line

### Out of Scope (non-goals)
- LFO, envelope, mod matrix, APVTS wiring, UI, SIMD, oversampling
- Per-sample `tan` / audio-rate FM; an internal control grid (the caller owns it)
- Octave-domain smoothing: the caller smooths cutoff, then designs coefficients
- Changes to `svf-design`, the state guard or `ParamSmoother`

## Capabilities

### New Capabilities
None.

### Modified Capabilities
- `svf-filter`:
  - SF-1 (API), SF-2 (lifecycle, cancel, no-op), SF-8 (block independence during ramps), SF-10 (invalid targets)
  - New requirements: ramp trajectory and landing, retargeting, stability while ramping, zipper reduction
  - Purpose and Out of scope text
  - SF-3 to SF-7 and SF-9 stay unchanged

## Approach

Linearly interpolate `g, k, m0, m1, m2` and call the existing `derive()` once per frame while ramping. The result is shared by both channels.

| Option | Cost while ramping | Assessment |
|---|---|---|
| **Lerp `g, k, m`, then derive (chosen)** | 1 division per frame | Every step is a real SVF with `g, k > 0`. Each `svfMix` row is affine in `k`, so a same-mode ramp keeps its mix consistent (a notch stays a notch) |
| Lerp `a1..a3, m` | No division | Also non-expansive at zero input (the state update is linear in `a1..a3`), so stability is not the objection. Intermediate steps match no `(g, k)`, which distorts the sweep and breaks `v0 - k*v1` cancellation |
| Redesign per sample (`tan`) | `tan` + division | Exact sweep, but needs `fc`, `res` and `fs` inside the filter; only needed for audio-rate FM |

Tradeoff: linear `g` is not linear in octaves. This is negligible over short control blocks (research suggests 16 samples) but audible as a skewed sweep on long, wide ramps.

Proposed semantics:
- **Trajectory:** frame `i` of `N` uses `t = (i+1)/N`; the last frame uses the stored target itself, so later output runs on exactly the `setCoeffs(target)` coefficients.
- **`rampSamples <= 0`:** same code path as `setCoeffs`, bit-identical. `N = 1` also gives identical output.
- **Retarget:** starts from the current interpolated value, with the new length.
- **Same target:** no-op; a ramp in progress keeps its original end. Restarting it on every call could prevent it from ever landing.
- **`setCoeffs`:** always snaps and cancels a ramp, even to the same target; when settled, repeating the value is a no-op.
- **Invalid target:** replaced by `SvfCoeffs{}` before comparison, then ramped to. Output becomes pass-through when the ramp ends and is never NaN.
- **`prepare()`:** cancels the ramp and restores `SvfCoeffs{}`. Callers should `setCoeffs` first, then ramp.

## Affected Areas

| Area | Impact | Description |
|---|---|---|
| `Source/core/include/nisyandan/SvfFilter.h` | Modified | `setTarget`, ramp state, per-frame advance |
| `tests/test_svf_filter.cpp` | Modified | Ramp section, reusing the local helpers |
| `README.md` | Modified | Status line |

No production code calls `SvfFilter` yet.

## Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Rounding from repeated `current += step` drifts, or pushes a tiny `g` to 0 or below | Low | Prefer closed form `start*(1-t) + target*t`: no accumulation, no overflow from `target - start` |
| Fast `g` changes with input present grow the state | Low | The energy argument (`-4*g*k*v1^2`) proves only the zero-input case; add worst-case retarget tests bounded far below the 1e6 guard |
| Slice-1 output changes | Low | Existing SF tests stay unmodified and green |
| Zipper test is vague or brittle | Med | Deterministic metric comparing ramp with snap; the spec fixes signal and threshold |
| Fast-math build breaks bit-exact and NaN behaviour | Low | Unguarded today; see question 5 |
| Tests overshoot the forecast | High | See forecast |

## Rollback Plan

Revert the ramp commit. The change is additive with no callers, parameters or saved state, so `setCoeffs` behaviour remains as in slice 1.

## Dependencies

- `feat/svf-filter` (this branch is stacked on it)

## Success Criteria

- [ ] All existing SF tests pass unmodified
- [ ] Ramp output matches an independent double model of the interpolated recursion
- [ ] `rampSamples <= 0` is bit-identical to `setCoeffs`; after landing, output is bit-identical to a filter with the same state and `setCoeffs(target)`
- [ ] Bit-exact for chunks 1/7/512/4096, including a mid-ramp retarget at the same absolute sample
- [ ] Repeated identical `setTarget` calls never change the output
- [ ] Invalid targets, including mid-ramp, give finite output and end in pass-through
- [ ] Extreme alternating retargets stay finite and bounded
- [ ] The zipper metric is clearly lower for a ramp than for a snap, for cutoff, resonance and mode changes
- [ ] Still `noexcept`, allocation-free, trivially copyable and JUCE-free, with no `/W4 /WX` warnings

## Review Workload Forecast

| Part | Expected | Tests +65% (slice-1 overshoot) |
|---|---|---|
| Code | ~60 | ~60 |
| Tests | ~215 | ~355 |
| README | ~5 | ~5 |
| **Total** | **~280** | **~420** |

- 800-line budget risk: Low (SDD docs tracked separately)
- 400-line budget risk: Medium
- Chained PRs recommended: No
- Decision needed before apply: No

## Open Questions

Not put to the user (automatic pace). Defaults apply unless corrected.

1. **Spec:** should an invalid target ramp to pass-through or snap? Default: ramp, to avoid a click.
2. **Spec:** what does `reset()` do mid-ramp? Default: zero the state and jump to the target, so playback restarts deterministically.
3. **Spec:** does the ramp advance when every channel pointer is null? Default: yes, since time passes. Calls that SF-2 defines as no-ops never advance it.
4. **Spec:** what are the zipper metric and threshold, and the bound for the stability test?
5. **Orchestrator:** add a compile-time fast-math guard here? The slice-1 archive wants it before or with this change. Default: separate chore, landed first.
6. **Design:** confirm closed form over the `current_`/`step_` accumulator in the slice-1 handoff, and keep unchanged fields exact (`x*(1-t) + x*t` may not equal `x`).
