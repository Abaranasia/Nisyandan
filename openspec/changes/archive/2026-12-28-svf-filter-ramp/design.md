# Design: SVF Filter Coefficient Ramping

## Technical Approach

`SvfFilter` stores a ramp as `(start, target, length, position)`. While it is active, each frame evaluates the interpolated `SvfCoeffs` in closed form and passes it to the existing `derive()`. When settled, `process` runs the slice-1 loop on an unchanged `run_`. Header-only; no signature changes.

Implements SF-1, SF-2, SF-8 and SF-10 to SF-14 of the delta spec, which is normative for values. One SF-14 scenario could not pass as first written (T0 = 4800); it was corrected to T0 = 4809 for every case before tasks, see Open Questions.

## Architecture Decisions

| Decision | Rejected | Rationale |
|---|---|---|
| Closed form, evaluated from the integer `pos_` | `current_ += step_` accumulator (slice-1 handoff) | No drift, and the value depends only on `(start, target, length, pos)`, never on call history |
| `a + t*(b - a)` | `a*(1-t) + b*t` (proposal) | Unchanged fields stay exact without a branch (`b - a` is 0), and it is monotone in `t`. `g, k > 0` cannot overflow `b - a` |
| Landing returns `target_` by branch | Evaluating at `t = 1` | `a + (b - a)` may differ from `b`, and `N * (1.0/N)` may differ from 1 (N = 49) |
| `t = pos * invLength_` | `pos / length` per frame | Leaves one division per frame (in `derive`) |
| No `current_` member; retarget calls `rampValue()` | Storing it every frame | Same bits, less state |
| Two loops sharing one `tick()` | Ramp check in every frame | The settled loop has no added work, and both paths use the same arithmetic |
| `reset()` mid-ramp jumps to the target | Continuing or restarting the ramp | Deterministic restart; when settled it equals slice 1 |
| Invalid target replaced first, then ramped to | Snapping | Avoids a click; a repeated invalid target is then a no-op |

## Interfaces / Contracts

```cpp
public:
    // Ramps linearly from the current coefficients, landing exactly on c after rampSamples frames.
    // rampSamples <= 0 snaps. Repeating the current target is a no-op. Invalid c acts as SvfCoeffs{}.
    void setTarget(const SvfCoeffs& c, int rampSamples) noexcept;

private:                      // replaces nothing; run_ and state_ stay
    SvfCoeffs start_{}, target_{};
    double invLength_ = 0.0;
    int length_ = 0, pos_ = 0; // ramp active while pos_ < length_; pos_ = frames already run
```

This adds 96 bytes on x64 (80 to 176). The class stays trivially copyable, `noexcept` and allocation-free.

**Invariant:** when `pos_ == length_`, `run_ == derive(target_)`.

### Function sketches

```cpp
void prepare() noexcept { state_ = {}; snap(SvfCoeffs{}); }
void reset() noexcept { state_ = {}; snap(target_); }   // settled: re-derives the same run_
void setCoeffs(const SvfCoeffs& c) noexcept { snap(sanitised(c)); }

void setTarget(const SvfCoeffs& c, int rampSamples) noexcept
{
    const SvfCoeffs next = sanitised(c);                // 1. sanitise
    if (rampSamples <= 0) { snap(next); return; }       // 2. snap, even to the same target
    if (same(next, target_)) return;                    // 3. no-op, keeps the original end
    start_ = rampValue();                               // 4. snapshot BEFORE overwriting the ramp
    target_ = next;
    length_ = rampSamples;
    invLength_ = 1.0 / rampSamples;
    pos_ = 0;
}

void snap(const SvfCoeffs& c) noexcept { target_ = c; length_ = pos_ = 0; run_ = derive(c); }

SvfCoeffs rampValue() const noexcept
{
    if (pos_ >= length_) return target_;                // settled or landing: exact
    const double t = pos_ * invLength_;
    const auto at = [t](double a, double b) { return a + t * (b - a); };
    return {at(start_.g, target_.g), at(start_.k, target_.k), at(start_.m0, target_.m0),
            at(start_.m1, target_.m1), at(start_.m2, target_.m2)};
}

// process(), after the unchanged early returns and channel collection
int i = 0;
for (; i < numSamples && pos_ < length_; ++i) {
    ++pos_;                                             // frame i of N uses t = (i+1)/N
    run_ = derive(rampValue());
    for (int a = 0; a < active; ++a) buf[a][i] = tick(*st[a], run_, buf[a][i]);
}
for (; i < numSamples; ++i)
    for (int a = 0; a < active; ++a) buf[a][i] = tick(*st[a], run_, buf[a][i]);
```

