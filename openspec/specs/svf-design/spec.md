# Spec: svf-design

Capability: `svf-design`. Namespace `nisyandan`, target `nisyandan_core`.
Keywords MUST, MUST NOT, SHOULD, MAY are used as in RFC 2119.

## Scope

Pure design maths for a trapezoidal (TPT) state-variable filter: parameter mappings, coefficients, mode mixes and the analytic frequency response. No audio processing, no state, no JUCE.

Sources: Zavalishin, *The Art of VA Filter Design*; Simper, *SvfLinearTrapOptimised2*. No third-party code.

## Conventions and constants

Fixed values below are normative. Constant names are suggestions; the design phase MAY rename them.

| Constant | Value | Meaning |
|---|---|---|
| `kSvfMinCutoffHz` | 5.0 | lower cutoff clamp |
| `kSvfMaxCutoffRatio` | 0.49 | upper cutoff clamp = ratio * fs |
| `kSvfFallbackSampleRate` | 48000.0 | used when a sample rate is invalid |
| `kSvfMinK` / `kSvfMaxK` | 0.02 / 2.0 | clamp range of `k` (Q 50 to 0.5) |
| `kSvfMagnitudeFloor` | 1e-10 | minimum linear magnitude fed to dB |
| `kSvfMagnitudeFloorDb` | -200.0 | dB value at and below the floor |

A "valid sample rate" is finite and in `[1.0, 1e9]` Hz (`kSvfMaxSampleRate` = 1e9). Any other value (NaN, +/-inf, zero, negative, subnormal, anything in (0, 1), or anything above 1e9) is replaced by `kSvfFallbackSampleRate` before use. (History, 2026-12: the former `> 0` rule let subnormal rates make `0.49 * fs` round to 0 and break `g > 0` and finiteness; rates above 1e9 are now invalid so the `tan` input and `0.49 * fs` never overflow.)

Comparison tolerance `TOL(a, b)` used by response tests: `|a - b| <= 1e-9 * max(1, |b|)` (relative above unity, absolute below).

## Requirements

### REQ-1: Types and mode set

The API MUST expose `enum class SvfMode { LowPass, HighPass, BandPass, Notch, Peak, Allpass }` and `struct SvfCoeffs { double g, k, m0, m1, m2; }`. `a1..a3` are NOT part of `SvfCoeffs`.

#### Scenario: Aggregate layout
- Given the header `SvfDesign.h`
- When `SvfCoeffs{g, k, m0, m1, m2}` is brace-initialised with five doubles
- Then every field holds the value given, in that order

### REQ-2: Purity, safety and build constraints

Every public function of this capability MUST be `noexcept`, stateless and deterministic, MUST NOT allocate, lock, log or throw, and MUST NOT depend on JUCE. The code MUST compile without warnings under `/W4 /WX`, and the `core_links_no_juce` guard MUST still pass.

#### Scenario: noexcept
- Given each public function (`clampCutoffHz`, `cutoffHzFromOctaves`, `resonanceToQ`, `svfMix`, `makeSvfCoeffs`, `svfResponse`, `svfMagnitude`, `svfMagnitudeDb`, `svfPhase`)
- When `noexcept(f(...))` is evaluated in a `static_assert`
- Then it is `true` for all of them

#### Scenario: No JUCE
- Given the default build
- When ctest runs
- Then `core_links_no_juce` passes

### REQ-3: Cutoff clamp

`clampCutoffHz(fc, fs)` MUST return `min(max(fc, 5), 0.49 * fs_eff)` where `fs_eff` is `fs` if valid (finite, in `[1, 1e9]`), else the fallback. The upper bound wins if the bounds cross. A NaN `fc` MUST be treated as `kSvfMinCutoffHz`; `+inf` clamps to the upper bound and `-inf` to the lower bound. The result MUST be finite and `> 0`.

#### Scenario: Bounds at common rates
- Given `fs` in {44100, 48000, 96000}
- When `clampCutoffHz` is called with `fc` = 1, 5, 1000, `0.49 * fs`, and `fs`
- Then the results are 5, 5, 1000, `0.49 * fs`, `0.49 * fs` respectively (exact equality)

#### Scenario: Non-finite and invalid input
- Given `fs` = 48000
- When `fc` is NaN, +inf, -inf
- Then the results are 5, `0.49 * 48000`, 5
- And given `fs` is 0, -1, NaN or +inf with `fc` = 1000, the result is 1000, identical to `clampCutoffHz(1000, 48000)` (inf is not a valid rate); with `fc` = 30000 it is `0.49 * 48000`

