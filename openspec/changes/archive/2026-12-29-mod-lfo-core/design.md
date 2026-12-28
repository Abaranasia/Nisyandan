# Design: Control-Rate LFO Core

> **Scope change (maintainer decision):** S&H and the seed are deferred to the follow-up change `mod-lfo-sample-hold`. Shipped: five shapes; `SampleAndHold = 5` is reserved and evaluates as Sine; `setSeed` stores a seed that has no effect (kept by `reset()`/`prepare()`). DEFERRED sections, kept as history: the S&H mapping row in Architecture Decisions, `randomAt`/`SampleHold` in the algorithm sketch, the S&H index column of "Lifecycle, exactly", S&H test model and rows 11-13 of the test table, hash mutants, the "Cut line" paragraph (now applied differently: S&H left the change instead of a follow-up PR), and the S&H open question and addendum bullets. Names in the sketch differ from the shipped code: spec wins (`setRateHz`, `SampleAndHold`, `phase()`/`cycle()` accessors).
>
> Leftovers superseded by the final scope: the "Long-run drift" section and test row 14 (7 Hz / 9,999,750 ticks with an S&H check) were replaced by the 3 Hz / 1e7 ticks test without S&H; the 1 Hz default question is resolved (pinned by the LFO-2 default-rate test); the Review Workload Forecast commit plan (commit 2 = S&H, 3 = drift) is superseded.
>
> **Size exception (accepted by the maintainer):** commit 95736d7 is 869 changed lines, the test commit 352b854 = 132 lines (+116/-16), the cleanup commit 1bc97e2 = 45 lines (+41/-4); branch total +1007/-1 (~1000), over the 800 budget. In these historical documents "commit 2" (tasks 2.x) refers to the deferred S&H commit, not to 352b854. `Lfo.h` is ~140 lines; the tests are data-heavy and back a 43-mutant suite.

## Technical Approach

A header-only `Lfo` stores a `double` phase and a `uint64_t` cycle. `value()` evaluates the output from them without changing anything; `tick()` returns `value()` and then advances. Everything else is a setter that sanitises once, so the per-tick path has no validity checks. The proposal's decisions are kept as they are.

## Architecture Decisions

| Decision | Rejected | Rationale |
|---|---|---|
| `value()` returns what the next `tick()` will return | Last returned output | Needs no extra state, is defined before the first tick, and lets the grid driver snap the filter before its first ramp |
| `tick()` = `value()` + `advance()`; `process` loops over `tick()` | Separate block loop | One code path, so split independence holds by construction |
| Offset wrapped to [0, 1) in its setter | Wrapping at evaluation with `floor` | `phase + offset < 2`, so one subtraction is enough per tick |
| `wrap01(x)`: `f = x - floor(x); return f < 1 ? f : 0` | Separate `isfinite` branch | One comparison covers a tiny negative input (`f` rounds to 1.0) and NaN/inf (`f` is NaN) |
| Requested rate stored, increment derived | Storing the clamped rate | `prepare` can re-apply the clamp in either direction |
| S&H value from the top 24 bits: `(h >> 40) * 2^-23 - 1` (proposal) | `(h >> 11) * 2^-53 * 2 - 1`, cast to float (launch prompt) | Exact in float and never +1. The 53-bit form rounds, and its largest values become +1.0f. The two give different floats, so the spec must use the same one |
| `LfoShape : int` with explicit values | Implicit values | The plugin will store them, so they are permanent. A fixed underlying type makes casting any stored `int` well defined |

## Interfaces / Contracts

```cpp
// Values are permanent (stored by the plugin): append only.
enum class LfoShape : int { Sine = 0, Triangle = 1, SawUp = 2, SawDown = 3, Square = 4, SampleHold = 5 };

class Lfo {
public:
    void prepare(double controlRate) noexcept; // rate fallback, re-clamp, reset(); keeps settings
    void reset() noexcept;                     // phase 0, cycle 0
    void retrigger() noexcept;                 // phase 0, next cycle
    void setPhase(double p) noexcept;          // wrapped, keeps the cycle
    void setRate(double hz) noexcept;
    void setShape(LfoShape s) noexcept;
    void setPulseWidth(double w) noexcept;
    void setPhaseOffset(double o) noexcept;
    void setSeed(std::uint64_t s) noexcept;
    float value() const noexcept;              // what the next tick() returns; does not advance
    float tick() noexcept;
    void process(float* out, int n) noexcept;  // same as n ticks; null or n <= 0: no-op
private:
    double requestedHz_ = 1.0, controlRate_ = 1500.0, inc_ = 1.0 / 1500.0;
    double phase_ = 0.0, offset_ = 0.0, width_ = 0.5; // phase_ and offset_ in [0, 1)
    std::uint64_t cycle_ = 0, seed_ = 0;
    LfoShape shape_ = LfoShape::Sine;
};
```

