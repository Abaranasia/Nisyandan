# Spec: svf-filter

Capability: `svf-filter`. Namespace `nisyandan`, header-only `Source/core/include/nisyandan/SvfFilter.h`. Keywords MUST, MUST NOT, SHOULD, MAY are used as in RFC 2119. Requirement ids are `SF-n` (not `REQ-n`) because this capability has its own namespace, separate from `svf-design`.

## Purpose

Real-time-safe, JUCE-free, per-sample trapezoidal (TPT) state-variable filter that runs the `SvfCoeffs` produced by `svf-design`: constant coefficients or linear per-sample ramps of `g, k, m0, m1, m2` (shared by both channels), with state guards, input sanitising, up to two channels and block-size independence. The caller owns the control grid and calls `setCoeffs` or `setTarget` itself.

Sources: Zavalishin, *The Art of VA Filter Design*; Simper, *SvfLinearTrapOptimised2*. No third-party code.

## Conventions

- Coefficients come from `makeSvfCoeffs` / `svfMix` of `svf-design`.
- Grid G: `fs` in {44100, 48000, 96000}; `fc` in {100, 1000, 8000, 15000}; `Q` in {0.5, 0.707, 2, 10} (`k = 1/Q`, `g = tan(pi*fc/fs)`); all six modes.
- Reference biquad: the `N(z)/D(z)` of svf-design REQ-8, normalised by the `z^2` coefficient of `D`, run in `double` direct form. It MUST NOT call `SvfFilter` or the production response functions.
- Test noise: integer LCG with a fixed seed, mapped to [-0.5, 0.5]. Full scale means amplitude 1. No wall-clock timing.
- "Bit-exact" means equal bit patterns (`memcmp`), within one build.
- The implementation requires IEEE semantics: it MUST NOT be built with `/fp:fast` or `-ffast-math`.
- Ramp length `N` is `rampSamples`, counted in processed samples (frames), shared by both channels.
- "Current value" of the coefficients: after `setCoeffs`, `setTarget` with `N <= 0` or `prepare()`, the snapped set; during a ramp, the set used for the most recently processed sample (the ramp start if none has been processed yet). Calls that process no sample do not change it.
- "Sanitised target" `T'`: the argument if valid per SF-10, else `SvfCoeffs{}`.
- "Settled": no ramp in progress.
- "Ramp model": an independent `double` model in the test code, not calling `SvfFilter`, that interpolates `g, k, m0, m1, m2` linearly, derives the TPT recursion per sample and clamps like SF-5.

## Requirements

### Requirement: SF-1 API, purity and build constraints

`SvfFilter` MUST provide `prepare()`, `reset()`, `setCoeffs(const SvfCoeffs&)`, `setTarget(const SvfCoeffs&, int rampSamples)` and an in-place `process(float* const* channels, int numChannels, int numSamples)`. All public members MUST be `noexcept`. The class MUST own no heap memory (fixed-size state for two channels plus ramp state; trivially copyable), MUST NOT allocate, lock, log or throw, and MUST NOT depend on JUCE. It MUST compile under `/W4 /WX`; `core_links_no_juce` MUST still pass. State is `double` per channel.

#### Scenario: noexcept and trivial copy
- Given the header `SvfFilter.h`
- When `noexcept` of each public member, including `setTarget`, and `std::is_trivially_copyable_v<SvfFilter>` are evaluated in `static_assert`
- Then all are `true`

#### Scenario: No JUCE
- Given the default build
- When ctest runs
- Then `core_links_no_juce` passes

### Requirement: SF-2 Lifecycle and coefficient snap

