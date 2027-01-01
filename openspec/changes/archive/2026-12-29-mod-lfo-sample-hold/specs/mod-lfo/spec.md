# Delta for mod-lfo

Change `mod-lfo-sample-hold`. Conventions, grids D and C, the independent model and tolerances of `openspec/specs/mod-lfo/spec.md` apply. Definitions added here:

- Effective cycle `k`: `cycle + 1` (modulo 2^64) if `phase + offset'` was `>= 1`, else `cycle`. With offset 0, `k = cycle`.
- "Periodic shapes": `Sine`, `Triangle`, `SawUp`, `SawDown`, `Square`. "Six shapes": these plus `SampleAndHold` (S&H).
- S&H is compared exactly. `v(seed, k)` is defined in LFO-10.

## ADDED Requirements

### Requirement: LFO-10 Sample-and-hold hash and value mapping

`SampleAndHold` MUST output a value that is a pure function of `(seed, k)`, using the SplitMix64 mix `M` (Steele, Lea, Flood, "Fast Splittable Pseudorandom Number Generators", 2014):

```
M(z): z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9
      z = (z ^ (z >> 27)) * 0x94D049BB133111EB
      return z ^ (z >> 31)                              (all modulo 2^64)
hash(seed, k) = M(seed + (k + 1) * 0x9E3779B97F4A7C15)  (modulo 2^64)
v(seed, k)    = (double)(hash >> 40) * 2^-23 - 1
output        = (float) v(seed, k)                      (exact; in [-1, 1 - 2^-23])
```

`hash(seed, k)` equals output `k` (0-based) of the sequential SplitMix64 generator started from `seed`, which adds `0x9E3779B97F4A7C15` to its state and returns `M(state)`. Any `uint64_t` seed MUST be valid, including 0.

Known-answer vectors. Provenance: only seed 0, `k` = 0 (marked P) was matched to the published SplitMix64 reference. All other hashes are DERIVED with an independent Python implementation of the same algorithm (recorded in the change `README.md`), not matched to a published source. Test code MUST reproduce them with its own sequential model; a mismatch MUST be investigated, not resolved by copying `Lfo` output.

| `k` | seed 0 | seed 1 | seed 0x123456789ABCDEF0 |
|---|---|---|---|
| 0 | 0xe220a8397b1dcdaf (P) | 0x910a2dec89025cc1 | 0x161922c645ce50e8 |
| 1 | 0x6e789e6aa1b965f4 | 0xbeeb8da1658eec67 | 0xad760cafa1697b60 |
| 2 | 0x06c45d188009454f | 0xf893a2eefb32555e | 0x3501ff44902ca50d |
| 3 | 0xf88bb8a8724c81ec | 0x71c18690ee42c90b | 0x417cb9a826d831df |
| 4 | 0x1b39896a51a8749b | 0x71bb54d8d101b5b9 | 0x99af6f9b0c4476b6 |

Doubles `v`, derived from the hashes above:

| seed | k = 0 | k = 1 | k = 2 |
|---|---|---|---|
| 0 | 0.7666215896606445 | -0.13694405555725098 | -0.9471324682235718 |
| 1 | 0.13312304019927979 | 0.49156343936920166 | 0.9420053958892822 |
| 0x123456789ABCDEF0 | -0.8273580074310303 | 0.3551650047302246 | -0.5858765840530396 |

#### Scenario: Model matches the vectors
- Given the test-side sequential model for the three seeds
- When outputs 0..4 and the counter form `hash(seed, k)` are computed
- Then both equal the table, and the two forms agree for `k` in 0..1000

#### Scenario: Lfo outputs equal the vectors
- Given S&H, offset 0, each table seed set with `setSeed`, `reset()`
- When `value()` is read, then after each of four `retrigger()` calls
- Then the values equal `(float)v(seed, k)` for `k` = 0..4 bit-exactly, and for `k` = 0..2 the literal doubles cast to float

