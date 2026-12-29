# Spec (DRAFT, carried over): mod-lfo sample-and-hold and seed

Status: DRAFT seed for the future change `mod-lfo-sample-hold` (not yet proposed). Text below was split out of the `mod-lfo-core` change spec (now archived at `openspec/changes/archive/2026-12-29-mod-lfo-core/specs/mod-lfo/spec.md` and merged into `openspec/specs/mod-lfo/spec.md`) and lightly reworded when the maintainer deferred S&H and the seed. It has not been re-verified against any code, and open questions are listed in `README.md`. In `mod-lfo-core`, `LfoShape::SampleAndHold` (5) evaluates as Sine and `setSeed` stores a value with no effect.

Context carried from the core spec (definitions these requirements rely on):

- "Effective cycle" `k` is `cycle + 1` (modulo 2^64) if `phase + offset'` was `>= 1`, else `cycle`. With offset 0, `k = cycle`.
- Independent model: for S&H, test code uses the sequential SplitMix64 generator of LFO-10, which advances a state by `0x9E3779B97F4A7C15` and mixes.
- Tolerance: S&H is compared exactly.
- Source: Steele, Lea, Flood, "Fast Splittable Pseudorandom Number Generators" (2014), for the SplitMix64 mixing function.
- Shape name in tests: `SampleAndHold`.

## Requirements

### Requirement: LFO-10 Sample-and-hold hash and value mapping

`SampleAndHold` MUST output a value that is a pure function of `(seed, k)` where `k` is the effective cycle. With `M(z)` the SplitMix64 mix:

```
M(z): z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9
      z = (z ^ (z >> 27)) * 0x94D049BB133111EB
      return z ^ (z >> 31)                        (all modulo 2^64)
hash(seed, k) = M( seed + (k + 1) * 0x9E3779B97F4A7C15 )   (modulo 2^64)
v(seed, k)    = (double)(hash >> 40) * 2^-23 - 1           (exactly representable as float, in [-1, 1 - 2^-23])
output        = (float) v(seed, k)                          (exact; never reaches +1.0f)
```

`hash(seed, c)` equals output `c` (0-based) of the sequential SplitMix64 generator started from `seed`. Any `uint64_t` seed MUST be valid, including 0. The first value after `reset()` or `prepare()` (offset 0) uses `k` = 0; the first value after `retrigger()` from cycle `c` uses `k` = `c + 1` (offset 0).

Known-answer vectors (the model in test code MUST reproduce these 64-bit hashes before being trusted; seed 0 output 0 is the published SplitMix64 reference value):

| `k` | seed 0 | seed 1 | seed 0x123456789ABCDEF0 |
|---|---|---|---|
| 0 | 0xe220a8397b1dcdaf | 0x910a2dec89025cc1 | 0x161922c645ce50e8 |
| 1 | 0x6e789e6aa1b965f4 | 0xbeeb8da1658eec67 | 0xad760cafa1697b60 |
| 2 | 0x06c45d188009454f | 0xf893a2eefb32555e | 0x3501ff44902ca50d |
| 3 | 0xf88bb8a8724c81ec | 0x71c18690ee42c90b | 0x417cb9a826d831df |
| 4 | 0x1b39896a51a8749b | 0x71bb54d8d101b5b9 | 0x99af6f9b0c4476b6 |

Expected doubles `v` for `k` = 0, 1, 2:

| seed | k = 0 | k = 1 | k = 2 |
|---|---|---|---|
| 0 | 0.7666215896606445 | -0.13694405555725098 | -0.9471324682235718 |
| 1 | 0.13312304019927979 | 0.49156343936920166 | 0.9420053958892822 |
| 0x123456789ABCDEF0 | -0.8273580074310303 | 0.3551650047302246 | -0.5858765840530396 |

#### Scenario: Model matches published hashes
- Given the test-side sequential SplitMix64 model for the three seeds
- When outputs 0..4 are generated and the counter form `hash(seed, k)` is computed
- Then both equal the 64-bit constants in the vector table, and the counter form equals the sequential form for `k` in 0..1000

