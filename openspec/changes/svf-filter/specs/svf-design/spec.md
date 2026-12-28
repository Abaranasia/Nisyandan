# Delta for svf-design (F1: upper bound on valid sample rates)

Valid sample rate becomes: finite and in `[1, 1e9]` Hz. Anything else (NaN, +/-inf, <= 0, subnormal, (0, 1), `> 1e9`) is replaced by `kSvfFallbackSampleRate` (48000). Suggested constant: `kSvfMaxSampleRate` = 1e9. Because `fs_eff <= 1e9`, `0.49*fs_eff` and `pi*fc/fs_eff` stay finite, so REQ-7 ("always finite") truly holds.

Non-requirement edits, applied at archive:
- Conventions: replace "finite and `>= 1.0` Hz" with "finite and in `[1.0, 1e9]` Hz"; add to the history note "(2026-12: rates above 1e9 are now invalid so `tan` input and `0.49*fs` never overflow)".
- Known limitations: this section is REMOVED (F1 is closed). The Out of scope line "Per-sample processing ... (`svf-filter`)" is handled in the next note.
- Out of scope (main spec): the line about per-sample processing (`svf-filter`) also changes at archive: `svf-filter` is now implemented (constant coefficients); only ramping remains, as the follow-up change `svf-filter-ramp`.
- REQ-8 text is unchanged; it uses `fs_eff` from Conventions. Its "Invalid arguments" scenario lists values below 1 and remains true; the new `> 1e9` behaviour of `svfResponse` is covered by the scenario added in REQ-3.

## MODIFIED Requirements

### Requirement: REQ-3 Cutoff clamp

`clampCutoffHz(fc, fs)` MUST return `min(max(fc, 5), 0.49 * fs_eff)` where `fs_eff` is `fs` if valid (finite, in `[1, 1e9]`), else the fallback. The upper bound wins if the bounds cross. A NaN `fc` MUST be treated as `kSvfMinCutoffHz`; `+inf` clamps to the upper bound and `-inf` to the lower bound. The result MUST be finite and `> 0`.
(Previously: valid meant finite and `>= 1`; no upper bound on `fs`.)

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

### Requirement: REQ-7 Coefficient construction

`makeSvfCoeffs(fc, res, mode, fs)` MUST return `g = tan(pi * fcc / fs_eff)` with `fcc = clampCutoffHz(fc, fs)`, `k = clamp(1 / resonanceToQ(res), 0.02, 2)`, and `m0..m2 = svfMix(mode, k)`. All fields MUST be finite, `g > 0`, and `g < 40`, for every input including NaN, +/-inf and every `fs` (invalid, or valid up to 1e9, or beyond 1e9 which falls back). No exception, no non-finite output.
(Previously: finiteness held only for practical `fs`; `fs` near `DBL_MAX` could give non-finite `g`.)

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