A default-constructed or `prepare()`d filter MUST have zero state, `SvfCoeffs{}` (H = 1) and no ramp in progress. Bit-exact pass-through excludes a `-0.0f` input sample: `m0*v0 + 0*v1 + 0*v2` may turn it into `+0.0f` (tests MUST NOT feed `-0.0f`). `reset()` MUST zero the state and keep the coefficients; a ramp in progress MUST be cancelled and the coefficients become its sanitised target (the filter jumps to the target). `prepare()` MUST zero the state, cancel any ramp and restore `SvfCoeffs{}`. `setCoeffs` MUST take effect at the next processed sample, snap (no interpolation), keep the state and cancel any ramp, even when the value equals the ramp target; when settled, repeating the current value MUST NOT alter the output. `numSamples <= 0`, `numChannels <= 0` or a null `channels` pointer MUST be a no-op and MUST NOT advance a ramp; a null channel pointer MUST skip that channel only, leaving its state untouched, while the ramp still advances by `numSamples` (also when every channel pointer is null).

#### Scenario: Defaults pass through
- Given a fresh filter
- When a finite float block is processed
- Then every output equals its input bit-exactly

#### Scenario: Reset keeps coefficients
- Given a LowPass filter run on noise, then `reset()`
- When an impulse is processed
- Then the output equals that of a fresh filter given the same `setCoeffs`, bit-exactly

#### Scenario: Reset mid-ramp jumps to target
- Given a LowPass to HighPass `setTarget(T, 1000)`, 300 noise samples processed, then `reset()`
- When an impulse is processed
- Then the output equals that of a fresh filter given `setCoeffs(T)`, bit-exactly

#### Scenario: Prepare cancels ramp
- Given `setTarget(T, 1000)` mid-ramp, then `prepare()`
- When finite noise is processed
- Then every output equals its input bit-exactly

#### Scenario: Snap keeps state
- Given noise processed with coefficients X for 1000 samples, then `setCoeffs(Y)` for 1000 more
- When compared with a run split at other chunk boundaries but switching at sample 1000
- Then the outputs are bit-exact, and re-calling `setCoeffs` with unchanged values never alters the output

#### Scenario: Snap cancels a ramp
- Given `setTarget(T, 1000)`, 300 samples processed, then `setCoeffs(T)` (same value as the target)
- When 700 more samples are processed
- Then the output equals that of a copy of the filter taken at sample 300 with only `setCoeffs(T)` applied, bit-exactly (the filter jumps to `T`; no remaining ramp)

#### Scenario: Empty and null arguments
- When `process` gets `numSamples` 0 or -1, `numChannels` 0, null `channels`, or one null channel
- Then no sample is modified and no state changes (a following run equals one without these calls)
- And a ramp is not advanced by the calls that are no-ops, and is advanced by `numSamples` when `numChannels` >= 1 and every channel pointer is null

### Requirement: SF-3 Frequency response at constant coefficients

With constant coefficients, the output MUST equal the reference biquad on the same float input. Tolerance, per sample: `|y - yref| <= 1e-5 * max(1, max_n |yref|)` over 4096 noise samples. The steady-state sine gain MUST match `svfMagnitude` of the same coefficients.

#### Scenario: Match the double biquad
- Given grid G, input of 4096 noise samples, zero initial state
- When processed in one call
- Then the per-sample tolerance above holds for every mode

#### Scenario: Measured sine gain
- Given `fs` = 48000, `fc` in {100, 1000, 8000}, `Q` in {0.5, 2, 10}, all modes, and `f` = bin-centred `fs*m/4800` nearest to `fc/4`, `fc`, `4*fc` (when `<= 0.45*fs`), amplitude 0.5
- When the first `S = ceil(ln(1e-9)/ln(r))` samples are discarded (`r` is the pole radius from `D`) and the amplitude is taken by quadrature projection over 4800 samples
- Then `|G - svfMagnitude(c, f, fs)| <= 1e-4 * max(1, |H|)`

### Requirement: SF-4 Impulse, step and silence

The first impulse-response sample MUST equal `m0 + (m1*g + m2*g^2) / (1 + k*g + g^2)` within `1e-6`. A unit step MUST settle to `m0 + m2` within `1e-5`. All-zero input from zero state MUST give output equal to `0.0f` for every sample.

#### Scenario: Impulse and step
- Given grid G at `fs` = 48000, an impulse then a unit step (separate runs)
- When the impulse run's sample 0 and the step run's last sample (run length 200000, enough for `fc` 100, `Q` 10) are read
- Then they match the values above