- `tick(ChannelState&, const Run&, float)` is the slice-1 frame body, moved verbatim (same expressions, order and guards).
- `sanitised(c)` is `isValid(c) ? c : SvfCoeffs{}`. `same` compares the five fields with `==`; both sides are already sanitised, so NaN never reaches it.
- **Retarget:** `start_` is the value used by the last processed frame, so the next frame moves by `1/N`. Two `setTarget` calls with no frame between them keep the original start.
- **Null channels:** the ramp belongs to the filter, so it advances once per frame even if one or all channel pointers are null. Calls that return early (`numSamples <= 0`, `numChannels <= 0`, null array) never advance it.
- **Block independence:** all ramp state advances once per frame and nothing depends on call boundaries.
- **Invalid target:** every step is a valid SVF. After landing, the output is pass-through whatever the state, because `m1 = m2 = 0`.
- **Mix overflow:** hand-built mixes of opposite sign above about 9e307 overflow `b - a`. The mix never feeds the state and `toOutput` keeps the output finite, so this is accepted.

### Cost

While ramping, per frame (not per channel): one division plus about 25 add/multiply operations. Settled: one comparison per call. These are operation counts, not measurements.

## Stability

For any `g, k > 0`, one sample changes `E = ic1^2 + ic2^2` by exactly `4*g*v1*(v0 - k*v1)`:

- **Zero input:** the change is `-4*g*k*v1^2`, never positive, for any coefficient sequence.
- **Constant input:** the equilibrium `(0, v0)` is the same for every `g, k`, so the distance to it never grows. A unit step from zero state keeps `|state| <= 2` through any ramp.
- **Driven:** the change is at most `g*v0^2/k`. With the `svf-design` limits (`g <= 31.8`, `k >= 0.02`) and `|x| <= 1`, that is about 1591 per sample. After `n` samples from zero state, `|state| <= sqrt(1591*n)`: about 1.0e4 for `n` = 65536, so the 1e6 ceiling **provably cannot act** in a test of that length and cannot mask a fault.
- **Limit of the proof:** this bound grows with `n`; it is not a uniform bound for endless adversarial modulation. Reaching 1e6 would need at least 6e8 worst-case samples.

**Near `0.49*fs`** the ramp is stable but not smooth in pitch, because `g` is steep there. For 1 kHz to `0.49*fs` at 48 kHz with N = 16, the first frame already sits at about 17 kHz. Downwards, the last frame drops from about 17 kHz to 1 kHz, which is close to a snap. Callers must smooth cutoff in octaves so that consecutive targets are close. The header comment states this.

## Data Flow

```
setTarget -> sanitised -> start_/target_/length_/pos_
                              | per frame while pos_ < length_
                          rampValue -> derive -> run_ -> tick (each channel)
setCoeffs -> sanitised -> snap --------------> run_
```

## File Changes

| File | Action | Description |
|---|---|---|
| `Source/core/include/nisyandan/SvfFilter.h` | Modify | `setTarget`, ramp state, `tick`, class comment |
| `tests/test_svf_filter.cpp` | Modify | Ramp sections and helpers; existing cases untouched |
| `README.md` | Modify | Lines 11-13: ramping is in |

## Testing Strategy

Unit tests only, Debug and Release.

**Helpers**
- **Gain probe:** `g = 1, k = 2, m1 = m2 = 0`, constant input 1.0, so the output *is* `m0`. Ramp values become exact literals.
- **Ramp model:** double, unguarded, driven by a list of `{sample, coeffs, N}` events. It uses `a*(1-t) + b*t` with `t = (i+1)/N`, `v1 = (ic1 + g*(v0 - ic2))/(1 + g*(g+k))` and `v2 = ic2 + g*v1`: a different form from production. It also reports the peak state.
- **Slice-1 oracle:** the current guarded recursion copied into the test, compared with `memcmp`.

**RED-first order.** Start with a stub `setTarget` that calls `setCoeffs`, so tests fail on behaviour instead of on compilation. Tests marked G already pass on the stub; prove each one with the listed mutant.