#### Scenario: Vectors through the wrap
- Given S&H seed 0, grid D, 5 * 256 ticks
- When ticks 0, 256, 512, 768, 1024 are read
- Then they equal `(float)v(0, k)` for `k` = 0..4 bit-exactly

#### Scenario: Default seed
- Given a fresh `Lfo` set to `SampleAndHold`
- When `value()` is read
- Then it equals `static_cast<float>(0.7666215896606445)`

#### Scenario: Extreme seeds and range
- Given seeds `UINT64_MAX` and 0x8000000000000000 on grid C
- When S&H values for `k` = 0..1000 are produced
- Then they equal the model bit-exactly (including modulo 2^64 wrap) and lie in [-1, 1]

### Requirement: LFO-11 Sample-and-hold behaviour and seed

S&H MUST hold one value for the entire effective cycle and MUST change value only when the effective cycle changes (or the seed is changed). `setSeed(s)` MUST apply to the next evaluated value, even mid-hold, MUST keep phase and cycle, and MUST NOT otherwise perturb state. Equal seeds and settings MUST give equal sequences. Difference between seeds is required only for the tested seeds of the scenarios below; 24-bit values MAY coincide for other seeds or indices. Seeds differing by a multiple `n` of `0x9E3779B97F4A7C15` (modulo 2^64) give the same sequence shifted by `n`; the header MUST document this. Callers are responsible for giving each `Lfo` a distinct seed.

#### Scenario: Constant within a cycle
- Given S&H seed 0, grid D, offset 0, 20 cycles
- When ticks are produced
- Then the 256 values of each cycle are bit-exact equal and the value changes at every tick `256 * c`, `c` = 1..19

#### Scenario: Deterministic per seed
- Given two `Lfo` with seed 42 and equal settings, one using `tick`, one `process` in chunks
- When 10000 ticks are produced, then `reset()` and repeated
- Then all runs are bit-exact equal

#### Scenario: Tested seeds differ
- Given seeds 0, 1 and 0x123456789ABCDEF0
- When values are compared
- Then for each `k` = 0..4 the three differ pairwise, and seeds 0 and 1 differ in at least 62 of `k` = 0..63

#### Scenario: Seed change keeps position
- Given S&H seed 0, grid D, after 5 * 256 + 179 ticks
- When `setSeed(1)` is called
- Then `phase()` (179/256) and `cycle()` (5) are unchanged, and `value()` and the next tick equal `(float)v(1, 5)`

#### Scenario: Seed change mid-hold
- Given S&H seed 0 mid-cycle
- When `setSeed(1)` is called and ticks continue past the wrap
- Then the rest of the cycle holds the seed 1 value of that cycle, and after the wrap that of the next

#### Scenario: Distribution
- Given seeds 0, 1 and 0x123456789ABCDEF0, grid C, one sample at each tick `4c`, `c` < 100000
- When mean and standard deviation are computed
- Then `|mean| <= 0.01`, deviation is in [0.55, 0.60] and all samples are in [-1, 1]

#### Scenario: Shape switch
- Given S&H mid-cycle 4
- When `setShape(Sine)` and then `setShape(SampleAndHold)` are called
- Then phase and cycle are unchanged and `value()` equals the value before the switch

## MODIFIED Requirements

### Requirement: LFO-1 API, purity and build constraints

`Lfo` MUST provide `prepare(double controlRate)`, `setRateHz(double)`, `setShape(LfoShape)`, `setPulseWidth(double)`, `setPhaseOffset(double)`, `setPhase(double)`, `setSeed(std::uint64_t)`, `retrigger()`, `reset()`, `float tick()`, `process(float* out, int n)`, `float value() const`, and read-only inspection accessors `double phase() const` and `std::uint64_t cycle() const`. `LfoShape` MUST be an enum with underlying type `int` and the six enumerators `Sine = 0`, `Triangle = 1`, `SawUp = 2`, `SawDown = 3`, `Square = 4`, `SampleAndHold = 5`; the values are permanent (append only). All public members MUST be `noexcept`. `Lfo` MUST own no heap memory (trivially copyable), MUST NOT allocate, lock, log or throw, and MUST NOT depend on JUCE. It MUST compile under `/W4 /WX`; `core_links_no_juce` MUST still pass. Setters MUST NOT evaluate or emit a value and MUST NOT call `tick`.

