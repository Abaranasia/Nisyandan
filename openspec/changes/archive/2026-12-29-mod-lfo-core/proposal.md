# Proposal: Control-Rate LFO Core

> **Scope change (maintainer decision):** sample-and-hold (S&H) and the seed are deferred to the follow-up change `mod-lfo-sample-hold` (seed draft in `openspec/changes/mod-lfo-sample-hold/`). This change ships five shapes; `SampleAndHold = 5` is reserved and evaluates as Sine, and `setSeed` stores a seed with no effect. The S&H items below (In Scope shape list, Shapes table row, "S&H hash", seed text, S&H success criterion, decisions on S&H source and offset-cycle) are DEFERRED and kept only as history. The cut line of the Review Workload Forecast was taken in a different form: instead of a follow-up PR after commit 1, S&H moved to a follow-up change.
>
> Leftovers superseded by the final scope: open questions 1, 2 and 5, the Capabilities S&H mention, the S&H approach/lifecycle text and the success criteria are left as written (the S&H parts are deferred to `mod-lfo-sample-hold`, not dropped, and the criteria are not ticked here); shipped criteria are tracked in `verify-report.md`.
>
> **Size exception (accepted by the maintainer):** measured changed lines: commit 95736d7 = 869 lines, the test commit 352b854 = 132 lines (+116/-16), the cleanup commit 1bc97e2 = 45 lines (+41/-4); branch total +1007/-1 (~1000), over the 800 budget. In these historical documents "commit 2" (tasks 2.x) refers to the deferred S&H commit, not to 352b854. Why: `Lfo.h` is only ~140 lines, but the tests are data-heavy (exact-grid models, input matrices) and back a 43-mutant suite.

## Intent

The filter can ramp its coefficients, but nothing generates movement. Add a deterministic, JUCE-free LFO as the first of six stacked modulation changes. The plugin will later run two instances on cutoff and resonance. Done when every shape matches an independent model and output does not depend on how ticks are split into calls.

## Scope

### In Scope
- `Lfo` and `LfoShape` in a header-only `Lfo.h`: sine, triangle, saw up, saw down, square with pulse width, sample-and-hold (S&H)
- Rate in Hz, phase offset, `retrigger` / `reset` / `setPhase`, settable seed, `tick()`, `process(out, n)`
- Input sanitising, tests, README status line

### Out of Scope
- Smoothed random, fade-in, tempo-sync helpers, polarity (belongs to the matrix slot)
- ADSR, matrix, control-grid driver, plugin wiring, parameters, UI
- Audio-rate LFO, band-limiting

## Capabilities

### New Capabilities
- `mod-lfo`: control-rate LFO phase, shapes, S&H, lifecycle and sanitising. Requirement ids `LFO-n`.

### Modified Capabilities
None.

## Approach

Output is a pure function of `(cycle, phase, settings)`, always bipolar in [-1, 1]. State is a `double` phase in [0, 1) plus a `uint64_t` cycle counter. The effective rate is clamped to `[0, min(50 Hz, 0.25 * controlRate)]`, so a tick wraps at most once.

### Decisions

| Fork | Chosen | Alternatives and tradeoff |
|---|---|---|
| Accumulator | `double` phase + integer cycle | *Closed form `n * inc`*: no accumulated error, but needs rebasing on every rate change, which under rate automation is an accumulator again. *64-bit fixed point*: exact addition, but needs conversions and carry detection. Rounding in the chosen form is at most about 1.2e-16 cycle per tick, under 2e-8 cycle per day at 1500 Hz |
| Tick order | Return, then advance | The first tick after `reset`, `retrigger` or `setPhase` returns exactly that phase. *Advance first* (as `ParamSmoother::next`) would skip phase 0 |
| Rate change mid-cycle | Keep phase, change only the increment | No jump. A rate set before tick `k` first affects the value of tick `k+1`. *Rescaling phase* would jump |
| Phase offset | Added at evaluation | Changing it never disturbs the accumulator. If `phase + offset >= 1`, S&H uses `cycle + 1`, so its steps shift with the offset |
| S&H source | Counter-based hash of `(seed, cycle)` | *Stateful PRNG*: simpler, but its value depends on call history, so it cannot be recomputed after a seek |
| Cycle width | `uint64_t`, unsigned wrap | At 50 Hz it wraps after about 1e10 years, and the wrap is well defined. It keeps S&H exact on long runs, unlike a growing floating-point time |

### Shapes at effective phase `p`

| Shape | Formula | At `p = 0` |
|---|---|---|
| Sine | `sin(2*pi*p)` | 0, rising |
| Triangle | in phase with sine; +1 at 0.25, -1 at 0.75 | 0, rising |
| Saw up / down | `2p - 1` / `1 - 2p` | -1 / +1 |
| Square | `p < width ? +1 : -1` | +1 |
| S&H | hash of the effective cycle, held for one cycle | start of a new value |