| # | Spec | Test | RED or mutant |
|---|---|---|---|
| 1 | SF-2, SF-3 | Settled output equals the oracle, all modes | G: reorder the mix sum in `tick` |
| 2 | SF-1 | `setTarget` is `noexcept`, class trivially copyable (new case; existing tests stay unmodified) | RED before the stub exists |
| 3 | SF-11 | Probe 0 to 1, N = 4: `.25 .5 .75 1 1` | RED |
| 4 | SF-12 | Retarget after 2 frames to 1.5, N = 4: `.75 1 1.25 1.5`; two calls with no frame between | RED |
| 5 | SF-12 | Same target repeated mid-ramp and settled is a no-op | RED for the mid-ramp trajectory |
| 6 | SF-11, SF-2 | N of 0, -1, `INT_MIN`, 1 equal `setCoeffs`; `setCoeffs` and N = 0 cancel mid-ramp, same target included | G: check `same` before `rampSamples <= 0` |
| 7 | SF-11 | Landing: copy at N-1 frames, `setCoeffs(T)` on the copy, tails bit-equal. Extra probe, `m0` 1e12 to 0.1, N = 49, makes the rounding visible in float | G: remove the landing branch |
| 8 | SF-2 | `reset()` and `prepare()` mid-ramp | G: omit the cancel |
| 9 | SF-2 | All-null or one-null calls advance the ramp; early-return calls do not | RED |
| 10 | SF-11, SF-12 | Model match, SF-3 tolerance, with and without retarget; `INT_MAX` length | RED, except `INT_MAX` bounds |
| 11 | SF-8 | Chunks 1/7/512/4096 with the scheduled calls, stereo, bit-equal | G: restart `pos_` per call |
| 12 | SF-10 | Each invalid target, settled and mid-ramp: finite, matches the model, then bit-exact pass-through | RED |
| 13 | SF-13 | Extreme alternating retargets | G: see below |
| 14 | SF-14 | Zipper | RED (ratio is 1) |

**Driven stability (13).** Use the SF-13 grid. Beyond the spec, assert `worstError <= 1e-5` against the unguarded model and a model peak state below 1e6, which proves the guard was not involved. Mutant: flip the sign of `v3` in `tick`. The step case is proven bounded; the `1e3` limit for noise is an estimate, so confirm it with the model first. If it is too tight, derive a new bound from the energy limit instead of tuning it to the output.

**Zipper (14).** Metric, thresholds and cases come from SF-14: `D = max |y[n] - y[n-1]|`, N = 512. It is deterministic because the input, switch sample and window are fixed. The result depends on the sine phase at the switch, so that phase must be chosen per case:

| Case | At `T0` = 4800 (sine phase 0) | Verdict |
|---|---|---|
| HighPass 500 to 8000 Hz | `D(snap)` about 0.16, `D(ramp)` about 0.06 | Passes |
| LowPass to HighPass | Output jumps by about 0.7 | Passes |
| BandPass `res` 0 to 1 | `v1` is 0 at the switch, so nothing jumps; `D(snap)` = `D(ramp)` = 0.065 | **Cannot pass** |

Measured with an independent float64 model (orchestrator check): at `T0` = 4800 the band-pass ratio `D(ramp)/D(snap)` is 1.00 (cannot pass). Moving only that case to 4812 would break LowPass to HighPass (ratio 1.00 there). One common `T0` = 4809 (135 degrees; period 24 samples) passes all three cases: ratios 0.21 / 0.15 / 0.15 against the 0.5 limit. The spec was updated to `T0` = 4809 for every case.

**`INT_MAX` case.** Pick start and target `g` of similar size (for example 1 and 2 kHz). At `t` = 3e-5, a target `g` that is 100 times larger already changes `g` by about 0.3%.

**Not observable:** exactness of unchanged fields is below float resolution. It is guaranteed by construction, not by a test.

## Threat Matrix

N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout

No migration required. Nothing calls the filter yet.

## Suggested Slicing

One PR, three commits, each green in Debug and Release:

| Commit | Content | Lines |
|---|---|---|
| 1 `refactor(core)` | Oracle test (1), then extract `tick` | ~55 |
| 2 `feat(core)` | `setTarget`, tests 2-12, header comment, README | ~280 |
| 3 `test(core)` | Stability and zipper (13, 14) | ~100 |

The total is about 435 lines: within the 800-line budget, slightly above the generic 400-line guideline. Test 14 must be run against the stub during commit 2 to record its RED. SDD documents go in a separate commit.

## Risks

| Risk | Mitigation |
|---|---|
| Wide ramps near `0.49*fs` still click | Header comment; octave smoothing in the caller |
| Zipper or stability limits wrong | Check with the model first |
| Extracting `tick` changes slice-1 output | Oracle test lands before the refactor |
| Fast-math build breaks NaN and bit-exact behaviour | Separate chore, preferably landed first |

## Open Questions

- [x] **Done:** SF-14 now uses `T0` = 4809 for all cases (verified by model; 4800 fails the BandPass case, 4812 fails LowPass to HighPass).