#### Scenario: Lfo outputs equal the vectors
- Given S&H, offset 0, each seed set with `setSeed`, `reset()`
- When `value()` is read at `k` = 0 and after `retrigger()` for `k` = 1..4
- Then each equals `(float)v(seed, k)` bit-exactly, and for `k` = 0..2 it equals `static_cast<float>` of the literal doubles in the second table

#### Scenario: Vectors through the wrap
- Given S&H seed 0, grid D, 5 * 256 ticks
- When values are read at ticks 0, 256, 512, 768, 1024
- Then they equal `(float)v(0, k)` for `k` = 0..4, bit-exactly

#### Scenario: Range
- Given any seed and 1e6 cycles via the model and via `Lfo` on grid C
- When values are collected
- Then every value is finite and in [-1, 1]

#### Scenario: Seed 0 is valid and default
- Given a fresh `Lfo` set to `SampleAndHold`
- When `value()` is read
- Then it equals `(float)v(0, 0)` = `static_cast<float>(0.7666215896606445)`

### Requirement: LFO-11 Sample-and-hold behaviour

S&H MUST hold one value for the entire effective cycle and MUST change only when the effective cycle changes. `setSeed(s)` MUST apply to the next evaluated value, keep phase and cycle, and MUST NOT otherwise perturb the state. Equal seeds MUST give equal sequences; different seeds MUST give different sequences.

#### Scenario: Constant within a cycle
- Given S&H seed 0, grid D, offset 0, 20 cycles
- When ticks are produced
- Then all 256 values of cycle `c` are bit-exact equal, and the value changes at tick `256 * c` for every `c >= 1` (consecutive cycle values are different for seed 0, `k` = 0..19 checked against the model)

#### Scenario: Deterministic per seed
- Given two `Lfo` with seed 42 and identical other settings, one produced via ticks and one via `process` in chunks
- When 10000 ticks are produced
- Then the outputs are bit-exact equal; and a third run after `reset()` repeats them

#### Scenario: Different seeds differ
- Given seeds 0 and 1
- When values for `k` = 0..4 are compared (vectors) and for `k` = 0..63 (model)
- Then `k` = 0..4 differ pairwise between all three seeds of LFO-10, and at least 62 of 64 values differ between seeds 0 and 1

#### Scenario: Seed change keeps position
- Given S&H seed 0 at cycle 5 and stored phase 0.7 (grid D, 5 * 256 + 179 ticks)
- When `setSeed(1)` is called
- Then `phase()` and `cycle()` are bit-exact unchanged and `value()` equals `(float)v(1, 5)`; the next tick returns the same value

#### Scenario: Seed change mid-hold
- Given S&H seed 0 in the middle of a cycle
- When `setSeed(1)` is called and ticks continue to the wrap
- Then the held value is the new-seed value for that cycle on every following tick of that cycle, and at the wrap it equals the new-seed value for the next cycle

#### Scenario: Distribution
- Given seeds 0, 1 and 0x123456789ABCDEF0, grid C (4 ticks per cycle), one sample per cycle at tick `4c` for `c` < 100000
- When the sample mean and standard deviation are computed
- Then `|mean| <= 0.01`, standard deviation is in [0.55, 0.60] (uniform on [-1, 1] has 0.577), and all samples are in [-1, 1]

#### Scenario: Shape switch
- Given S&H at cycle 4 mid-cycle, then `setShape(Sine)` and back to `SampleAndHold`
- When values are read
- Then phase and cycle are unchanged by both calls, and the S&H value returns to the same value as before the switch (a pure function of seed and effective cycle)

## S&H parts of other core requirements (carried over verbatim)

### From LFO-2 (defaults and lifecycle)