Pulse width is clamped to [0.05, 0.95]. At 50 Hz and a control rate of 1378 Hz or more (32-sample grid at 44.1 kHz and above) the increment is below 0.05, so neither half of the pulse can fall between ticks.

### S&H hash

SplitMix64 (Steele, Lea, Flood, 2014) in counter form, modulo 2^64:

```
z = seed + (cycle + 1) * 0x9E3779B97F4A7C15
z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9
z = (z ^ (z >> 27)) * 0x94D049BB133111EB
h = z ^ (z >> 31)
value = (h >> 40) * 2^-23 - 1        // [-1, 1), exact in float
```

Cycle `c` equals output `c` (0-based) of the sequential generator started from `seed`. Tests can therefore use an independent sequential model plus published known-answer vectors.

**Seed:** any `uint64_t` is valid, including 0 (the default). `setSeed` applies to the next evaluated value and keeps phase and cycle. Equal seeds give equal sequences, so the caller must seed its two LFOs differently.

### Lifecycle and sanitising

- `prepare(controlRate)`: sets the control rate, re-applies the clamp to the requested rate, performs `reset()`, keeps settings
- `reset()`: phase 0, cycle 0; the sequence replays
- `retrigger()`: phase 0, next cycle, so repeated notes get new S&H values
- `setPhase(p)`: wraps `p` into [0, 1), keeps the cycle
- Control rate not finite or outside [1, 1e9]: 1500 Hz
- Rate: NaN, negative and `-inf` become 0 Hz (output holds); `+inf` becomes the maximum
- Non-finite offset or phase: 0. NaN width: 0.5. Unknown shape: sine
- `process` with null `out` or `n <= 0`: no-op, no advance

## Affected Areas

| Area | Impact | Description |
|---|---|---|
| `Source/core/include/nisyandan/Lfo.h` | New | LFO core |
| `tests/test_lfo.cpp` | New | `LFO-n` tests, written first |
| `tests/CMakeLists.txt` | Modified | Register the test file |
| `README.md` | Modified | Status and core contents |

## Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Naive saw, square and S&H alias at control rate; edges are quantised to one tick (0.67 ms at 1500 Hz) | Certain, low impact | Cap at 50 Hz; document. The filter ramp will spread each jump over one cell |
| Values reach the filter one cell late, because `SvfFilter::setTarget` lands at the end of its ramp | Certain, low impact | Document only; owned by `mod-filter-drive` |
| Wrapping a tiny negative phase with `p - floor(p)` rounds to 1.0 | Med | Map a result of 1.0 to 0; test it |
| Fast-math build breaks NaN handling | Low | State the IEEE requirement in the header, as `SvfFilter.h` does |
| Sine differs in the last bits between standard libraries | Low | Claim bit-exactness within one build only |
| Tests push the diff over budget | Med | See forecast |

## Rollback Plan

Revert the commit. The change is additive: no callers, parameters or saved state. Later stacked branches that use `Lfo` must be reverted first.

## Dependencies

- Branch is stacked on `feat/svf-filter-ramp`; there is no code dependency on it.

## Success Criteria

- [ ] Every shape matches an independent model, including phase 0, wrap and offset
- [ ] S&H matches the sequential model and known-answer vectors exactly
- [ ] `process` is bit-exact for any split and equal to repeated `tick()`
- [ ] Rate changes never move the phase; continuous shapes show no jump
- [ ] Output is finite and in [-1, 1] for all invalid inputs
- [ ] `noexcept`, trivially copyable, allocation-free, JUCE-free, no `/W4 /WX` warnings

## Review Workload Forecast

| Part | Expected | Tests +65% (past overshoot) |
|---|---|---|
| Code | ~140 | ~140 |
| Tests (incl. CMake line) | ~380 | ~627 |
| README | ~5 | ~5 |
| **Total** | **~525** | **~772** |

- 800-line budget risk: Medium (about 28 lines of margin in the overshoot case; SDD docs tracked separately)
- 400-line budget risk: High
- Chained PRs recommended: No (already one slice of a six-change stack)
- Decision needed before apply: No. If tasks forecast more than 800, move S&H and seed to a follow-up slice.

## Open Questions

Not put to the user (automatic pace). Defaults apply unless corrected.

1. **Spec:** should `retrigger()` replay the same S&H value on each note? Default: no, it moves to the next cycle; `reset()` replays.
2. **Spec:** with an offset, S&H may already show `cycle + 1` when `retrigger()` arrives, so the value repeats once. Default: accept and document.
3. **Spec:** tolerance for sine and triangle against the model? Default: 1e-6 absolute in float.
4. **Design:** add a public `value() const` that evaluates without advancing? Default: yes; the grid driver needs a starting value before its first ramp.
5. **Later change:** tempo sync will need to set the cycle as well as the phase, or S&H will not step. Default: add that overload with tempo sync, not here.