#### Scenario: Sub-1 Hz sample rate is invalid
- Given `fs` is 0.5, 0.999, `std::numeric_limits<double>::denorm_min()` or `std::numeric_limits<double>::min()` (all `< 1`)
- When `clampCutoffHz` is called with `fc` = 1000 and `fc` = 30000
- Then the results are identical to those for `fs` = 48000 (1000 and `0.49 * 48000`)
- And `fs` = 1.0 is valid: the result for `fc` = 1000 is 0.49 (upper bound wins over the 5 Hz lower bound)
- And the same fallback applies in `makeSvfCoeffs` (g equals the `fs` = 48000 value, finite, `> 0`, `< 40`) and `svfResponse`

#### Scenario: Sample rate above 1e9 is invalid
- Given `fs` is `nextafter(1e9, +inf)`, 2e9, 1e300, 1e308 or `DBL_MAX`
- When `clampCutoffHz` is called with `fc` = 1000 and `fc` = 30000
- Then the results are identical to those for `fs` = 48000
- And `fs` = 1e9 is valid: `fc` = 1e9 gives exactly `0.49 * 1e9`
- And `makeSvfCoeffs` and `svfResponse` return the same values (`==`) as for `fs` = 48000

### REQ-4: Octave mapping

`cutoffHzFromOctaves(baseHz, octOffset)` MUST return `baseHz * 2^octOffset` without cutoff clamping. A non-finite `octOffset` MUST be treated as 0 and a finite one clamped to [-32, 32]. `baseHz` MUST be clamped to [1e-3, 1e6], with NaN treated as `kSvfMinCutoffHz`. The result MUST be finite and `> 0`.

#### Scenario: Octave doubling
- Given `baseHz` = 1000
- When `octOffset` is 0, +1, -1, +2
- Then the results are 1000, 2000, 500, 4000 within a relative 1e-12

#### Scenario: Degenerate input
- Given `baseHz` NaN or `octOffset` +inf/NaN/1e9
- When the function is called
- Then the result is finite and `> 0`

### REQ-5: Resonance to Q

`resonanceToQ(res)` MUST return `0.5 * 50^r` where `r = clamp(res, 0, 1)` and NaN maps to `r = 0`. Q ranges from 0.5 (`res` 0) to 25 (`res` 1) and MUST be strictly increasing over [0, 1].

#### Scenario: Endpoints and midpoint
- When `res` = 0, 1, 0.5
- Then Q = 0.5 (relative 1e-12), 25 (relative 1e-12), `0.5 * sqrt(50)` (relative 1e-12)

#### Scenario: Clamps and monotonicity
- When `res` = -3, 7, NaN
- Then Q = 0.5, 25, 0.5
- And over `res` = i/100 for i in 0..100, each Q is strictly greater than the previous

### REQ-6: Mode mixes

`svfMix(mode, k)` MUST return `(m0, m1, m2)` exactly as follows, with `k` first clamped to [0.02, 2] (NaN maps to 2). An out-of-range `mode` value MUST behave as `LowPass`.

| Mode | (m0, m1, m2) |
|---|---|
| LowPass | (0, 0, 1) |
| BandPass | (0, k, 0) |
| HighPass | (1, -k, -1) |
| Notch | (1, -k, 0) |
| Peak | (-1, k, 2) |
| Allpass | (1, -2k, 0) |

BandPass MUST have unity gain at cutoff for any `k`. Peak MUST be LP minus HP: `+1` at DC and `-1` at Nyquist.

#### Scenario: Exact mix table
- Given `k` in {0.02, 0.5, 1/sqrt(2), 2}
- When `svfMix` is called for each of the six modes
- Then each field equals the table value with exact (`==`) double equality

#### Scenario: Safe defaults
- When `k` is NaN, 0, -1 or 1e9
- Then the mix equals the mix for `k` = 2, 0.02, 0.02, 2 respectively
- And when `mode` is `static_cast<SvfMode>(99)` the mix equals the LowPass mix

### REQ-7: Coefficient construction

`makeSvfCoeffs(fc, res, mode, fs)` MUST return `g = tan(pi * fcc / fs_eff)` with `fcc = clampCutoffHz(fc, fs)`, `k = clamp(1 / resonanceToQ(res), 0.02, 2)`, and `m0..m2 = svfMix(mode, k)`. All fields MUST be finite, `g > 0`, and `g < 40`, for every input including NaN, +/-inf and every `fs` (invalid, or valid up to 1e9, or beyond 1e9 which falls back). No exception, no non-finite output.

