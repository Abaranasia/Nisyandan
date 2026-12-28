# Spec: mod-lfo

Capability: `mod-lfo`. Namespace `nisyandan`, header-only `Source/core/include/nisyandan/Lfo.h`, types `Lfo` and `LfoShape`. Keywords MUST, MUST NOT, SHOULD, MAY are used as in RFC 2119. Requirement ids are `LFO-n`.

**Scope:** this capability ships five shapes and no sample-and-hold (S&H) and no seed behaviour. S&H and the seed are specified by the follow-up change `mod-lfo-sample-hold` (not yet proposed; seed draft in `openspec/changes/mod-lfo-sample-hold/`). The ids LFO-10 and LFO-11 are reserved for it. See "Reserved / deferred".

## Purpose

Real-time-safe, JUCE-free, deterministic control-rate LFO. It produces one bipolar value in [-1, 1] per control tick for five shapes (sine, triangle, saw up, saw down, square with pulse width); a sixth enumerator, `SampleAndHold`, is reserved (see "Reserved / deferred"). The caller owns the control grid and calls `tick()` or `process()` once per control cell. The output is a pure function of `(phase, settings)`; state is a `double` phase in [0, 1) plus a `uint64_t` cycle counter.

No third-party code.

## Conventions

- Control rate `cr` is the tick rate in Hz given to `prepare`. Rate `r` is in Hz. Increment `inc = r_eff / cr`, where `r_eff` is the clamped rate of LFO-3.
- "Stored phase" `phase()` and "cycle" `cycle()` are the accumulator state. "Unwrapped position" is `cycle() + phase()`.
- "Effective phase" `p` is the phase a shape is evaluated at: `p = phase + offset'`, minus 1 if that sum is `>= 1`, where `offset'` is the offset wrapped into [0, 1) (LFO-8). With offset 0, `p = phase`. (The "effective cycle", `cycle + 1` when that sum was `>= 1`, only matters for S&H and is defined by `mod-lfo-sample-hold`; it is not observable in this capability.)
- "Tick `n`" is the `n`-th call to `tick()` (0-based) after the last `reset()`, `prepare()` or `retrigger()`; the value it returns is the value at the state before that call (LFO-5).
- Dyadic grid `D`: `cr` = 1024, rate 4 Hz, so `inc` = 2^-8 exactly and a cycle is exactly 256 ticks. Every multiple of 2^-8 below 1 is exactly representable and every sum on this grid is exact in `double`. Clamp grid `C`: `cr` = 100, so the maximum rate is 25 Hz and `inc` = 0.25 exactly (4 ticks per cycle).
- Independent model: test code that MUST NOT call `Lfo`. For sine it uses `sinl(2*pi*p)`; for periodic shapes it takes `p` from an integer-based position (for example `n * numerator / denominator`, the `IntPhase` model) with shapes written in a different form from the header.
- Tolerance for continuous shapes (sine, triangle, saw): 1e-6 absolute, against the model value at the model phase. Square is compared exactly, except where the model phase is within 1e-9 of a discontinuity (ties are skipped, never accepted either way).
- "Bit-exact" means equal bit patterns (`memcmp`), within one build. Sine bit-exactness is claimed only within one build, not across standard libraries.
- Shape names in tests: `Sine`, `Triangle`, `SawUp`, `SawDown`, `Square` (enumerators of `LfoShape` with values 0..4); `SampleAndHold` has the permanent value 5.
- The implementation requires IEEE semantics: it MUST NOT be built with `/fp:fast` or `-ffast-math` (stated in the header, as `SvfFilter.h` does).
- No wall-clock timing in tests.

## Requirements

### Requirement: LFO-1 API, purity and build constraints