`value()` MUST return, without changing any state, exactly the value the next `tick()` would return (bit-exact). `phase()` MUST be in [0, 1) at all times and `phase()` and `cycle()` MUST report the accumulator state before any offset is applied.
(Previously: `setSeed` was reserved.)

#### Scenario: noexcept, trivial copy and enum values
- Given the header `Lfo.h`
- When `noexcept` of each public member, `std::is_trivially_copyable_v<Lfo>`, the enum underlying type and the enumerator values 0..5 are evaluated in `static_assert`
- Then all hold

#### Scenario: No JUCE
- Given the default build
- When ctest runs
- Then `core_links_no_juce` passes

#### Scenario: value() is const and equal to the next tick
- Given an `Lfo` of each of the six shapes after 137 ticks at `cr` 1500, rate 7.3 Hz, offset 0.2, seed 5
- When `value()` is called three times, then `tick()` once
- Then the three `value()` results and the `tick()` result are bit-exact equal, and `phase()` and `cycle()` read through the three `value()` calls are unchanged

#### Scenario: Copy continues identically
- Given an `Lfo` mid-run (any of the six shapes) and a copy of it
- When both produce 1000 further ticks
- Then the outputs are bit-exact

### Requirement: LFO-2 Defaults and lifecycle

A default-constructed `Lfo` MUST behave as if `prepare(1500.0)` had been called with these settings: rate 1 Hz, shape `Sine`, pulse width 0.5, phase offset 0, seed 0, phase 0, cycle 0. Its first `tick()` MUST return exactly `0.0f`.

- `prepare(controlRate)` MUST set the control rate (sanitised per LFO-3), re-apply the clamp to the stored requested rate (LFO-3), perform `reset()`, and keep rate, shape, pulse width, offset and seed.
- `reset()` MUST set phase 0 and cycle 0 and keep all settings; the S&H sequence replays from cycle 0.
- `retrigger()` MUST set phase 0 and advance the cycle by one (modulo 2^64, a well-defined unsigned wrap), keep all settings. The next tick after `retrigger()` returns the phase-0 value (with offset 0), with `cycle()` equal to `c + 1`, where `c` was `cycle()` before the call. For S&H this moves to the next cycle's value instead of replaying. With an offset that had already advanced `k`, the value repeats once; right after a tick that completed a cycle, one never-returned index is skipped.
- `setPhase`, `setSeed`, `setRateHz`, `setShape`, `setPulseWidth`, `setPhaseOffset` MUST NOT change settings other than their own, and only `setPhase` MUST change the phase; none changes the cycle.
- The first tick after `reset()`, `prepare()`, `retrigger()` or `setPhase(p)` MUST return the shape evaluated at that state (return-then-advance, LFO-5): with offset 0, the value given by LFO-6, LFO-7 and LFO-10 at phase 0 for the first three calls, and at wrapped `p` for `setPhase`.
(Previously: no S&H replay or retrigger behaviour.)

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
- Given each periodic shape on grid D at cycle 1, phase 102/256 (358 ticks)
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

#### Scenario: S&H replays and keeps the seed
- Given S&H seed 7, `cr` 1500, rate 50 Hz, run 5000 ticks, then `reset()` or `prepare(1500.0)`
- When 5000 ticks are produced
- Then they equal the first 5000 ticks of a fresh `Lfo` with the same settings, bit-exactly

#### Scenario: Retrigger moves to the next S&H value
- Given S&H seed 0, offset 0, `reset()`
- When `value()` is read, then after each of two `retrigger()` calls
- Then cycles are 0, 1, 2 and values are `(float)v(0, k)`, pairwise different

#### Scenario: Retrigger with offset repeats once
- Given S&H, offset 0.5, stored phase 0.6 at cycle `c`
- When `value()` is read before and after `retrigger()`
- Then the two are equal, and the next value change is at stored phase 0.5