#### Scenario: Reference values
- Given `fs` = 48000, `fc` = 1000, `res` = 0, mode LowPass
- When `makeSvfCoeffs` is called
- Then `g == tan(pi * 1000 / 48000)` within a relative 1e-12, `k == 2` within 1e-12, mix (0, 0, 1)

#### Scenario: Cutoff clamp reflected in g
- Given `fs` = 44100
- When `fc` = 1 and `fc` = 30000
- Then `g` equals `tan(pi * 5 / 44100)` and `tan(pi * 0.49)` (relative 1e-12)

#### Scenario: Octave step
- Given `fc2 = cutoffHzFromOctaves(500, 1)`
- When coefficients are made at `fc` = 500 and `fc2` (unclamped region)
- Then `g2 == tan(pi * 1000 / fs)` within relative 1e-12

#### Scenario: Always finite
- Given `fc` in {NaN, +inf, -inf, -1, 0, 5, 1e9}, `res` in {NaN, -1, 0, 0.5, 1, 9}, `fs` in {NaN, -1, 0, 1, 44100, 96000, 1e9, `nextafter(1e9, +inf)`, 1e308, `DBL_MAX`, +inf}, all six modes
- When `makeSvfCoeffs` is called on the full product
- Then every field passes `std::isfinite`, `g > 0`, `g < 40`, and `k` is in [0.02, 2]

#### Scenario: Extreme valid rate
- Given `fs` = 1e9
- When `fc` = 5 and `fc` = 1e9
- Then `g` equals `tan(pi * 5 / 1e9)` and `tan(pi * 0.49)` (relative 1e-12), both finite, `> 0`, `< 40`

### REQ-8: Analytic response

`svfResponse(coeffs, freqHz, fs)` MUST return the complex response of the TPT SVF at `freqHz`:

`H = [m0*(s^2 + k*s + 1) + m1*s + m2] / (s^2 + k*s + 1)`, `s = j*Omega`, `Omega = tan(pi*f/fs_eff) / g`.

`f` MUST be clamped to [0, fs_eff/2]. NaN `f` and `f <= 0` MUST give the DC value `m0 + m2`. `f >= fs_eff/2` MUST return the Nyquist limit `(m0, 0)`. If `g` or `k` is non-finite or `<= 0`, the function MUST return `(1, 0)`. The result MUST be finite for every input.

#### Scenario: Match the z-domain reference
- Given an independent reference that evaluates `N(z)/D(z)` at `z = e^{jw}`, `w = 2*pi*f/fs`, with `D = (1+k*g+g^2) z^2 + (2g^2-2) z + (1-k*g+g^2)` and `N = m0*D + m1*g*(z^2-1) + m2*g^2*(z+1)^2`, written without `a1..a3` and without `Omega`
- And `fs` in {44100, 48000, 96000}, `fc` in {100, 1000, 8000, 15000}, `Q` in {0.5, 0.707, 2, 10}, all six modes, coefficients built from `g = tan(pi*fc/fs)`, `k = 1/Q`, `svfMix`
- When `f` is `100 * 2^(n/2)` for n = 0, 1, 2, ... while `f <= 0.45 * fs`, and also `f = 0.45 * fs`
- Then the complex difference satisfies `|H - Href| <= 1e-9 * max(1, |Href|)`

#### Scenario: Closed forms at fc
- Given `Omega = 1` (`f` equals the clamped cutoff), `k = 1/Q`
- When the response is evaluated with TOL, for every `Q` in {0.5, 0.707, 2, 10}
- Then magnitude and phase are: LowPass `Q`, -pi/2; HighPass `Q`, +pi/2; BandPass 1; Notch 0; Peak `2Q`, -pi/2; Allpass 1, |phase| = pi
- And the phase checks use absolute tolerance 1e-9 (Notch phase is not checked)

#### Scenario: Closed forms at DC and Nyquist
- Given any mode and `k` in [0.02, 2]
- When `f` = 0 and `f` = `fs/2`
- Then `H(0) = (m0 + m2, 0)` and `H(fs/2) = (m0, 0)`, exactly (`==`)
- And the real values (DC, Nyquist) are: LP (1, 0), HP (0, 1), BP (0, 0), Notch (1, 1), Peak (+1, -1), Allpass (1, 1)