#### Scenario: Exact silence
- Given any mode and grid G coefficients, zero state
- When 8192 zeros are processed
- Then every output compares equal to `0.0f`

### Requirement: SF-5 Input sanitising and finite output

A non-finite input sample (NaN, +/-inf) MUST be processed as `0.0f`. The output MUST be a finite float for every finite or non-finite input: the `double` result MUST be clamped to [-FLT_MAX, FLT_MAX] before conversion.

#### Scenario: NaN/Inf burst
- Given noise with 64 consecutive samples replaced by a mix of NaN, +inf, -inf
- When processed, versus the same noise with those samples replaced by 0.0f
- Then both outputs are bit-exact and all samples are finite

#### Scenario: Huge finite input
- Given constant `+FLT_MAX`, alternating `+/-FLT_MAX`, for 4096 samples, all six modes, coefficients `g` = 1, `k` = 0.02
- When processed
- Then every output is finite (the state guard keeps the output at `|x| * gain <= |x|` for these coefficients, so the output clamp is NOT observable here; it is exercised only by `SvfCoeffs{1, 2, 4, 0, 0}` with `FLT_MAX` in, which gives exactly `FLT_MAX`, and by the inf - inf NaN case: finite hand-built mix `m0 = 1e300`, `m1 = -1e300` with a `FLT_MAX` impulse gives exactly `0.0f`)

### Requirement: SF-6 State guard and denormal flush

After each sample, each state value `x` MUST be kept only if `1e-20 < |x| < 1e6`; otherwise (including NaN) it MUST become 0. The guard applies to state, not to output.

#### Scenario: Provable flush
- Given LowPass, `fs` = 48000, `fc` = 1000, `res` = 0 (`k` = 2, double pole `(1-g)/(1+g)` = 0.877: the state decays below 1e-20 in about 370 samples, plus up to about 285 samples of low-cutoff stall, so at most about 655)
- When a unit impulse is followed by 4096 zeros
- Then output from index 700 onward equals `0.0f` exactly (margin of about 45 samples over the bound; the unguarded output only underflows near index 800, so this also detects a missing guard) and no output is subnormal at any index

#### Scenario: Ceiling and floor values
- Given a state of about 0.99 x after a single impulse x (`g` = 1, `k` = 0.02, LowPass), proven in the test by an unguarded double model
- When x puts the state between 1e6 and 1e9 (for example 1.5e6 and 1e8), just below 1e6 (5e5 and 1e6, never reaching 1e6 during the run), above 1e-20 (1e-19) or below 1e-20 (1e-21)
- Then the state is cleared in the first case, kept in the second and third, and flushed in the last; the guard acts on state only, so the output of the overloaded sample itself is not zero

#### Scenario: Recovery after overload
- Given the same setting and a `+/-FLT_MAX` burst of 64 samples, then 4096 zeros
- When processed
- Then all outputs are finite and those from index 2048 of the zeros onward equal `0.0f`; for an alternating `+/-FLT_MAX` burst the outputs from index 900 of the zeros onward equal `0.0f` (the unguarded tail ends near 1050, so this proves the ceiling exists)

### Requirement: SF-7 Channels

Up to two channels MUST be processed, each with independent state and sample-outer, channel-inner order. Channels at index 2 and above MUST be left bit-exactly untouched.

#### Scenario: Independence
- Given ch0 = noise, ch1 = other noise, then ch1 = NaN/huge values
- When processed in stereo versus ch0 alone through a fresh filter
- Then ch0 output is bit-exact in all cases, and ch1 matches a fresh mono run

#### Scenario: Third channel untouched
- Given `numChannels` = 3
- When processed
- Then channel 2 is unchanged and channels 0 and 1 equal the 2-channel result

### Requirement: SF-8 Block-size independence

For constant coefficients, `setCoeffs` at the same absolute sample, or any sequence of `setTarget` calls at the same absolute samples, the output MUST NOT depend on how the stream is split into `process` calls (ramps may span any number of calls).