#### Scenario: Retrigger skips an unheard value
- Given S&H seed 0, grid C, after 4 ticks (cycle 1, phase 0)
- When `retrigger()` is called
- Then the next tick returns `(float)v(0, 2)`; `v(0, 1)` was never returned

### Requirement: LFO-5 Tick order and rate changes

`tick()` MUST return the value at the state before the call and then advance the phase (return, then advance). `setRateHz` MUST change only the increment: it MUST NOT change phase or cycle, and a rate set before tick `k` MUST take effect in the advance performed by tick `k`, so it first affects the value of tick `k + 1`. `setShape`, `setPulseWidth`, `setPhaseOffset` and `setSeed` MUST take effect at the next evaluated value (the next `value()` or `tick()`), without moving the phase.
(Previously: `setSeed` had no effect on output.)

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

### Requirement: LFO-8 Phase offset at evaluation

The offset MUST be applied at evaluation and MUST NOT change the stored phase or cycle. Its value MUST be wrapped into [0, 1): finite values `o` become `o - floor(o)` with a result of exactly 1.0 mapped to 0; NaN, `+inf` and `-inf` become 0. The effective phase is defined in Conventions. S&H MUST use the effective cycle `k`, so its steps shift with the offset.
(Previously: the effective cycle was not observable.)

#### Scenario: Offset shifts the waveform
- Given grid D and offsets 0, 0.25, 0.5, 0.75, 0.125, -0.25, 1.25, 5.5 for each periodic shape, 256 ticks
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
- Then the effective phase is 0 (`SawUp` gives exactly `-1.0f`, never +1), S&H uses `k = cycle + 1`, and the stored phase is bit-exact unchanged

#### Scenario: Offset steps S&H
- Given S&H seed 0, grid D, offset 0.25, 768 ticks
- When values are compared with the model
- Then `k` is 0 for ticks 0..191, 1 for 192..447, 2 for 448..703 and 3 for 704..767

### Requirement: LFO-9 setPhase

`setPhase(p)` MUST set the stored phase to `p` wrapped into [0, 1) and MUST keep the cycle. Wrap: finite `p` becomes `p - floor(p)` with a result of exactly 1.0 mapped to 0; NaN, `+inf` and `-inf` become 0. The next tick MUST return the value at the wrapped phase (with the cycle unchanged).
(Previously: no S&H scenario.)

#### Scenario: Wrapping
- Given `setPhase` with 0, 0.5, 1, -0.25, 2.5, -1e-20, `-0.0`, 1e300, -1e300, NaN, `+inf`, `-inf`
- When `phase()` is read after each call
- Then results are `0`, `0.5`, `0`, `0.75`, `0.5`, `0` (the tiny negative rounds to 1.0 and maps to 0), `0`, a value in [0, 1) for the two huge values, and `0` for the three non-finite values; `phase()` is always in [0, 1)

#### Scenario: Largest phase below 1 is kept
- Given `setPhase(1 - 2^-53)` (the largest double below 1)
- When `phase()` is read, then one tick at rate 0
- Then `phase()` is bit-exact `1 - 2^-53`, and the output is a legal value in [-1, 1]

#### Scenario: Value at the new phase and cycle kept
- Given grid D at cycle 1 (300 ticks), each periodic shape, `setPhase(0.9)` then `setPhase(0.3125)`
- When `cycle()` is read and the next two ticks return
- Then `cycle()` is 1, the first tick equals the model at 0.3125 (1e-6 or exact) and the tick after it is at 0.3125 + 1/256

#### Scenario: S&H value follows the cycle, not the phase
- Given S&H seed 0 at cycle 3, offset 0
- When `setPhase(0.9)` then `setPhase(0.1)` are called
- Then `cycle()` is 3 and `value()` is `(float)v(0, 3)` after each

### Requirement: LFO-12 Block-size independence

