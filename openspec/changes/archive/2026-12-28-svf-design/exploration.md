# Exploration: filter-core (Simper/Cytomic TPT SVF in nisyandan_core)

> Materialized from Engram `sdd/filter-core/explore` (project `repos`, observation 922). It covers the whole
> filter core; `svf-design` implements Slice 1 only. Later decisions live in `proposal.md`.

## Current State

- `Source/core`: `nisyandan_core` STATIC, only `src/Identity.cpp` plus header-only `include/nisyandan/ParamSmoother.h` (one-pole, double state, snaps to target). C++17, `/W4 /WX` on MSVC, so every double-to-float narrowing needs an explicit `static_cast`. No `/fp:fast` (default `/fp:precise`), so bit-exactness across chunking is achievable.
- `tests/CMakeLists.txt`: explicit source list for `nisyandan_tests`, Catch2 3.8.1, `catch_discover_tests`, `core_links_no_juce` guard. Style: `TEST_CASE("Name ...", "[tag]")`, `Catch::Approx`.
- The plugin is a stereo pass-through that uses no core DSP. `openspec/` had only `config.yaml`.
- The research file's formulas were written from memory; they were verified by derivation below.

## Math (verified)

Trapezoidal integrators with half-step state: `y = ic + g*x`, `ic' = 2y - ic`; `g = tan(pi*fc/fs)`, `k = 1/Q`.

```
v1 = ic1 + g(v0 - k*v1 - v2)      v2 = ic2 + g*v1
a1 = 1/(1 + g(g + k))   a2 = g*a1   a3 = g*a2   v3 = v0 - ic2
v1 = a1*ic1 + a2*v3               v2 = ic2 + a2*ic1 + a3*v3
```

This matches the research. `v1` = BP (peak gain `1/k = Q`), `v2` = LP, HP = `v0 - k*v1 - v2`.

| Mode | (m0, m1, m2) | Note |
|---|---|---|
| LP | (0, 0, 1) | |
| BP | (0, 1, 0) | peak gain Q |
| BP, unity peak | (0, k, 0) | recommended default, suits morphing |
| HP | (1, -k, -1) | |
| Notch | (1, -k, 0) | LP + HP |
| Peak | (1, -k, -2) | HP - LP: -1 at DC, +1 at HF. LP - HP is (-1, k, 2). Decide in spec |
| Allpass | (1, -2k, 0) | Notch - k*v1 |

All research values are correct.

**Analytic response.** `Omega = tan(pi*f/fs) / tan(pi*fc/fs)`, `s = j*Omega`:

```
H = [m0(s^2 + k*s + 1) + m1*s + m2] / (s^2 + k*s + 1)
```

Checkpoints at `f = fc` (`Omega = 1`): LP `|H| = 1/k = Q`, phase -90 deg; BP (m1=1) `1/k`; unity BP `1`; Notch `0`; Peak `2/k`; Allpass `1`, phase +/-180 deg. DC: LP 1, HP 0, Peak (HP - LP) -1. Nyquist: `H -> m0` (special-case `f >= fs/2`).

**Independent z-domain reference (tests).** Does not reuse `a1..a3` or the `Omega` form; multiply by `g^2 (z+1)^2`:

```
D(z) = (1 + k*g + g^2) z^2 + (2g^2 - 2) z + (1 - k*g + g^2)
N(z) = m0*D(z) + m1*g*(z^2 - 1) + m2*g^2*(z + 1)^2
```

Uses: (a) evaluate `N/D` at `e^{jw}` against `svfResponse`; (b) run the biquad difference equation in double against the SVF processor at constant coefficients (tolerance ~1e-6 on float I/O, double state), verifying both the recursion and the mixes.

## Recommended Design

- **`include/nisyandan/SvfDesign.h` + `src/SvfDesign.cpp`**: `enum class SvfMode {LowPass, HighPass, BandPass, Notch, Peak, Allpass}`; `struct SvfCoeffs {double g, k, m0, m1, m2;}` (`a1..a3` derived in the processor, not stored); `clampCutoffHz(fc, fs)` to `[5, 0.49 fs]`; `cutoffHzFromOctaves(baseHz, octOffset)`; `resonanceToQ(res01) = 0.5*(Qmax/0.5)^res` (Qmax ~20-25, k floor 0.02); `makeSvfCoeffs(fc, res, mode, fs)`; `svfMix(mode, k)`; `svfResponse(coeffs, freqHz, fs) -> std::complex<double>`; `svfMagnitude` / `svfMagnitudeDb` / `svfPhase` wrappers. One source of truth shared with the future chart. Not hot, so it lives in a `.cpp`.
- **`include/nisyandan/SvfFilter.h`** (header-only, inline hot loop):
  - `prepare(fs, maxBlock, numChannels)`; fixed `std::array<ChannelState, 2>` avoids allocation entirely. `reset()`.
  - `setCoeffs(SvfCoeffs)` snaps. `setTarget(SvfCoeffs, rampSamples)` ramps `g, k, m0, m1, m2` linearly per sample; the remaining-sample counter carries across calls, with an exact snap at ramp end. `a1..a3` are recomputed per sample only while ramping.
  - `process(float* const* io, int numChannels, int numSamples)` in place, sample-outer/channel-inner; double `ic1eq/ic2eq` per channel.
  - State guard: keep if `fabs > 1e-20 && fabs < 1e6`, else 0 (flushes denormals, NaN, Inf). Non-finite input becomes 0.
  - No internal grid: the future Engine owns the 16/32-sample control grid and calls `setTarget` at its boundaries. No sub-block loop for `n > maxBlock` is needed.