`Lfo` MUST provide `prepare(double controlRate)`, `setRateHz(double)`, `setShape(LfoShape)`, `setPulseWidth(double)`, `setPhaseOffset(double)`, `setPhase(double)`, `setSeed(std::uint64_t)` (reserved, see "Reserved / deferred"), `retrigger()`, `reset()`, `float tick()`, `process(float* out, int n)`, `float value() const`, and read-only inspection accessors `double phase() const` and `std::uint64_t cycle() const`. `LfoShape` MUST be an enum with underlying type `int` and the six enumerators `Sine = 0`, `Triangle = 1`, `SawUp = 2`, `SawDown = 3`, `Square = 4`, `SampleAndHold = 5`; the values are permanent (append only). All public members MUST be `noexcept`. `Lfo` MUST own no heap memory (trivially copyable), MUST NOT allocate, lock, log or throw, and MUST NOT depend on JUCE. It MUST compile under `/W4 /WX`; `core_links_no_juce` MUST still pass. Setters MUST NOT evaluate or emit a value and MUST NOT call `tick`.

`value()` MUST return, without changing any state, exactly the value the next `tick()` would return (bit-exact). `phase()` MUST be in [0, 1) at all times and `phase()` and `cycle()` MUST report the accumulator state before any offset is applied.

#### Scenario: noexcept, trivial copy and enum values
- Given the header `Lfo.h`
- When `noexcept` of each public member, `std::is_trivially_copyable_v<Lfo>`, the enum underlying type and the enumerator values 0..5 are evaluated in `static_assert`
- Then all hold

#### Scenario: No JUCE
- Given the default build
- When ctest runs
- Then `core_links_no_juce` passes

#### Scenario: value() is const and equal to the next tick
- Given an `Lfo` of each of the five implemented shapes after 137 ticks at `cr` 1500, rate 7.3 Hz, offset 0.2, seed 5
- When `value()` is called three times, then `tick()` once
- Then the three `value()` results and the `tick()` result are bit-exact equal, and `phase()` and `cycle()` read through the three `value()` calls are unchanged

#### Scenario: Copy continues identically
- Given an `Lfo` mid-run (any implemented shape) and a copy of it
- When both produce 1000 further ticks
- Then the outputs are bit-exact

### Requirement: LFO-2 Defaults and lifecycle

A default-constructed `Lfo` MUST behave as if `prepare(1500.0)` had been called with these settings: rate 1 Hz, shape `Sine`, pulse width 0.5, phase offset 0, seed 0, phase 0, cycle 0. Its first `tick()` MUST return exactly `0.0f`.

- `prepare(controlRate)` MUST set the control rate (sanitised per LFO-3), re-apply the clamp to the stored requested rate (LFO-3), perform `reset()`, and keep rate, shape, pulse width, offset and seed.
- `reset()` MUST set phase 0 and cycle 0 and keep all settings.
- `retrigger()` MUST set phase 0 and advance the cycle by one (modulo 2^64, a well-defined unsigned wrap), keep all settings. The next tick after `retrigger()` returns the phase-0 value (with offset 0), with `cycle()` equal to `c + 1`, where `c` was `cycle()` before the call.
- `setPhase`, `setSeed`, `setRateHz`, `setShape`, `setPulseWidth`, `setPhaseOffset` MUST NOT change settings other than their own, and only `setPhase` MUST change the phase; none changes the cycle.
- The first tick after `reset()`, `prepare()`, `retrigger()` or `setPhase(p)` MUST return the shape evaluated at that state (return-then-advance, LFO-5): with offset 0, the phase-0 value of the table in LFO-6 and LFO-7 for the first three calls, and the value at wrapped `p` for `setPhase`.

#### Scenario: Defaults
- Given a fresh `Lfo`
- When `tick()` is called and `phase()` / `cycle()` are read before the call
- Then the result equals `0.0f`, `phase()` is `0.0`, `cycle()` is `0`; the default shape is Sine and width 0.5; after 1500 ticks, one more cycle has elapsed to within 1e-9 (rate 1 Hz at 1500 Hz)