The class is trivially copyable and usable without `prepare()`. The 1 Hz default rate is a choice made here; the proposal does not set one.

### Algorithm

```cpp
float value() const noexcept
{
    double p = phase_ + offset_;
    std::uint64_t c = cycle_;
    if (p >= 1.0) { p -= 1.0; ++c; }
    switch (shape_) {
        case LfoShape::Sine: break;
        case LfoShape::Triangle:
            return static_cast<float>(p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0));
        case LfoShape::SawUp: return static_cast<float>(2.0 * p - 1.0);
        case LfoShape::SawDown: return static_cast<float>(1.0 - 2.0 * p);
        case LfoShape::Square: return p < width_ ? 1.0f : -1.0f;
        case LfoShape::SampleHold: return randomAt(seed_, c);
    }
    return static_cast<float>(std::sin(kTwoPi * p)); // Sine, and any unknown shape
}
void advance() noexcept
{
    phase_ += inc_;                                  // inc_ <= 0.25: wraps at most once
    if (phase_ >= 1.0) { phase_ -= 1.0; ++cycle_; }  // subtraction is exact here
}
void updateIncrement() noexcept
{
    const double fromRate = 0.25 * controlRate_;
    const double maxHz = fromRate < kMaxHz ? fromRate : kMaxHz; // kMaxHz = 50
    inc_ = (requestedHz_ < maxHz ? requestedHz_ : maxHz) / controlRate_;
}
```

**Sanitising order**
- `setRate`: `requestedHz_ = hz > 0 ? hz : 0` (NaN and `-inf` fail the test), then `updateIncrement()`. `+inf` is stored and clamps to the maximum.
- `prepare`: `controlRate_ = (cr >= 1 && cr <= 1e9) ? cr : 1500`, then `updateIncrement()`, then `reset()`.
- `setPulseWidth`: NaN becomes 0.5, then clamp to [0.05, 0.95].

### Lifecycle, exactly

With offset `o`, and `c` the stored cycle at the time of the call:

| Call | Phase of the next tick | S&H index of the next tick |
|---|---|---|
| `reset()` | `o` | 0 |
| `retrigger()` | `o` | `c + 1` |
| `setPhase(p)` | `wrap01(p) + o`, wrapped | `c`, or `c + 1` if that sum reaches 1 |

`tick()` has already advanced when it returns. Two consequences to document:
- If the last tick completed a cycle, `retrigger()` skips an index that was never heard.
- If the offset had already moved S&H to `c + 1`, `retrigger()` repeats that value once.

### Numerical accuracy

- **Triangle** is exact in `double`; **saws** round once. Both then round to float.
- **Sine:** the `double` result is good to about 1e-15 and the float rounding is at most 3e-8, well inside 1e-6. `std::sin` is not specified bit for bit, so sine is bit-exact only within one build. The other shapes are bit-exact on any IEEE platform.
- **FMA has no effect.** The products feeding an addition (`2p`, `4p`, `h * 2^-23`) are exact, so contraction gives the same bits.
- **Edges:** unless `rate / controlRate` is exact in binary, the accumulated phase can sit just below 1 when the ideal phase is exactly 1. That edge then lands one tick late. The error does not build up into a missed cycle over the tested run.

## Data Flow

```
setters -> sanitise -> settings, inc_
                          |
tick: value(phase_, cycle_, settings) -> float out -> advance -> phase_, cycle_
```

## File Changes

