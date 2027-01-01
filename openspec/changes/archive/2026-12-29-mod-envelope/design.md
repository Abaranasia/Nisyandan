# Design: Control-Rate ADSR Envelope Core

## Technical Approach

A header-only `Adsr` holds one `double` level and a stage. Each tick applies the exact one-step solution of the proposal's segment equation, then clamps onto the goal. Setters sanitise and precompute one coefficient per segment, so ticks need no validity checks or `exp`. Conventions follow `Lfo.h`.

## Segment Maths

`dy/dt = (T - y) / tau`, with constant `T` and tick period `1/fs`, has the exact step

    y[n+1] = y[n] + (T - y[n]) * k,    k = 1 - exp(-1 / (tau * fs))

`T` is the goal plus or minus `e`, in the direction of travel. For a move of size `d`, set the remaining distance to `e`: `(d + e) * exp(-t / tau) = e`, so `t = tau * ln((d + e) / e)`. With `d = 1` this gives the proposal's `tau`. With `N = seconds * fs` and `L = ln((1 + e) / e)`:

    k = -expm1(-L / N)
    arrival tick = ceil(N * ln((d + e) / e) / L)

| Segment | Goal | T | e | L |
|---|---|---|---|---|
| Attack | 1 | 1.5 | 0.5 | ln 3 = 1.0986122886681098 |
| Decay, sustain glide | S | S - e falling, S + e rising | 0.001 | ln 1001 = 6.908754779315221 |
| Release | 0 | -0.001 | 0.001 | ln 1001 |

The derivation above is self-contained. References to check it against (cited from memory, not opened for this design):
- J. O. Smith, *Mathematics of the DFT*, "Audio Decay Time (T60)": `t60 = ln(1000) * tau`, the limit of the release formula.
- N. Redmon, EarLevel Engineering, "Envelope generators" (2013): the overshoot-target idea. Reference only; copy no code.

## Architecture Decisions

| Decision | Rejected | Rationale |
|---|---|---|
| Recursive step, `double` state | Closed form from an elapsed-tick counter | No `exp` per tick; edits and retriggers need no re-anchoring |
| `k` from `expm1` | `1 - exp(x)` | Avoids cancellation when `k` is tiny, at no extra cost |
| `N <= 1` gives `k = 1` | Formula only | Avoids dividing by 0; rounding cannot add a second tick |
| Arrival by comparison, then assign the goal | Epsilon snap | `T` lies past the goal, so the comparison always fires; no jump |
| `Sustain` is a stored stage sharing the glide code with `Decay`; `Decay` becomes `Sustain` when an advance ends with `y == s`, including when `y` already equals `s` | `Sustain` derived from `level == S` | ENV-6: a sustain edit while sustaining glides with the stage still `Sustain`; the derived form would report `Decay` |
| Constants `L` hard-coded | `std::log` at start-up | `std::log` is not `constexpr`; the test model recomputes it |

## Interfaces / Contracts

```cpp
enum class AdsrStage : int { Idle, Attack, Decay, Sustain, Release }; // inspection only, not persisted

class Adsr { // every member noexcept
public:
    void prepare(double controlRate); // outside [1, 1e9] or NaN: 1500; recompute k; reset()
    void reset();                     // Idle at 0; keeps settings
    void setAttackSeconds(double);    // also Decay, Release: clamp to [0, 60], NaN is 0
    void setSustain(double);          // clamp to [0, 1], NaN is 0
    void gateOn();                    // Attack from the current level
    void gateOff();                   // Release unless Idle
    float value() const;              // what the next tick() returns
    float tick();                     // return, then advance
    void process(float* out, int n);  // n ticks; null or n <= 0: no-op
    double level() const;
    AdsrStage stage() const;
};
```

`advance()`:

```cpp
switch (stage_) {
case Attack:  y += (1.5 - y) * kA; if (y >= 1) { y = 1; stage_ = Decay; } break;
case Decay:
case Sustain: if (y > s)      { y += (s - e - y) * kD; if (y <= s) y = s; }
              else if (y < s) { y += (s + e - y) * kD; if (y >= s) y = s; }
              if (y == s) stage_ = Sustain; // no-op when already Sustain; Sustain never returns to Decay
              break;
case Release: y += (-e - y) * kR; if (y <= 0) { y = 0; stage_ = Idle; } break;
default: break; // Idle
}
```