#### Scenario: Default rate after prepare
- Given a fresh `Lfo` on which `setRateHz` was never called
- When `prepare(1500.0)` is called and 1500 ticks are produced
- Then one cycle has elapsed to within 1e-9 (rate 1 Hz, not 2 Hz)

#### Scenario: Reset keeps settings
- Given shape `Square`, width 0.25, offset 0.3, rate 5 Hz, seed 9, run 700 ticks, then `reset()`
- When 700 ticks are produced
- Then they equal those of a fresh `Lfo` given the same setters, bit-exactly

#### Scenario: Prepare keeps settings and resets
- Given settings as above run for 700 ticks, then `prepare(1500.0)`
- When `phase()` and `cycle()` are read and 700 ticks are produced
- Then `phase()` is `0.0`, `cycle()` is `0`, and the ticks equal those of the fresh `Lfo` above, bit-exactly

#### Scenario: Retrigger on continuous shapes
- Given each implemented shape on grid D at cycle 1, phase 102/256 (358 ticks)
- When `retrigger()` is called
- Then `phase()` is `0.0`, `cycle()` is 2 (increased by one), and the next tick returns the phase-0 value of the shape

#### Scenario: Setters keep phase and cycle
- Given grid D at 300 ticks (cycle 1, phase 44/256)
- When `setRateHz`, `setShape`, `setPulseWidth`, `setPhaseOffset` and `setSeed` are each called
- Then `phase()` is exactly 44/256 and `cycle()` is 1

#### Scenario: Process no-op
- Given a running `Lfo`
- When `process(nullptr, 64)`, `process(buf, 0)` and `process(buf, -1)` are called
- Then `buf` is unmodified, and `phase()` and `cycle()` are bit-exact unchanged, so later ticks equal a run without those calls

### Requirement: LFO-3 Rate and control-rate sanitising

The control rate used MUST be 1500 Hz if the argument to `prepare` is not finite or outside [1, 1e9] (1 and 1e9 are valid). The effective rate `r_eff` MUST be the stored requested rate clamped to `[0, min(50, 0.25 * cr)]` Hz after sanitising the request: NaN, negative values (including `-inf`) become 0; `+inf` and any value above the maximum become the maximum. The requested rate MUST be stored as given (after the NaN, negative and inf rules) so that a later `prepare` with another control rate re-applies the clamp to it. Because `inc <= 0.25`, a tick MUST advance by at most one cycle boundary.

#### Scenario: Clamp to the maximum
- Given grid C (`cr` = 100, maximum 25 Hz) and requested rates 25.5, 26, 1e9, 1e308 and `+inf`
- When 40 ticks are produced and `phase()` / `cycle()` are read after each
- Then for each request, after `n` ticks (n = 1..40) `phase()` is exactly `(n mod 4) / 4` and `cycle()` is exactly `floor(n/4)`, and values lie in [-1, 1]

#### Scenario: Zero, negative and NaN hold
- Given requested rates NaN, -1, -1e308, `-inf` and 0, after `reset()` and a `setPhase(0.3)`
- When 1000 ticks are produced
- Then `phase()` is bit-exact `0.3` and `cycle()` is 0 after every tick, and every output is bit-exact equal to the first

#### Scenario: Maximum scales with control rate
- Given `cr` in {1, 4, 100, 1000, 1500, 1e9} and a requested rate of 1000 Hz
- When 4000 ticks are produced
- Then the unwrapped position equals `n * min(50, 0.25 * cr) / cr` within 1e-9 (exactly 0.25 per tick for `cr` <= 200)

#### Scenario: Prepare re-applies the clamp
- Given `setRateHz(50)`, then `prepare(100)`, 8 ticks, then `prepare(1500)`
- When ticks are produced
- Then after the first `prepare` the position advances 0.25 per tick, and after `prepare(1500)` it advances `50/1500` per tick (unwrapped position within 1e-9 of the model)