#### Scenario: Chunk sizes
- Given `fs` in {44100, 48000, 96000}, all modes, 2 channels, 8192 noise samples, `fc` 1000, `res` 0.7
- When processed whole versus in chunks of 1, 7, 512, 4096 (last chunk short)
- Then all outputs are bit-exact

#### Scenario: Chunk sizes during ramps
- Given the same setup, `setTarget(A, 3000)` at sample 0, `setTarget(B, 1500)` at sample 1000 (mid-ramp), `setCoeffs(C)` at sample 2000 (mid-ramp) and `setTarget(D, 600)` at sample 5000, with `A..D` of different `fc`, `res` and mode
- When processed whole versus in chunks of 1, 7, 512, 4096 split so each call lands at the same absolute samples
- Then all outputs are bit-exact

### Requirement: SF-9 Stability at extreme constant coefficients

With `res` = 1 and `fc` in {5, `0.49*fs`}, `fs` in {44100, 48000, 96000}, all modes, the output MUST stay finite and `|y| <= 1e3` (far below the 1e6 guard).

#### Scenario: Extremes
- Given full-scale noise (amplitude 1, 65536 samples), an impulse, and a 1.0 step for 65536 samples
- When processed
- Then every output is finite and `|y| <= 1e3`

### Requirement: SF-10 Invalid coefficients

If `g <= 0`, `k <= 0`, or any of `g,k,m0,m1,m2` is non-finite, `setCoeffs` MUST behave as `setCoeffs(SvfCoeffs{})`, and `setTarget` MUST use `SvfCoeffs{}` as its target (a ramp to pass-through, never a snap when `N > 0`). The output MUST be finite at every sample. As in SF-2, bit-exact pass-through excludes `-0.0f` input (`+0.0f` may result).

#### Scenario: Flat response
- Given `g` = NaN, 0, -1, inf; `k` = NaN, 0, -1, inf; `m0`, `m1` or `m2` = NaN or inf (one at a time)
- When finite noise is processed
- Then each output equals its input bit-exactly and the output is finite

#### Scenario: Invalid target ramps to pass-through
- Given a LowPass filter (`fc` 1000, `Q` 10) and `setTarget(X, 512)` for every invalid `X` above, settled or mid-ramp (retargeted at sample 200 of a valid ramp), 4096 noise samples at full scale
- When processed
- Then every output is finite, and from sample 511 after the call onward every output equals its input bit-exactly
- And the trajectory matches the ramp model with target `SvfCoeffs{}` (SF-11 tolerance)

### Requirement: SF-11 Ramp trajectory and landing

`setTarget(c, N)` with `N > 0` MUST start a ramp from the current value to `T'`. Sample `i` after the call (`i = 0..N-1`) MUST be processed with `g, k, m0, m1, m2` equal to `start + (T' - start) * t`, `t = (i+1)/N`, linearly and independently per field; sample `N-1` and every later sample MUST use `T'` exactly. A field with `start == T'` MUST stay bit-exactly constant. Interpolated `g` and `k` MUST remain finite and `> 0`. `N <= 0` MUST be bit-identical to `setCoeffs(c)`. `N = 1` MUST produce output bit-identical to `setCoeffs(c)` once its single frame is processed, but it is a one-frame ramp, not a snap: until a frame has been processed the current value is still the previous start, so a following `setTarget` starts from there (pinned by a test). `N` up to `INT_MAX` MUST work without overflow or non-finite output. Both channels MUST share the ramp.

#### Scenario: Matches the ramp model
- Given grid G (`fs` 48000), start and target of different `fc` (100, 8000) and `Q` (0.707, 10), all modes, `N` in {16, 1000}, 4096 noise samples, zero state
- When `setTarget` is called then everything processed in one call
- Then the per-sample tolerance of SF-3 holds against the ramp model

#### Scenario: Landing is bit-exact
- Given a filter A after `setTarget(T, N)` and `N-1` processed noise samples; B a copy of A with `setCoeffs(T)`
- When both process the following 4096 noise samples
- Then outputs are bit-exact, for `N` in {1, 2, 16, 1000}

