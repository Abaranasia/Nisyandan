# Spec: svf-filter

Capability: `svf-filter`. Namespace `nisyandan`, header-only `Source/core/include/nisyandan/SvfFilter.h`. Keywords MUST, MUST NOT, SHOULD, MAY are used as in RFC 2119. Requirement ids are `SF-n` (not `REQ-n`) because this capability has its own namespace, separate from `svf-design`.

## Purpose

Real-time-safe, JUCE-free, per-sample trapezoidal (TPT) state-variable filter that runs the `SvfCoeffs` produced by `svf-design`, at constant coefficients: state guards, input sanitising, up to two channels and block-size independence. The caller owns the control grid and calls `setCoeffs` itself.

Sources: Zavalishin, *The Art of VA Filter Design*; Simper, *SvfLinearTrapOptimised2*. No third-party code.

## Conventions

- Coefficients come from `makeSvfCoeffs` / `svfMix` of `svf-design`.
- Grid G: `fs` in {44100, 48000, 96000}; `fc` in {100, 1000, 8000, 15000}; `Q` in {0.5, 0.707, 2, 10} (`k = 1/Q`, `g = tan(pi*fc/fs)`); all six modes.
- Reference biquad: the `N(z)/D(z)` of svf-design REQ-8, normalised by the `z^2` coefficient of `D`, run in `double` direct form. It MUST NOT call `SvfFilter` or the production response functions.
- Test noise: integer LCG with a fixed seed, mapped to [-0.5, 0.5]. No wall-clock timing.
- "Bit-exact" means equal bit patterns (`memcmp`), within one build.
- The implementation requires IEEE semantics: it MUST NOT be built with `/fp:fast` or `-ffast-math`.

## Requirements

### Requirement: SF-1 API, purity and build constraints

`SvfFilter` MUST provide `prepare()`, `reset()`, `setCoeffs(const SvfCoeffs&)` and an in-place `process(float* const* channels, int numChannels, int numSamples)`. All public members MUST be `noexcept`. The class MUST own no heap memory (fixed-size state for two channels; trivially copyable), MUST NOT allocate, lock, log or throw, and MUST NOT depend on JUCE. It MUST compile under `/W4 /WX`; `core_links_no_juce` MUST still pass. State is `double` per channel.

#### Scenario: noexcept and trivial copy
- Given the header `SvfFilter.h`
- When `noexcept` of each public member and `std::is_trivially_copyable_v<SvfFilter>` are evaluated in `static_assert`
- Then all are `true`

#### Scenario: No JUCE
- Given the default build
- When ctest runs
- Then `core_links_no_juce` passes

### Requirement: SF-2 Lifecycle and coefficient snap

A default-constructed or `prepare()`d filter MUST have zero state and `SvfCoeffs{}` (H = 1). Bit-exact pass-through excludes a `-0.0f` input sample: `m0*v0 + 0*v1 + 0*v2` may turn it into `+0.0f` (tests MUST NOT feed `-0.0f`). `reset()` MUST zero the state and keep the coefficients. `prepare()` MUST zero the state and restore `SvfCoeffs{}`. `setCoeffs` MUST take effect at the next processed sample, snap (no interpolation) and keep the state. `numSamples <= 0`, `numChannels <= 0` or a null `channels` pointer MUST be a no-op; a null channel pointer MUST skip that channel only, leaving its state untouched.

#### Scenario: Defaults pass through
- Given a fresh filter
- When a finite float block is processed
- Then every output equals its input bit-exactly

#### Scenario: Reset keeps coefficients
- Given a LowPass filter run on noise, then `reset()`
- When an impulse is processed
- Then the output equals that of a fresh filter given the same `setCoeffs`, bit-exactly

#### Scenario: Snap keeps state
- Given noise processed with coefficients X for 1000 samples, then `setCoeffs(Y)` for 1000 more
- When compared with a run split at other chunk boundaries but switching at sample 1000
- Then the outputs are bit-exact, and re-calling `setCoeffs` with unchanged values never alters the output

#### Scenario: Empty and null arguments
- When `process` gets `numSamples` 0 or -1, `numChannels` 0, null `channels`, or one null channel
- Then no sample is modified and no state changes (a following run equals one without these calls)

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

For constant coefficients (or `setCoeffs` at the same absolute sample), the output MUST NOT depend on how the stream is split into `process` calls.

#### Scenario: Chunk sizes
- Given `fs` in {44100, 48000, 96000}, all modes, 2 channels, 8192 noise samples, `fc` 1000, `res` 0.7
- When processed whole versus in chunks of 1, 7, 512, 4096 (last chunk short)
- Then all outputs are bit-exact

### Requirement: SF-9 Stability at extreme constant coefficients

With `res` = 1 and `fc` in {5, `0.49*fs`}, `fs` in {44100, 48000, 96000}, all modes, the output MUST stay finite and `|y| <= 1e3` (far below the 1e6 guard).

#### Scenario: Extremes
- Given full-scale noise (amplitude 1, 65536 samples), an impulse, and a 1.0 step for 65536 samples
- When processed
- Then every output is finite and `|y| <= 1e3`

### Requirement: SF-10 Invalid coefficients

If `g <= 0`, `k <= 0`, or any of `g,k,m0,m1,m2` is non-finite, `setCoeffs` MUST behave as `setCoeffs(SvfCoeffs{})`. As in SF-2, bit-exact pass-through excludes `-0.0f` input (`+0.0f` may result).

#### Scenario: Flat response
- Given `g` = NaN, 0, -1, inf; `k` = NaN, 0, -1, inf; `m0`, `m1` or `m2` = NaN or inf (one at a time)
- When finite noise is processed
- Then each output equals its input bit-exactly and the output is finite

## Test files and layout

`tests/test_svf_filter.cpp`, registered in `tests/CMakeLists.txt`. Catch2 v3.8.1. Run Debug and Release.

## Out of scope

Coefficient ramping (`setTarget`, per-sample interpolation, ramp bit-exactness, zipper bounds) is the next change, `svf-filter-ramp`. Also LFO, envelope, mod matrix, UI, plugin wiring, cascades and drive/oversampling.