#### Scenario: Closed forms at the cutoff clamps
- Given `fs` in {44100, 48000, 96000}, `fc` requested 1 (clamps to 5 Hz) and requested `fs` (clamps to `0.49 * fs`)
- When DC, cutoff (using the clamped value) and Nyquist are evaluated for all modes and `Q` in {0.5, 0.707, 2, 10}
- Then the values equal the closed forms above under TOL

#### Scenario: Approach to Nyquist
- Given `fc` in {100, 1000, 8000, 15000}, `Q` in {0.5, 0.707, 2, 10}, `fs` in {44100, 48000, 96000}
- When `f = 0.499 * fs`
- Then `|H - m0| <= 0.05`

#### Scenario: Allpass is flat
- Given the Allpass mode
- When `f` sweeps the grid of the reference scenario
- Then `|H| = 1` under TOL

#### Scenario: LowPass phase sign
- Given LowPass
- When `f` is any grid frequency above DC
- Then `arg(H)` is in (-pi, 0)

#### Scenario: Invalid arguments
- When `fs` is 0, -1, NaN or any value below 1 (including subnormals)
- Then the result equals the result for `fs = 48000`
- And when `freqHz` is NaN, `-5` or `-inf`, the result equals `H(0)`, and when it is `+inf` or above `fs/2`, the result equals `(m0, 0)`
- And when `coeffs.g` or `coeffs.k` is NaN, `<= 0` or inf, the result is `(1, 0)`
- And in all these cases the result is finite

### REQ-9: Magnitude, dB and phase wrappers

`svfMagnitude` MUST equal `std::abs(svfResponse(...))`. `svfPhase` MUST equal `std::arg(svfResponse(...))` in radians in (-pi, pi]. `svfMagnitudeDb` MUST equal `20 * log10(max(magnitude, 1e-10))`, so the output lies in [-200, +inf) and is always finite; a magnitude at or below `1e-10` yields exactly -200 dB. A NaN magnitude would give -200 dB; this arm is defensive-only and unreachable through the public API (`svfResponse` never returns NaN), so it has no test. This is the finite dB floor at notch nulls.

#### Scenario: Notch null is finite
- Given Notch with any `Q` in {0.5, 0.707, 2, 10}
- When `svfMagnitudeDb` is evaluated at the clamped cutoff
- Then the result is finite and equals -200 (the floor), and `svfMagnitude` is `< 1e-9`

#### Scenario: dB conversion
- Given LowPass at DC (magnitude 1) and Peak at DC (magnitude 1)
- When `svfMagnitudeDb` is called
- Then the result is 0 within 1e-12
- And for Peak at cutoff with `k = 1` (magnitude `2/k` = 2) the dB result is `20*log10(2)` within 1e-9

#### Scenario: Wrapper consistency
- Given any mode, grid frequency and coefficient set of the reference scenario
- When the three wrappers are called
- Then `svfMagnitude == std::abs(H)`, `svfPhase == std::arg(H)` and `svfMagnitudeDb == max(-200, 20*log10(max(|H|,1e-10)))` within 1e-12

## Test files and layout

Tests MUST be written first (strict TDD): `tests/test_svf_design.cpp` (REQ-1 to REQ-7) and `tests/test_svf_response.cpp` (REQ-8, REQ-9), registered in `tests/CMakeLists.txt`; `src/SvfDesign.cpp` registered in `Source/core/CMakeLists.txt`. Tests use Catch2 v3.8.1, `std::fpclassify`/`std::isfinite`, no wall-clock timing. The z-domain reference lives in the test code and MUST NOT call the production response functions.

## Out of scope

Per-sample processing, stereo and state guards are implemented by the separate `svf-filter` capability (constant coefficients and coefficient ramping via `setTarget`, see `openspec/specs/svf-filter/spec.md`; the ramp landed in change `svf-filter-ramp`, archived). LFO, envelope, matrix, UI and plugin wiring are also out of scope here. No parameter IDs or saved state change.

## Assumptions made by this spec

1. Invalid sample rate (non-finite, `< 1` Hz or `> 1e9` Hz) falls back to 48 kHz instead of failing; this is a deliberate silent default.
2. `k` is clamped to [0.02, 2] inside `svfMix` too, so mix and coefficients stay consistent.
3. The Nyquist value is the analytic limit `m0`, evaluated for `f >= fs/2`.
4. Invalid hand-built coefficients yield a flat unity response so a chart never receives NaN.