#### Scenario: Immediate and unchanged fields
- Given `N` in {0, -1, `INT_MIN`, 1}, and separately a ramp between coefficients with equal `g` and `k` but different mode
- When processed
- Then the first four match `setCoeffs(T)` bit-exactly; and in the mode ramp the output equals the run in which only `m0, m1, m2` are interpolated (no `g` or `k` drift)

#### Scenario: Huge length
- Given `setTarget(T, INT_MAX)` and 65536 noise samples
- Then every output is finite and `|y - yStart| <= 1e-3 * max(1, max|yStart|)` against the run with constant start coefficients (`t <= 3.1e-5` over the run)

### Requirement: SF-12 Retarget, same-value and cancel

`setTarget(c, N)` with `N > 0` during a ramp MUST start a new ramp from the current value to `T'` with length `N`. If `T'` equals the target in force field-wise (`==`) and `N > 0`, the call MUST be a no-op: a ramp in progress keeps its original end and remaining length, and a settled filter stays settled with unchanged output. Two `setTarget` calls with no sample processed in between: the second starts from the same value as the first. `setCoeffs` and `N <= 0` always snap and cancel (SF-2).

#### Scenario: Retarget from current value
- Given `setTarget(A, 1000)`, 300 samples processed, then `setTarget(B, 500)`
- When 2000 samples are processed
- Then the output matches the ramp model that restarts at the value used for sample 299, within the SF-3 tolerance, and is bit-exact against the same call sequence in one call

#### Scenario: Repeated identical target
- Given `setTarget(A, 1000)` repeated before every 100-sample block, for 20 blocks, and the same target settled
- When compared with one `setTarget(A, 1000)` call
- Then outputs are bit-exact, the ramp lands at sample 999, and a settled repeat leaves the output bit-identical to no call

### Requirement: SF-13 Stability while ramping

For all grid `fs`, all modes, `res` = 1 and `fc` alternating between 5 and `0.49*fs` (targets A and B) with full-scale noise, 65536 samples, the output MUST stay finite and `|y| <= 1e3`, when `setTarget` alternates A and B every 1, 3, 16 and 1000 samples with `N` in {1, 2, 16, 1000}, including calls mid-ramp.

#### Scenario: Extreme alternating retargets
- Given the setting above and the same with a unit step instead of noise
- When processed
- Then every output is finite and `|y| <= 1e3`

Limits of this requirement: the bound is checked on the 65536-sample test grid; the design's stability argument grows with the number of samples (about sqrt(1591 * n) at `res` = 1), so it does not promise a uniform bound under endless adversarial modulation, and the 1e6 state guard stays a backstop. A wide ramp near `0.49 * fs` is also steep in pitch and close to a snap; the caller must smooth cutoff in octaves (see Out of scope).

### Requirement: SF-14 Zipper reduction

For `fs` = 48000, input sine `1 kHz`, amplitude 0.5, `Q` 0.707, a change at sample `T0` = 4809 (after 4809 settled samples; a 1 kHz sine at 48 kHz has period 24, so this is a 135 degree phase where no case sees a zero crossing in the switched path), `N` = 512: let `D = max |y[n] - y[n-1]|` over `n` in [`T0`, `T0 + N + 512`). For each case below, `D(ramp) <= 0.5 * D(snap)` and `D(ramp) <= 0.15`, where snap is `setCoeffs(target)` at `T0`.

#### Scenario: Cutoff, resonance and mode changes
- Given HighPass `fc` 500 to 8000; BandPass `fc` 1000, `res` 0 to 1; mode LowPass to HighPass at `fc` 1000
- When processed with a ramp and with a snap
- Then both conditions hold in every case

## Test files and layout

`tests/test_svf_filter.cpp`, registered in `tests/CMakeLists.txt`. Catch2 v3.8.1. Run Debug and Release.

## Out of scope

LFO, envelope, mod matrix, UI, plugin wiring, cascades and drive/oversampling; per-sample `tan` or audio-rate FM; octave-domain smoothing (the caller smooths cutoff and then designs); an internal control grid. A compile-time fast-math guard is a separate chore.