- Do not reuse `ParamSmoother` inside the filter: it smooths scalar parameters in the engine/plugin layer.
- CMake: add `src/SvfDesign.cpp` to the core and the tests to `tests/CMakeLists.txt`. No plugin changes.

## Approaches

| # | Approach | Trade-off | Effort |
|---|---|---|---|
| 1 | Design (`.cpp`) + Filter (header-only), ramp inside filter. **Recommended** | Math testable in isolation, hot loop inlined, grid stays outside | Medium |
| 2 | All header-only | Fewer build edits, but `<complex>`/`pow` reach every TU | Low-Medium |
| 3 | Per-sample `tan`, no ramp | Simple and exact, but ~20-30 ns/sample and coupled to modulation rate; rejects the hooks requirement | Low |
| 4 | Interpolate cutoff in octaves, `tan` per sample | Smoother pitch-wise, costs `tan` per sample; possible later option | Not estimated |

## Test Plan (strict TDD order)

1. **Design**: clamp bounds at 44.1/48/96 kHz; `resonanceToQ` endpoints (0 -> 0.5, 1 -> Qmax) and monotonicity; exact mix table; `g = tan`, `k = 1/Q`; +1 octave doubles.
2. **Response**: checkpoints per mode over fc {100, 1k, 8k, 15k} Hz, Q {0.5, 0.707, 2, 10}, three sample rates; DC and near-Nyquist limits; equality with the z-domain N/D within 1e-9; LP phase sign.
3. **Filter vs biquad**: constant coefficients, noise input, all modes, max error < 1e-5; steady-state sine gain within 0.05 dB of `svfMagnitude`; impulse-response DFT vs analytic.
4. **Impulse/step**: LP step -> 1, HP step -> 0, BP/notch/allpass limits; impulse decays; silent in -> exactly silent out.
5. **Bit-exact** across chunk sizes 1/7/512/4096, stereo, `setTarget` at fixed absolute positions, three sample rates.
6. **Stability**: extremes, random per-sample retargeting, fast 5 Hz -> 0.49 fs sweep: finite and bounded; zipper bound on a slow sweep vs a per-sample reference.
7. **Denormals/NaN**: impulse then 1e6 zeros -> no subnormals, output exactly 0; recovery from NaN/Inf bursts within N samples; channels independent.

Use `std::fpclassify`. No wall-clock tests.

## Changed-Lines Estimate (budget 800)

- Source ~370: `SvfDesign.h` ~90, `SvfDesign.cpp` ~100, `SvfFilter.h` ~170, CMake ~6.
- Tests ~500: design ~100, response ~150, filter ~250.
- Total ~870, or ~1050-1100 with SDD artifacts (~150-250). **Exceeds 800.**
- Recommended slices: PR1 SvfDesign (~470 including tests); PR2 SvfFilter (~400). A single PR fits only if tests are trimmed ~25% and artifacts are excluded from the count.

## Risks

- `/W4 /WX`: narrowing and unused-parameter warnings fail the build.
- The Peak sign convention must be fixed in the spec. BP with m1=1 has gain Q, so unity peak should be the default to avoid loudness jumps.
- Interpolating g, k and mixes separately is not identical to recomputing the mix from interpolated k (exact at the ends); the spec must say so. Linear g interpolation differs from an exponential cutoff sweep over large jumps; the caller chooses the ramp length.
- Bit-exactness holds only if `setTarget` is called at the same absolute sample positions; document it in the API.
- `tan` blows up near Nyquist: clamp to 0.49 fs and skip > 0.45 fs in measured tests.
- Float I/O with double state: tolerances must allow for float quantization (~1e-5 absolute).
- Licence undecided (not a blocker).

Papers to cite: Zavalishin, *The Art of VA Filter Design* 2.1.0; Simper, *SvfLinearTrapOptimised2*.

## Ready for Proposal

Yes. The open point was delivery: two chained slices or a single PR.