- `reset()` MUST set phase 0 and cycle 0 and keep all settings; the S&H sequence replays from `k = 0`.
- `retrigger()` MUST set phase 0 and advance the cycle by one (modulo 2^64, a well-defined unsigned wrap), keep all settings, and NOT replay the previous S&H value. The next tick after `retrigger()` returns the phase-0 value at cycle `c + 1`, where `c` was `cycle()` before the call.
- The first tick after `reset()`, `prepare()`, `retrigger()` or `setPhase(p)` MUST return the shape evaluated at that state (return-then-advance, LFO-5): with offset 0, the phase-0 value of the table in LFO-6, LFO-7 and LFO-10 for the first three calls, and the value at wrapped `p` for `setPhase`.

#### Scenario: Reset replays
- Given an S&H `Lfo` (seed 7) run 5000 ticks at `cr` 1500, rate 50 Hz, then `reset()`
- When 5000 ticks are produced
- Then they equal, bit-exactly, the first 5000 ticks of a fresh `Lfo` with the same settings

#### Scenario: Retrigger moves to the next S&H value
- Given S&H seed 0, `reset()`, offset 0
- When `value()` is read, then `retrigger()` is called twice reading `value()` after each
- Then the three values equal the model values for `k` = 0, 1, 2 (LFO-10 vectors), and the cycle sequence is 0, 1, 2
- And with seed 0, the three values are pairwise different

#### Scenario: Retrigger with offset repeats once (documented)
- Given S&H, offset 0.5, a state whose stored phase is 0.6 (effective cycle `c + 1`), then `retrigger()` (cycle becomes `c + 1`, phase 0, effective cycle `c + 1`)
- When `value()` is read before and after `retrigger()`
- Then the two values are equal, and the next cycle change happens at stored phase 0.5

Note: the core header also documents that `retrigger()` right after a tick that completed a cycle skips an index that was never heard.

### From LFO-5 (tick order and rate changes)

`setSeed` MUST take effect at the next evaluated value (the next `value()` or `tick()`), without moving the phase (listed with `setShape`, `setPulseWidth`, `setPhaseOffset`).

### From LFO-8 (phase offset at evaluation)

"The S&H value uses the effective cycle, so its steps shift with the offset."

#### Scenario: Offset steps S&H
- Given S&H seed 0, grid D, offset 0.25, 768 ticks
- When values are compared with the model
- Then the value is hash of `k` = 0 for ticks 0..191, of `k` = 1 for ticks 192..447, of `k` = 2 for ticks 448..703 and of `k` = 3 afterwards (the effective cycle increments when `phase + 0.25 >= 1`, at tick 192 and every 256 after)

#### Scenario: Offset sum rounding to 1 (S&H side)
- Given stored phase `1 - 2^-53` (via `setPhase`) and offset `2^-53 * 0.75` or any offset that rounds `phase + offset` to exactly 1.0
- When `value()` is read
- Then the effective phase is in [0, 1) (value is a legal output in [-1, 1]) and the effective cycle is `cycle + 1`

### From LFO-9 (setPhase)

#### Scenario: Cycle kept
- Given S&H seed 0 at cycle 3 and `setPhase(0.9)` then `setPhase(0.1)`
- When `cycle()` and `value()` are read
- Then `cycle()` is 3 and `value()` is the model value for `k` = 3 (offset 0)

### From LFO-12 (block-size independence)

The "Chunk sizes" scenario also covered `SampleAndHold` (seed 77) in its shape loop: "`cr` in {1500, 44100/32, 1024}, every shape, offset 0.37, pulse width 0.2, seed 77, 5000 ticks".

### From LFO-13 (robustness)

The input matrix included `SampleAndHold` as a shape, and unknown-shape comparisons used "the same other settings and seed".

#### Scenario: Seed extremes
- Given seeds `UINT64_MAX` and 0x8000000000000000
- When S&H values for `k` = 0..1000 are produced
- Then they equal the model values (including modulo 2^64 wrap of `seed + (k + 1) * 0x9E3779B97F4A7C15`) and lie in [-1, 1]