| File | Action | Description |
|---|---|---|
| `Source/core/include/nisyandan/Lfo.h` | Create | Enum and class; header comment covers IEEE requirement, aliasing, late edges, seeding two LFOs differently |
| `tests/test_lfo.cpp` | Create | Tests tagged `[lfo][LFO-n]` |
| `tests/CMakeLists.txt` | Modify | Add `test_lfo.cpp` before `test_param_smoother.cpp` |
| `README.md` | Modify | One status sentence; add `Lfo` to the core row |

## Testing Strategy

Unit tests only, Debug and Release.

### Independent models

- **Phase:** integers. Tick `k` has numerator `k*R + O`; its remainder and quotient by `D` give phase and cycle with no accumulated error. `long double` is not used because on MSVC it is the same as `double`.
- **Exact grid:** control rate 1024, integer rates (5, 50), offsets in 1/1024 steps. Every phase is exact, so saws, triangle, square and S&H are compared with `==`, edges included.
- **Inexact grid:** control rate 1500, rates 0.1, 7 and 49.9 Hz (`D` = 15000), 1e5 ticks. Sine and triangle within 1e-6 everywhere; for the discontinuous shapes, skip ticks whose model phase is exactly on an edge.
- **Shapes:** a different form from production, for example triangle as `1 - 4*|q - 0.5|` with `q = frac(p + 0.25)`.
- **S&H:** a sequential SplitMix64 generator (`state += gamma`, then mix), mapped with float arithmetic. First check it against the known vectors: seed 0 gives `E220A8397B1DCDAF`, `6E789E6AA1B965F4`, `06C45D188009454F`; seed 1234567 gives `6457827717110365317`, `3203168211198807973`, `9817491932198370423`. The seed 1234567 literals were written from memory and are NOT verified; use the vectors in `openspec/changes/mod-lfo-sample-hold/specs/mod-lfo/spec.md` instead.

### Long-run drift

Control rate 1500, 7 Hz, 9,999,750 ticks: the ideal position is cycle 46665, phase exactly 0.5. Saw up is 0 there, so its output is twice the phase error and float keeps full resolution.

- Bound: `2 * (n * 2^-53 + n * 2^-61)` is about 2.2e-9. Assert `|value()| <= 2.5e-9`.
- Then copy the LFO, switch the copy to S&H and compare with model index 46665, which proves no cycle was lost.
- Use `process` with a 4096-float buffer and no assertion inside the loop. Record the Debug run time in apply.

### RED-first order

Start from a stub with the full API: setters do nothing and `value()`/`tick()` return `2.0f`, which no valid output can equal. Each unimplemented shape keeps returning `2.0f` until its test exists. The stub is never committed, so tests and code share a commit.

Tests marked G can pass without the feature; prove each with its mutant.

| # | Theme | Test | RED or mutant |
|---|---|---|---|
| 1 | API | `noexcept`, trivially copyable, enum values | RED: does not compile without the header |
| 2 | Phase | Saw up on the exact grid; first tick is phase 0 | RED |
| 3 | Shapes | Other shapes on the exact grid; phase 0 values; duty counts | RED per shape |
| 4 | Offset | Exact grid with offsets, including negative and above 1 | RED |
| 5 | Accuracy | Inexact grid | G: float phase |
| 6 | Rate | Change before tick `k` first affects `k + 1`; bounded step for sine and triangle | RED |
| 7 | Rate | Clamps at control rates 1, 100, 1024; `prepare` re-clamps both ways | RED |
| 8 | Sanitising | Each invalid input equals its documented replacement; output finite and in [-1, 1] | RED, except NaN rate, offset and phase (G) |
| 9 | Lifecycle | `reset`, `retrigger`, `setPhase`, `prepare`: next value | RED |
| 10 | Calls | `value()` equals the next `tick()`; `process` in chunks 1/7/512 equals ticks; no-op calls | G: advance on a no-op call |
| 11 | S&H | Known vectors, model match, held for a cycle, seeds | RED |
| 12 | S&H | Index after `reset`, `retrigger`, `setPhase`; offset; `retrigger` right after a completed cycle | RED |
| 13 | S&H | `setPhase(-1e-20)` and `setPhaseOffset(-1e-20)` keep the index | G: remove the 1.0-to-0 mapping |
| 14 | Drift | See above | G: float phase; phase set to 0 on wrap |