#### Scenario: Invalid control rate
- Given `prepare` with NaN, `+inf`, `-inf`, 0, 0.5, -3, 1e9 * 1.0001, 1e308
- When rate 3 Hz is set and 3000 ticks are produced
- Then the unwrapped position matches `n * 3 / 1500` within 1e-9; and, as valid boundary values, `prepare(1.0)` (3 Hz clamped to 0.25 Hz, `inc` 0.25 exactly) and `prepare(1e9)` (`inc` = 3 / 1e9) give positions `n * 0.25` and `n * 3 / 1e9` respectively, within 1e-9

### Requirement: LFO-4 Phase accumulation, period and drift

Each tick MUST advance the stored phase by `inc` in `double`; when the result is `>= 1` it MUST subtract 1 and increment the cycle by one. The unwrapped position after `n` ticks at a constant rate MUST equal `n * r_eff / cr` within 1e-9 cycle for `n` up to 1e7. The cycle counter MUST be `uint64_t`.

The drift bound (<= 1e-9 cycle) is the authoritative accuracy requirement. Where `r_eff / cr` is not exact in binary the accumulated phase can sit just below a wrap when the ideal position is exactly on it, so a wrap (an edge) MAY land one tick late or early. Consequently the per-cycle tick count is `floor(cr / r)` or `ceil(cr / r)`; where `floor` equals `ceil` (`cr / r` is exactly an integer) a cycle MAY take one tick more or one tick fewer than `cr / r`. The tested envelope is `floor(cr / r)` to `ceil(cr / r)` ticks per cycle, widened by one tick on each side only when `cr / r` is an exact integer. An individual late wrap never accumulates into a missed cycle: the drift bound still holds.

#### Scenario: Dyadic grid is exact
- Given grid D (`cr` 1024, 4 Hz), `reset()`
- When 4096 ticks are produced, reading `phase()` and `cycle()` after tick `n`
- Then `phase()` equals `(n mod 256) / 256` exactly and `cycle()` equals `n / 256` exactly, for every `n`

#### Scenario: 3 Hz at 1500 Hz over 1e7 ticks
- Given `cr` 1500, rate 3 Hz (exactly 500 ticks per cycle, `inc` = 1/500 not representable in `double`), `reset()`
- When 1e7 ticks are produced in blocks of 1000
- Then at every `n` a multiple of 1000 (and at `n` = 1e7), `|(cycle() + phase()) - n * 3 / 1500| <= 1e-9` with the model using integer arithmetic for `n * 3 / 1500`, and `phase()` is in [0, 1) at every observation
- And at `n` = 1e7 either `cycle()` is 20000 with `phase()` within 1e-9 of 0, or `cycle()` is 19999 with `phase()` within 1e-9 of 1 (the exact wrap tick is not asserted: rounding may move it by one tick)

#### Scenario: Other rates
- Given `cr` in {1500, 44100/32 = 1378.125, 96000/32 = 3000} and rates 0.1, 1, 7.3, 20, 50 Hz (all within the clamp)
- When 1e6 ticks are produced
- Then the unwrapped position matches `n * r / cr` within 1e-9 at every 1000th tick, and every gap between consecutive cycle increments is `floor(cr/r)` or `ceil(cr/r)` ticks, widened by one tick on each side (`floor(cr/r) - 1` to `ceil(cr/r) + 1`) only where `floor(cr/r)` equals `ceil(cr/r)`
- And at least `0.99 * 1e6 * r / cr` cycles were counted (non-vacuity)

### Requirement: LFO-5 Tick order and rate changes

`tick()` MUST return the value at the state before the call and then advance the phase (return, then advance). `setRateHz` MUST change only the increment: it MUST NOT change phase or cycle, and a rate set before tick `k` MUST take effect in the advance performed by tick `k`, so it first affects the value of tick `k + 1`. `setShape`, `setPulseWidth` and `setPhaseOffset` MUST take effect at the next evaluated value (the next `value()` or `tick()`), without moving the phase. `setSeed` has no effect on output (reserved).

