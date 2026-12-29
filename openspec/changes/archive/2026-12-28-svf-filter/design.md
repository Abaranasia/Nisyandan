# Design: SVF Filter Processor (slice 1: F1 + constant coefficients)

## Technical Approach

Header-only `SvfFilter` runs the trapezoidal SVF recursion on `SvfCoeffs` from `svf-design`. Implements SF-1 to SF-10; the specs are normative for values. F1 lands first, as its own commit. Ramping is the follow-up change `svf-filter-ramp`.

## Architecture Decisions

| Decision | Rejected | Rationale |
|---|---|---|
| Header-only, no `.cpp` | Split | Hot loop inlines; `Source/core/CMakeLists.txt` is unchanged |
| `a1..a3` computed once in `setCoeffs` by a private `derive()` | Per sample; in `SvfCoeffs` | One division per change; `derive()` is the ramp seam |
| Validate in `setCoeffs` | In `process` | No per-sample cost; `process` only sees valid values |
| Guard after the state update, once output is computed | Before use | Output comes from unguarded `v1, v2`, so an escape stays visible |
| Per-value flush, as in SF-6 | Flush only when both states are tiny | Simple; its low-cutoff stall is harmless (see State guard) |
| `prepare()` takes no arguments | `(sr, maxBlock, ch)` | SF-1; nothing depends on them, and unused parameters mislead |
| One test file | Two files | Helpers stay local, so F3's duplication does not grow |

## Interfaces / Contracts

```cpp
class SvfFilter {
public:
    static constexpr int kMaxChannels = 2;

    void prepare() noexcept;                          // zero state, coefficients = SvfCoeffs{}
    void reset() noexcept;                            // zero state, keep coefficients
    void setCoeffs(const SvfCoeffs& c) noexcept;      // snap at the next sample, keep state
    void process(float* const* channels, int numChannels, int numSamples) noexcept; // in place

private:
    struct Run { double a1, a2, a3, m0, m1, m2; };
    struct ChannelState { double ic1eq = 0.0, ic2eq = 0.0; };

    static bool isValid(const SvfCoeffs& c) noexcept; // all finite, g > 0, k > 0
    static Run derive(const SvfCoeffs& c) noexcept;
    static double guardState(double x) noexcept;      // |x| in (1e-20, 1e6), else 0; NaN -> 0
    static float toOutput(double y) noexcept;         // NaN -> 0, clamp to +/-FLT_MAX, then cast

    Run run_ = derive(SvfCoeffs{});
    std::array<ChannelState, kMaxChannels> state_{};
};
```

`SvfDesign.h` gains `inline constexpr double kSvfMaxSampleRate = 1.0e9;`. `effectiveSampleRate` adds `&& sampleRate <= kSvfMaxSampleRate`. Comments stating the old rule are updated.

Callers must call `setCoeffs` after `prepare()`, which restores H = 1.

### Recursion

```
derive:      a1 = 1/(1 + g*(g + k))   a2 = g*a1   a3 = g*a2

per frame, per active channel:
  v0 = isfinite(x) ? static_cast<double>(x) : 0.0        // only float -> double point
  v3 = v0 - ic2eq
  v1 = a1*ic1eq + a2*v3
  v2 = ic2eq + a2*ic1eq + a3*v3
  x  = toOutput(m0*v0 + m1*v1 + m2*v2)                   // only double -> float point
  ic1eq = guardState(2*v1 - ic1eq)
  ic2eq = guardState(2*v2 - ic2eq)
```

- `process` first collects the non-null channels among the first two, then loops sample-outer/channel-inner. Null channels keep their state.
- For valid coefficients `a1 < 1`, `a2 <= 1/2` and `a3 < 1`, so `v1, v2` cannot overflow. Only the mix can, with extreme hand-built `m0..m2`; `toOutput` catches it. Casting an out-of-range double is undefined behaviour, hence clamp first.
- `SvfCoeffs{}` gives exactly `v0`, except that `-0.0f` may become `+0.0f`. Bit-exact tests must not feed `-0.0f`.
- Requires IEEE semantics: never build with `/fp:fast` or `-ffast-math`.

### State guard

**It cannot mask instability in tests.**
- With zero input, `ic1^2 + ic2^2` changes by `-4*g*k*v1^2` per sample, so a correct recursion never grows.
- State is the output gain divided by `cos(pi*f/fs)`: up to about 1e3 for `|x| <= 1` at `0.49*fs`, Q 25. The ceiling is three decades higher.
- SF-9 asserts `|y| <= 1e3`, which a growing output crosses before the state reaches 1e6. The SF-3 reference has no guard at all.
- Conversely, input above roughly 1e3 (+60 dBFS) at that corner can legitimately trip the ceiling.

**Low-cutoff stall.** Once `ic1` is flushed and `|ic2| < 1e-20/(2*a2)`, `ic1` stays pinned at 0 and `ic2` decays only by `1 - 2*a3` per sample. The extra time is at most `ln(1/(2*a2))/(2*a3)` samples: about 285 at 1 kHz/48 kHz, but about 1.5e8 at 5 Hz/96 kHz. Values there are below 1e-16 and are normal doubles, so there is no audible or CPU cost. Never assert exact silence at low cutoff.

## Data Flow

```
makeSvfCoeffs -> SvfCoeffs -> setCoeffs -> isValid -> derive -> run_
float in -> sanitise -> double recursion (run_, state_) -> toOutput -> float out
                              ^------ guardState <------'
```

## Extension Points (`svf-filter-ramp`, not implemented here)