In test 10, compare one run with the model first, so that two equally wrong outputs cannot pass.

### Mutation list for apply

Every mutant must fail at least one test.

- **Phase:** advance before returning; `phase_ = 0` on wrap; float phase; remove `++cycle_`; `>` for `>=` in `advance` (only visible through test 12, `retrigger` or `setPhase` right after an exact wrap); the same in `value()`; remove `++c`.
- **Shapes:** swap the saws; triangle shifted by 0.25; `<=` for `<` in square (width 0.25 on the exact grid); unknown shape returns 0.
- **Lifecycle:** `retrigger` without `++cycle_`; `reset` keeps the cycle; `setPhase` clears it; `setSeed` clears it; `setRate` clears the phase; `prepare` skips the clamp, or resets settings.
- **Sanitising:** change each limit and each fallback; remove the 1.0-to-0 mapping.
- **Hash:** change each constant and shift; `cycle` for `cycle + 1`; `>> 41` for `>> 40`.

## Threat Matrix

N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout

No migration required. Nothing uses the class yet.

## Review Workload Forecast

| Commit (one PR, each green in Debug and Release) | Lines |
|---|---|
| 1 `feat(core)`: phase, five shapes, sanitising, lifecycle, CMake (tests 1-10) | ~370 |
| 2 `feat(core)`: cycle counter, S&H, seed, README (tests 11-13) | ~140 |
| 3 `test(core)`: long-run drift (14) | ~25 |
| **Total** | **~535** |

- About 775 to 800 lines if tests overshoot by 65%, so the 800 budget has almost no margin. SDD documents are committed separately.
- **Cut line:** if the diff exceeds 590 lines after commit 1, move commit 2 to a follow-up PR. In an overshoot S&H costs about 210 lines.
- After a cut, `SampleHold`, `setSeed`, the cycle counter and tests 11-13 are left out, value 5 stays reserved in a comment, and the drift test keeps only its saw check. The matching spec requirements must move as well.

## Risks

| Risk | Mitigation |
|---|---|
| Spec uses the other S&H mapping | Reconcile before tasks |
| Spec demands exact edge ticks at inexact rates | Limit exact edge scenarios to the 1024 grid |
| Saw, square and S&H alias at control rate; edges are quantised to one tick | 50 Hz cap; header comment |
| Modulation reaches the filter one cell late, since `setTarget` lands at the end of its ramp | Documented; owned by `mod-filter-drive` |
| Fast-math breaks NaN handling and the bit-exact tests | IEEE requirement in the header; no such flag is set today |
| `std::sin` differs between platforms | Tolerance in tests; no stored sine values |

## Open Questions

- [ ] Confirm the S&H mapping: this design uses the proposal's 24-bit form, the design launch prompt gave a 53-bit form.
- [ ] Confirm the 1 Hz default rate in the spec.

## Spec alignment addendum (orchestrator, before tasks)

The spec was written in parallel with this design and is authoritative where they differ. Resolved points:

- **S&H mapping:** the spec uses the proposal's `(hash >> 40) * 2^-23 - 1` (exact in float, range `[-1, 1 - 2^-23]`), as this design does. The vectors in the spec were recomputed for this mapping and the hash vectors were verified against the published SplitMix64 reference (seed 0, first output `0xE220A8397B1DCDAF`).
- **Accessors:** the spec requires `double phase() const noexcept` (the stored phase in `[0, 1)`) and `std::uint64_t cycle() const noexcept` so tests can measure drift on `cycle() + phase()` against the integer model. Add both to the class (about 2 lines of code).
- **Defaults:** rate 1 Hz, sine, pulse width 0.5, offset 0, seed 0, control rate 1500 Hz (as in the spec).
- **Edge ticks:** exact-edge-tick tests use dyadic grids (control rate 1024 Hz with 4 Hz gives 256 ticks per cycle; control rate 100 Hz with the 25 Hz clamp gives 4 ticks per cycle). Rates such as 3 Hz at 1500 Hz are tested through the drift bound, not through an exact wrap tick.
- **Non-finite inputs:** pulse width +/-inf clamps to the nearer bound; a finite offset wraps into `[0, 1)`; a non-finite offset becomes 0 (spec decisions).