#### Scenario: Return then advance
- Given grid D, shape `SawUp`, `reset()`
- When four ticks are produced
- Then the returns are exactly `-1.0f`, `-1 + 2/256`, `-1 + 4/256`, `-1 + 6/256` (as floats of the exact doubles), and `phase()` after the fourth tick is exactly `4/256`

#### Scenario: Rate change keeps phase
- Given grid D, shape `SawUp`, 10 ticks produced (tick 9 done, stored phase 10/256), then `setRateHz(8)` before tick 10
- When `phase()` is read immediately, then tick 10 and tick 11 are produced
- Then `phase()` immediately after the call is bit-exact `10/256`, tick 10 returns `2*(10/256) - 1`, `phase()` after tick 10 is exactly `12/256`, and tick 11 returns `2*(12/256) - 1`

#### Scenario: No jump on rate automation
- Given sine at `cr` 1500 and rate changed at ticks 100, 211 and 523 among 0.5, 3, 17 and 50 Hz
- When 1000 ticks are produced
- Then the stored phase after each tick equals the previous phase plus the increment of the rate in force, and `|v[n+1] - v[n]| <= 2*pi*(50/1500) + 1e-6` for every `n`, including across each change

#### Scenario: Zero rate resumes from the held phase
- Given rate 3 Hz at 1500 Hz, 123 ticks, `setRateHz(0)`, 500 ticks, then `setRateHz(3)`
- When ticks continue
- Then during the hold every output and `phase()` equal those at the moment of the change, and after resuming the unwrapped position advances from the held value at 0.002 per tick (within 1e-9)

### Requirement: LFO-6 Continuous shapes

At effective phase `p` and pulse width irrelevant, outputs MUST be:

| Shape | Value | At `p = 0` |
|---|---|---|
| `Sine` | `sin(2*pi*p)` | 0, rising |
| `Triangle` | `4p` for `p < 0.25`; `2 - 4p` for `0.25 <= p < 0.75`; `4p - 4` for `p >= 0.75` | 0, rising (+1 at 0.25, 0 at 0.5, -1 at 0.75) |
| `SawUp` | `2p - 1` | -1 |
| `SawDown` | `1 - 2p` | +1 |

The output MUST be finite and within [-1, 1] for all `p` in [0, 1).

#### Scenario: Phase-0 values
- Given offset 0 and a fresh state, after `reset()`, `retrigger()` or `setPhase(0)`
- When `value()` is read for each shape
- Then `Sine` and `Triangle` equal `0.0f` (+0 or -0 accepted), `SawUp` equals `-1.0f`, `SawDown` equals `+1.0f`

#### Scenario: Match the model over a cycle
- Given `cr` 1024, rates 4 Hz, and also `cr` 1500 with 7.3 Hz, each shape of the table, offset 0, 10 cycles
- When ticks are produced
- Then each output is within 1e-6 of the model at the model phase of that tick; sine is within 1e-6 of `sin(2*pi*p)`

#### Scenario: Triangle and saw are piecewise linear
- Given grid D, `Triangle`, `SawUp`, `SawDown`, 256 ticks
- When the outputs are read
- Then triangle values at ticks 64, 128, 192 are `+1`, `0`, `-1` within 1e-6; second differences of triangle are 0 within 1e-6 except at ticks 63..65, 127..129 and 191..193; saw differences between consecutive ticks equal `+2/256` (up) and `-2/256` (down) within 1e-6, except at the wrap

#### Scenario: Sine symmetry points
- Given grid D, `Sine`, 256 ticks
- When ticks at phases 0, 0.25, 0.5, 0.75 are read
- Then they are 0, +1, 0, -1 within 1e-6

### Requirement: LFO-7 Square and pulse width