- Adds `setTarget(const SvfCoeffs&, int rampSamples)` plus private `current_`, `step_`, `target_`, `remaining_`.
- At the top of each frame, while `remaining_ > 0`: advance `current_`, then `run_ = derive(current_)`. The last step uses `target_`, so it equals `setCoeffs(target_)` exactly.
- `setCoeffs` additionally cancels a ramp. Slice-1 signatures and results do not change, and the class stays trivially copyable.
- The energy argument holds for any `g, k > 0` sequence, so ramps are stable by construction.

## File Changes

| File | Action | Description |
|---|---|---|
| `Source/core/include/nisyandan/SvfFilter.h` | Create | Processor |
| `Source/core/include/nisyandan/SvfDesign.h` | Modify | `kSvfMaxSampleRate`, comments |
| `Source/core/src/SvfDesign.cpp` | Modify | F1 check, comment |
| `tests/test_svf_filter.cpp` | Create | SF-1 to SF-10 |
| `tests/test_svf_design.cpp`, `tests/test_svf_response.cpp` | Modify | F1 scenarios |
| `tests/CMakeLists.txt` | Modify | Add `test_svf_filter.cpp` to `nisyandan_tests` |
| `README.md` | Modify | Core status line |

## Testing Strategy

Unit only, in Debug and Release. Grids and tolerances come from the specs.

**Reference biquad.** Direct form I in double, unguarded, in the test's anonymous namespace. It computes its own `g = tan(pi*fc/fs)`, `k = 1/Q` and literal mix table, with no `svfMix` or `a1..a3`:

```
d0 = 1 + k*g + g^2    d1 = 2*g^2 - 2            d2 = 1 - k*g + g^2
b0 = m0*d0 + m1*g + m2*g^2    b1 = m0*d1 + 2*m2*g^2    b2 = m0*d2 - m1*g + m2*g^2
y[n] = (b0*x[n] + b1*x[n-1] + b2*x[n-2] - d1*y[n-1] - d2*y[n-2]) / d0
```

Float output rounding is about 4e-7 for `|y| <= 6`, well inside 1e-5. Track the worst error per case and assert once.

**Assertions beyond the spec.** By calculation, some spec scenarios also pass with the protection removed:

| Protection | Gap | Stronger assertion |
|---|---|---|
| 1e-20 flush (SF-6) | Unguarded output underflows to `0.0f` near index 800, so "zero from 1000" proves nothing; only the no-subnormal clause does | Zero from index 700 (guarded: at most ~655) |
| 1e6 ceiling (SF-6) | Without it the tail still ends near 1050, before 2048; the burst only proves a ceiling exists, not its value | Alternating burst, `0.0f` from index 900 of the zeros (guarded: at most ~780). To pin the value: at `g = 1`, `k = 0.02` an impulse x leaves both states at about 0.99 x, so x = 1.5e6 and 1e8 (state in (1e6, 1e9), cleared) versus 5e5 and 1e6 (state below 1e6, kept); the test proves the side with an unguarded double model first |
| 1e-20 floor (SF-6) | The same impulse with x = 1e-19 (kept) and 1e-21 (flushed) | Pins the value in both directions, checked by the same unguarded model |
| Output clamp (SF-5) | The huge-input scenario does not observe the clamp: the state guard keeps the output at `|x| * gain <= |x|`, so removing the clamp leaves it green (proved by mutation) | `SvfCoeffs{1, 2, 4, 0, 0}` with `FLT_MAX` in gives exactly `FLT_MAX`; the NaN branch (inf - inf from a finite `1e300`/`-1e300` mix) gives exactly `0.0f` |
| Ceiling boundary (SF-6) | `<` versus `<=` at exactly 1e6 is invisible with the generic pins | `g = 1`, `k = 2` (`a1 = a2 = a3 = 0.25` exactly): an impulse of 2e6 leaves the states at exactly 1e6 (cleared), the float just below 2e6 leaves 1e6 - 0.0625 (kept) |
| F1 bound (REQ-7) | Finiteness already holds for most rates above 1e9; only `DBL_MAX` with `fc = +inf` fails | RED must come from equality with the 48 kHz result at `fc` = 30000 |

Flush settings: 1 kHz, 48 kHz, `res` 0 decays 0.131 nepers per sample; 1e-20 needs 46 plus about 2 for the double pole, so about 370 samples, plus at most 285 of stall (at most about 655 in total; the tests assert zero from index 700).

## Threat Matrix

N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout

No migration required. Nothing calls the filter yet.

## Line Forecast

| Part | Expected | Tests +35% |
|---|---|---|
| Code (`SvfFilter.h` ~110, F1 ~8) | ~118 | ~118 |
| Tests (filter ~330, F1 ~30) | ~360 | ~486 |
| CMake, README | ~5 | ~5 |
| **Total** | **~483** | **~609** |

**Delivered and budget statement (identical in proposal, design, tasks and verify-report).** Counting basis: net changed lines (added minus removed) per commit, as recorded during apply and cleanup; not recomputed from git at archive time (see `archive-report.md`). Delivered A+B+C ~706 lines (B ~57, C ~645, rounded recorded figures; C's recorded parts code 102 + tests 543 + CMake/README ~6 sum to 651, so the parts are only good to about 6 lines; tests overshot the ~330 forecast by +65% because of the value-pinning tests). Cleanup commit D after verify: +334/-192 gross, net +142 (code 10, tests net +55, docs 77 = the verify report). With D, the single PR totals about 848 net lines, so it EXCEEDS the 800-line budget by about 6%. This is recorded as a budget exception. It also exceeds the generic 400-line guideline. **Superseded by the git-measured figures in archive-report.md (Size and budget exception).** SDD documents go in a separate docs-only commit.

## Open Questions

None blocking. The spec could adopt the stronger assertions above; they do not contradict it.