Timing consequences to document:
- After `gateOn()`, the next tick still returns the old level; the peak appears `ceil(N)` ticks later.
- With A = D = 0 the outputs are `0, 1, S`: the peak always lasts at least one tick.
- With S = 1, the peak is reported as `Decay` for one tick, then `Sustain`.
- Time left over in an arrival tick is dropped, so each segment can end up to one tick late.

## Precision

Worst practical case: 60 s at 1500 Hz, `N = 90000`.

| | Attack | Decay/release |
|---|---|---|
| `k` | 1.22e-5 | 7.68e-5 |
| Smallest step (`e * k`) | 6.1e-6 | 7.7e-8 |

- **Float state fails.** Float spacing in [0.5, 1) is 6e-8, so the last decay steps round to one unit (about 22% error). They stall completely once the step is below 3e-8, near `fs` = 3900 Hz.
- **Double is sufficient.** Accumulated rounding is roughly `N * 2^-53`, about 1e-11 in level, or under 1e-3 tick in arrival time. Only when the ideal arrival is (nearly) an integer can it move by one tick.
- **No stall at any accepted rate.** At 1e9 Hz and 60 s the smallest step is 1.15e-13, against a double spacing of 1.1e-16 just below 1.
- **No denormal tail.** Release crosses zero at a finite slope, so no FTZ/DAZ guard is needed.
- `value()` may round to `1.0f` slightly before arrival; exactness is defined on `level()`.

## Data Flow

    setters -> sanitise -> settings, k
    gates -> stage -> tick: float(level) -> out, then advance -> level, stage

## File Changes

| File | Action | Description |
|---|---|---|
| `Source/core/include/nisyandan/Adsr.h` | Create | Enum, class, contract comment (IEEE maths, lost gates, timing) |
| `tests/test_adsr.cpp` | Create | `[adsr][ENV-n]` tests |
| `tests/CMakeLists.txt` | Modify | Register before `test_identity.cpp` |
| `README.md` | Modify | Status sentence, core row |

## Testing Strategy

Unit tests, Debug and Release. The model never uses `tau` or `k`: `y(n) = T + (y0 - T) * pow(e / (1 + e), n / N)`.

RED starts from an uncommitted stub returning `2.0f`. A test that passes against the stub must be proven with a mutant.

| Theme | Test |
|---|---|
| API | `noexcept`, trivially copyable, defaults |
| Segments | `level()` within 1e-9 of the model (spec: 1e-6). Exact arrival tick unless the ideal arrival is within 1e-3 of an integer `m`; then `m` or `m + 1`, with the model restarted at the actual transition (ENV-3) |
| Long times | 60 s attack, decay, release at 1500 Hz (90000 ticks each), same bounds |
| No stall | 1e9 Hz, D = 60 s, S = 1 - 1e-12: arrives in 9 ticks, plus or minus 1 |
| Exact arrival | `level()` is exactly 1, S, 0; S = 0 and S = 1; zero times give `0, 1, S` |
| Gates | On/off in every stage; on+off and off+on between ticks |
| Live edits | Level bits unchanged by each setter; next step matches the model; sustain up and down with the stage `Sustain` on every tick; S set to the current level during decay becomes `Sustain` on the next advance |
| Lifecycle | `reset`, `prepare`, copies, `value()` equals next `tick()` |
| Splitting | Chunks 1/7/64/512 bit-exact, with gate and edit events; one run checked against the model |
| Robustness | NaN, infinities, negatives, huge, denormal: finite, in [0, 1], equal to the documented replacement |

Mutants: float state; each `e` and `L`; swapped coefficients; missing clamp; missing `N <= 1` branch; advance before return; `gateOn` resetting the level; rising glide removed; sustain edit returning the stage to `Decay`; `Sustain` transition only inside the clamp branches; each sanitising limit. `1 - exp` for `expm1` is expected to survive.

## Threat Matrix

N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout

No migration required.

## Size Forecast

Header about 130 lines, tests about 400, other 5: **about 535**. The LFO tests overshot their forecast, so plan for up to 750 of the 800 budget. Keep tests table-driven.

## Open Questions

- [ ] Curve constants are not user-confirmed; tune by ear before parameters ship (not blocking).