`Square` MUST output `+1` if effective phase `p < width'` and `-1` otherwise, where `width'` is the stored pulse width. The pulse width MUST be clamped to [0.05, 0.95] when set: NaN becomes 0.5, `-inf` and values below 0.05 become 0.05, `+inf` and values above 0.95 become 0.95. At `p = 0` and offset 0 the output MUST be `+1`. Output MUST be exactly `+1.0f` or `-1.0f`.

#### Scenario: Phase 0 and edge
- Given offset 0, width 0.5, grid D, `reset()`
- When 256 ticks are produced
- Then ticks 0..127 are `+1.0f` and ticks 128..255 are `-1.0f` (the boundary `p = 0.5` is exactly representable and gives `-1`)

#### Scenario: Duty equals pulse width within one tick
- Given grid D, widths 0.05, 0.1, 0.3125, 0.5, 0.75, 0.95, 20 cycles
- When the ticks equal to `+1` per cycle are counted
- Then each cycle has `ceil(256 * width)` `+1` ticks (exact, `p = k/256` is exact), and for `cr` 1500 with 7.3 Hz the count over 1000 cycles matches `width * ticksTotal` within one tick per cycle

#### Scenario: Width clamp
- Given grid D and widths `-1`, 0, 0.01, 0.05, 0.95, 0.99, 1, 7, `-inf`, `+inf`, NaN
- When one cycle is produced
- Then the `+1` tick counts are 13 (0.05 clamped: `ceil(12.8)`), 13, 13, 13, 244, 244, 244, 244, 13, 244 and 128 respectively

#### Scenario: Both halves are visible at maximum rate
- Given `cr` 1378 Hz and above (for example 1378, 1500, 44100/32), rate 50 Hz, widths 0.05 and 0.95
- When 10 cycles are produced
- Then every cycle contains at least one `+1` tick and at least one `-1` tick

### Requirement: LFO-8 Phase offset at evaluation

The offset MUST be applied at evaluation and MUST NOT change the stored phase or cycle. Its value MUST be wrapped into [0, 1): finite values `o` become `o - floor(o)` with a result of exactly 1.0 mapped to 0; NaN, `+inf` and `-inf` become 0. The effective phase is defined in Conventions.

#### Scenario: Offset shifts the waveform
- Given grid D and offsets 0, 0.25, 0.5, 0.75, 0.125, -0.25, 1.25, 5.5 for each implemented shape, 256 ticks
- When outputs are compared with the model at `wrap(p_n + offset)`
- Then continuous shapes are within 1e-6 and `Square` matches exactly

#### Scenario: Offset does not touch state
- Given any state and `setPhaseOffset` with 0.3, 7.9, -2.2, NaN, `+inf`
- When `phase()` and `cycle()` are read before and after the call
- Then they are bit-exact unchanged

#### Scenario: Wrap at the top
- Given offset 0.75 on grid D, `SawUp`
- When 256 ticks are produced
- Then tick `n` returns the saw value of `((n + 192) mod 256) / 256` exactly (as float), so tick 64 is `-1` (wrap) and tick 63 is `2*(255/256) - 1`

#### Scenario: Offset sum rounding to 1
- Given stored phase `1 - 2^-53` (via `setPhase`) and offsets that round `phase + offset` to exactly 1.0 (multiples of `2^-53`)
- When `value()` is read
- Then the effective phase is 0 (`SawUp` gives exactly `-1.0f`, never +1) and the stored phase is bit-exact unchanged

### Requirement: LFO-9 setPhase

`setPhase(p)` MUST set the stored phase to `p` wrapped into [0, 1) and MUST keep the cycle. Wrap: finite `p` becomes `p - floor(p)` with a result of exactly 1.0 mapped to 0; NaN, `+inf` and `-inf` become 0. The next tick MUST return the value at the wrapped phase (with the cycle unchanged).

