# Design: LFO Sample-and-Hold and Seed

## Technical Approach

`Lfo::value()` gains one `switch` case that hashes `(seed_, effective cycle)`. There are no new members or public functions, and `tick()`, `advance()` and all setters keep their code. Other shapes stay bit-identical because their phase `p` is computed as before.

## Architecture Decisions

| Decision | Rejected | Rationale |
|---|---|---|
| Pure function of `(seed, k)` | Stateful generator drawing at each wrap | `value()` stays const; output does not depend on call history or block size |
| Derive `k` in the branch that wraps `p` | Separate floor or comparison | Phase and index cannot disagree, even when `phase + offset` rounds to 1.0 |
| Private static `randomAt`; tests see floats only | Public hash | No API change |
| Keep the full mix, including the last `z ^ (z >> 31)` | Drop it | Matches the published function and the spec. It cannot change bits 40-63, so it has no effect on the output (see Mutants) |
| Caller supplies distinct seeds | Seed derived per instance | An address or counter would break reproducibility |

## Interfaces / Contracts

```cpp
double p = phase_ + offset_;
std::uint64_t k = cycle_; // effective cycle
if (p >= 1.0) { p -= 1.0; ++k; }
// ...
case LfoShape::SampleAndHold: return randomAt(seed_, k);

// SplitMix64 (Steele, Lea, Flood 2014) output k, computed directly from the index; modulo 2^64.
static float randomAt(std::uint64_t seed, std::uint64_t k) noexcept
{
    std::uint64_t z = seed + (k + 1) * 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return static_cast<float>(static_cast<double>(z >> 40) / 8388608.0 - 1.0); // 24 bits: exact, below +1
}
```

### Cycle index

`c` is the stored cycle before the call, `o` the wrapped offset.

| Event | Next index `k` |
|---|---|
| Any state | `c`, or `c + 1` if `phase + o >= 1` |
| `reset()`, `prepare()` | 0 |
| `retrigger()` | `c + 1` for every offset (phase is 0 and `o < 1`) |
| `setPhase`, `setPhaseOffset` | Re-evaluated; can step back from `c + 1` to `c` |
| `setSeed`, `setShape`, `setRateHz` | Unchanged |

- While ticking, `k` never decreases or skips, because each tick advances at most 0.25 cycle.
- With an offset, the first hold after `reset()` or `retrigger()` lasts `1 - o` cycle.
- `retrigger()` **repeats** the last value if the offset had already moved the output to `c + 1`.
- `retrigger()` **skips** `c` if the last tick completed a cycle and `c` was not yet output.

### Header documentation

Remove every "reserved" remark, keep the repeat/skip note in the present tense, and document `setSeed`:

```cpp
// Sample-and-hold seed; any value is valid, including 0. Applies to the next value, even mid-hold; keeps phase and
// cycle; kept by reset and prepare. Equal seeds give equal sequences and the default is 0, so give each LFO its own.
// Seeds that differ by m * 0x9E3779B97F4A7C15 (modulo 2^64) give the same sequence shifted by m cycles: never derive
// seeds by adding that constant. Distinct seeds less than 2^32 apart (such as 1 and 2) share no hash within 2^30 cycles.
```

Basis for the last sentence: the constant is `floor(2^64 / phi)`, so `m` multiples of it stay at least `0.382 * 2^64 / m - m` from 0 modulo 2^64. For `m <= 2^30` that is about 5.5e9, above 2^32. Output floats can still coincide by chance.

## File Changes

| File | Action | Description |
|---|---|---|
| `Source/core/include/nisyandan/Lfo.h` | Modify | Index, hash, comments |
| `tests/test_lfo.cpp` | Modify | New S&H cases; replace the reserved-as-Sine case; update header comment |
| `README.md` | Modify | S&H status; distinct seeds |

## Testing Strategy

### Verifying the hash vectors

At design time only seed 0, output 0 had been matched to a published value; the other 14 hashes came from one Python script, and a model written from the same formula is not independent evidence. Update 2026-12-30: all 15 hashes and 9 values were later matched against Vigna's reference C (see Open Questions).

1. **External oracle, once, before the tests are written.** Java's `java.util.SplittableRandom(seed).nextLong()` should implement this generator; confirm with the published value first. Print five outputs for each of the three seeds and compare all 64 bits with the spec table. Used as a black box; nothing is copied or added to the build.
2. **Literals.** The table goes into the test as constants, with the oracle and its version in a comment.
3. **Test model.** A sequential generator (`state += gamma`, then mix) must reproduce the literals before any `Lfo` comparison.
4. **`Lfo`.** Compared bit-exactly with literal floats, then with the model.

If no oracle is available, the comment must say which values are published and which are script-computed. Never regenerate literals from `Lfo` or the model.

### Cases (core unit, Debug and Release)

| Test | First run |
|---|---|
| Literals through `retrigger()` and through wraps on grid D; default seed 0 | RED |
| Hold for a whole cycle; offset 0.25 steps at ticks 192, 448, 704 | RED |
| Offset sum rounding to 1.0 gives `cycle + 1` | RED |
| `retrigger()`: next value, repeat with offset, skip after a completed cycle | RED |
| `setSeed` mid-hold; seed kept by `reset()` and `prepare()`; shape switch | RED |
| Seeds `UINT64_MAX` and `1 << 63`, `k` 0..1000 | RED |
| Seed `s + gamma` equals seed `s` one cycle later | RED (compare with the model) |
| `value()` equals next `tick()`; chunks 1/7/64/512; robustness matrix; range; distribution | May pass on Sine: anchor to the model or prove with a mutant |

Keep `kShapes` unchanged, since its model depends on phase only; S&H gets its own cases.

### Mutants

- **Must fail:** each multiplier and the increment; shifts 30 and 27; `>> 41`; `k` for `k + 1`; `cycle_` for `k`; `>` for `>=` in `value()`; ignored seed; `retrigger()` without the increment.
- **Equivalent through `Lfo`:** changing 31 to 30 or 32, or removing that step. Only the model's 64-bit check covers it.

## Threat Matrix

N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout

No migration required; nothing uses `Lfo` yet. One PR.

Estimate, additions plus deletions: header 45, tests 220, README 8, about 275 in total. With the previous change's 65% test overshoot, about 420, within the 800 budget. SDD documents are excluded.

## Open Questions

- [x] Is a JDK available for step 1? Not blocking. Resolved: no JDK, so `java.util.SplittableRandom` was not checked. On 2026-12-30 all 15 hashes and all 9 values matched Sebastiano Vigna's public-domain reference C (https://prng.di.unimi.it/splitmix.c, unmodified).