`process(out, n)` MUST write `n` consecutive tick values and advance exactly as `n` calls to `tick()`. For any sequence of setter, `retrigger`, `reset` and `setPhase` calls at the same absolute ticks, the output MUST NOT depend on how the stream is split into `process` and `tick` calls.
(Previously: chunk scenarios excluded S&H.)

#### Scenario: Chunk sizes
- Given `cr` in {1500, 44100/32, 1024}, each of the six shapes, offset 0.37, pulse width 0.2, seed 77, 5000 ticks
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

For every one of the six shapes, including an unknown enum value, and every input below, the output of `value()`, `tick()` and `process()` MUST be finite and within [-1, 1], and `phase()` MUST stay in [0, 1). An unknown `LfoShape` value (for example `static_cast<LfoShape>(99)` or `-1`) MUST behave exactly as `Sine`, bit-exact.
(Previously: five shapes; the seed had no effect.)

| Input | Values |
|---|---|
| `setRateHz` | NaN, `+inf`, `-inf`, -1, 0, 1e308, `denorm_min`, 1e9 |
| `prepare` | NaN, `+inf`, `-inf`, 0, 0.5, 1, 1e9, 1e9 * 1.001, 1e308, -1 |
| `setPhaseOffset` | NaN, `+inf`, `-inf`, -1e308, 1e308, -3.7, 2.2 |
| `setPulseWidth` | NaN, `+inf`, `-inf`, -1, 0, 1, 1e308 |
| `setPhase` | NaN, `+inf`, `-inf`, -1e308, 1e308, -1e-20 |
| `setShape` | `static_cast<LfoShape>(99)`, `static_cast<LfoShape>(-1)` |
| `setSeed` | 0, 1, `UINT64_MAX`, 0x8000000000000000 (affects S&H only) |

#### Scenario: Input matrix
- Given one `Lfo` per combination of each shape (six shapes plus the unknown values), each single bad input from the table applied in turn, and then all bad inputs together
- When `value()` then 2000 ticks via `tick()` and 2000 via `process()` are produced
- Then every output is finite and in [-1, 1], and `phase()` is in [0, 1) after every call

#### Scenario: Unknown shape acts as sine
- Given `setShape(static_cast<LfoShape>(99))` and a `Sine` `Lfo` with the same other settings and seed
- When 5000 ticks are produced
- Then outputs are bit-exact equal

#### Scenario: Sanitised value equals the neutral value
- Given a NaN `setPhaseOffset`, `+inf` `setPhase`, NaN `setPulseWidth`
- When compared with offset 0, `setPhase(0)` and width 0.5 respectively
- Then the output sequence is bit-exact equal in each pair

## REMOVED Requirements

### Requirement: LFO-10 Reserved (sample-and-hold hash and value mapping)

(Reason: replaced by the specified requirement.)
(Migration: ADDED "LFO-10 Sample-and-hold hash and value mapping", same position.)

### Requirement: LFO-11 Reserved (sample-and-hold behaviour and seed)

(Reason: replaced by the specified requirement.)
(Migration: ADDED "LFO-11 Sample-and-hold behaviour and seed", same position.)

## Non-requirement sections (apply at archive)

| Section of the main spec | Change |
|---|---|
| Scope | Replace with: "**Scope:** six shapes, including sample-and-hold and its seed." |
| Purpose | "six shapes (sine, triangle, saw up, saw down, square with pulse width, sample-and-hold)"; drop "reserved"; output is "a pure function of `(phase, cycle, settings)`" |
| Conventions | Replace the effective-cycle parenthesis with the definition of `k` above; add: S&H is compared exactly, against the sequential SplitMix64 model of LFO-10; drop "reserved" wording; add source citation of LFO-10 ("No third-party code" stays) |
| Reserved / deferred | Delete the section |
| Test files and layout | LFO-1..13 are all covered, including S&H scenarios; the reserved-as-Sine test is replaced; README no longer says "reserved" |
| Out of scope | Delete "Sample-and-hold and the seed (...)"; add automatic seeding and a cycle-counter setter; keep the rest |