#### Scenario: Wrapping
- Given `setPhase` with 0, 0.5, 1, -0.25, 2.5, -1e-20, `-0.0`, 1e300, -1e300, NaN, `+inf`, `-inf`
- When `phase()` is read after each call
- Then results are `0`, `0.5`, `0`, `0.75`, `0.5`, `0` (the tiny negative rounds to 1.0 and maps to 0), `0`, a value in [0, 1) for the two huge values, and `0` for the three non-finite values; `phase()` is always in [0, 1)

#### Scenario: Largest phase below 1 is kept
- Given `setPhase(1 - 2^-53)` (the largest double below 1)
- When `phase()` is read, then one tick at rate 0
- Then `phase()` is bit-exact `1 - 2^-53`, and the output is a legal value in [-1, 1]

#### Scenario: Value at the new phase and cycle kept
- Given grid D at cycle 1 (300 ticks), each implemented shape, `setPhase(0.9)` then `setPhase(0.3125)`
- When `cycle()` is read and the next two ticks return
- Then `cycle()` is 1, the first tick equals the model at 0.3125 (1e-6 or exact) and the tick after it is at 0.3125 + 1/256

### Requirement: LFO-10 Reserved (sample-and-hold hash and value mapping)

Reserved for change `mod-lfo-sample-hold`. This capability specifies nothing under this id. See "Reserved / deferred".

### Requirement: LFO-11 Reserved (sample-and-hold behaviour and seed)

Reserved for change `mod-lfo-sample-hold`. This capability specifies nothing under this id. See "Reserved / deferred".

### Requirement: LFO-12 Block-size independence

`process(out, n)` MUST write `n` consecutive tick values and advance exactly as `n` calls to `tick()`. For any sequence of setter, `retrigger`, `reset` and `setPhase` calls at the same absolute ticks, the output MUST NOT depend on how the stream is split into `process` and `tick` calls.

#### Scenario: Chunk sizes
- Given `cr` in {1500, 44100/32, 1024}, each of the five implemented shapes, offset 0.37, pulse width 0.2, 5000 ticks
- When produced per tick versus `process` in chunks of 1, 7, 64 and 512 (last chunk short)
- Then all outputs are bit-exact, and `phase()` and `cycle()` at the end are bit-exact equal

#### Scenario: Rate change at the same absolute tick
- Given the setup above and `setRateHz` to a different rate before absolute tick 1234 (and 2500), with `process` chunk boundaries placed so the call lands at those ticks
- When compared with the per-tick run with the same calls before the same ticks
- Then all outputs are bit-exact

#### Scenario: Retrigger and setPhase at the same absolute tick
- Given the same setup, `retrigger()` before tick 777 and `setPhase(0.6)` before tick 3000
- When processed per tick versus chunks
- Then all outputs are bit-exact

#### Scenario: Process equals repeated tick
- Given an `Lfo` and a copy
- When `process(buf, 1000)` on one and 1000 `tick()` calls on the other
- Then `buf` equals the tick results bit-exactly and the final state equals that of the copy

### Requirement: LFO-13 Robustness

For every implemented shape, including an unknown enum value, and every input below, the output of `value()`, `tick()` and `process()` MUST be finite and within [-1, 1], and `phase()` MUST stay in [0, 1). An unknown `LfoShape` value (for example `static_cast<LfoShape>(99)` or `-1`) MUST behave exactly as `Sine`, bit-exact.

| Input | Values |
|---|---|
| `setRateHz` | NaN, `+inf`, `-inf`, -1, 0, 1e308, `denorm_min`, 1e9 |
| `prepare` | NaN, `+inf`, `-inf`, 0, 0.5, 1, 1e9, 1e9 * 1.001, 1e308, -1 |
| `setPhaseOffset` | NaN, `+inf`, `-inf`, -1e308, 1e308, -3.7, 2.2 |
| `setPulseWidth` | NaN, `+inf`, `-inf`, -1, 0, 1, 1e308 |
| `setPhase` | NaN, `+inf`, `-inf`, -1e308, 1e308, -1e-20 |
| `setShape` | `static_cast<LfoShape>(99)`, `static_cast<LfoShape>(-1)` |
| `setSeed` | 0, 1, `UINT64_MAX`, 0x8000000000000000 (accepted, no effect on output) |

#### Scenario: Input matrix
- Given one `Lfo` per combination of each implemented shape (five shapes plus the unknown values), each single bad input from the table applied in turn, and then all bad inputs together
- When `value()` then 2000 ticks via `tick()` and 2000 via `process()` are produced
- Then every output is finite and in [-1, 1], and `phase()` is in [0, 1) after every call

#### Scenario: Unknown shape acts as sine
- Given `setShape(static_cast<LfoShape>(99))` and a `Sine` `Lfo` with the same other settings
- When 5000 ticks are produced
- Then outputs are bit-exact equal

#### Scenario: Sanitised value equals the neutral value
- Given a NaN `setPhaseOffset`, `+inf` `setPhase`, NaN `setPulseWidth`
- When compared with offset 0, `setPhase(0)` and width 0.5 respectively
- Then the output sequence is bit-exact equal in each pair

## Reserved / deferred

Sample-and-hold and the seed are NOT part of this capability; they are specified by the follow-up change `mod-lfo-sample-hold`. In this capability:

- `LfoShape::SampleAndHold` (value 5) is a reserved shape. It exists in the enum so the value is permanent, and currently evaluates as `Sine` (the unknown-shape fall-through). Callers MUST NOT rely on that output: it changes when `mod-lfo-sample-hold` lands.
- `setSeed(std::uint64_t)` stores a seed that has no effect yet. The seed is kept by `reset()` and `prepare()` and is not touched by any other call. It is only meaningful in `mod-lfo-sample-hold`. Seed retention across `reset()` and `prepare()` is unobservable through the public API until `mod-lfo-sample-hold`.
- The requirement ids LFO-10 and LFO-11 are reserved for `mod-lfo-sample-hold` (hash and value mapping; behaviour and seed). The S&H scenarios that belong under LFO-2, LFO-8, LFO-9, LFO-12 and LFO-13 are not specified here and move with them. The carried-over draft is in `openspec/changes/mod-lfo-sample-hold/specs/mod-lfo/spec.md`.
- Header-documented S&H consequences of `retrigger()` (it can repeat an S&H value once when an offset has already advanced the effective cycle, and right after a tick that completed a cycle it skips an index that was never heard) have no observable effect while sample-and-hold is reserved.

## Test files and layout

`tests/test_lfo.cpp`, registered in `tests/CMakeLists.txt`. Catch2 v3.8.1. Run Debug and Release. Tests are named `LFO-n ...`, tagged `[lfo][LFO-n]`, and written before the implementation (Strict TDD). The file header maps spec ids to cases: LFO-1, 2, 3, 4, 5, 6, 7, 8, 9, 12 and 13 are covered; LFO-10 and LFO-11 are deferred to `mod-lfo-sample-hold` together with the S&H scenarios of LFO-2, LFO-8, LFO-9, LFO-12 and LFO-13. Test-side models (`IntPhase`, `modelShape`, long double sine) live in the test file and MUST NOT call `Lfo`. The README status line and core contents list `Lfo` (sample-and-hold stated as reserved); they have no spec scenario.

## Out of scope

Sample-and-hold and the seed (SplitMix64 hash, value mapping, retrigger and seed semantics; specified by `mod-lfo-sample-hold`); smoothed random, fade-in, tempo-sync helpers (including a setter for the cycle counter), polarity and depth (matrix slot); ADSR, modulation matrix, control-grid driver, plugin wiring, parameters and UI; audio-rate LFO and band-limiting; derived-rate or musical-division helpers; delaying values to match the filter ramp (owned by `mod-filter-drive`). A compile-time fast-math guard is a separate chore.
