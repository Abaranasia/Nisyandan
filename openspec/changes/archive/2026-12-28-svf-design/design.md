# Design: SVF Design Maths and Analytic Response

## Technical Approach

Stateless `noexcept` free functions in `nisyandan_core`: declarations in one header, maths in a `.cpp`. `double` throughout, no allocation, no globals. Written from the maths (Zavalishin; Simper), test-first. Implements REQ-1 to REQ-9 of `specs/svf-design/spec.md`, which is normative for values and edge cases.

## Architecture Decisions

| Decision | Rejected | Rationale |
|---|---|---|
| Header + `.cpp` | Header-only | Not a hot path; keeps `tan`/`pow` out of callers |
| Store `g, k, m0..m2`, not `a1..a3` | Store all | `a1..a3` are derived, and must be recomputed while ramping |
| Expanded numerator (see Maths) | Literal `m0*(s^2+ks+1)+m1*s+m2` | Mix terms cancel exactly, so HP keeps precision near DC |
| One `prewarp(f, fs) = tan(pi*f/fs)` helper for `g` and `Omega` | Two expressions | `Omega` is 1 at `f == fc`, so the notch null is not limited by `tan` rounding |
| Invalid input gets a defined fallback | Assert, throw | Audio-thread safe; hosts can report a zero rate before prepare |
| Response takes `SvfCoeffs` | Take fc/res/mode | The chart draws exactly what the filter runs |

## Maths

Trapezoidal integration is the bilinear transform, so the digital response is the analog prototype at a warped frequency:

```
g = tan(pi*fc/fs)   k = 1/Q   Omega = tan(pi*f/fs)/g   s = j*Omega
H = [m0(s^2 + k*s + 1) + m1*s + m2] / (s^2 + k*s + 1)
N = (m0 + m2) - m0*Omega^2 + j*(m0*k + m1)*Omega
D = (1 - Omega)(1 + Omega) + j*k*Omega
```

| Mode | (m0, m1, m2) | DC | f = fc | Nyquist |
|---|---|---|---|---|
| LowPass | (0, 0, 1) | 1 | -jQ | 0 |
| HighPass | (1, -k, -1) | 0 | jQ | 1 |
| BandPass | (0, k, 0) | 0 | 1 | 0 |
| Notch | (1, -k, 0) | 1 | 0 | 1 |
| Peak (LP - HP) | (-1, k, 2) | 1 | -2jQ | -1 |
| Allpass | (1, -2k, 0) | 1 | -1 | 1 |

In general, DC is `m0 + m2` and Nyquist is `m0`.

## Interfaces / Contracts

`SvfDesign.h`, namespace `nisyandan`:

```cpp
enum class SvfMode { LowPass, HighPass, BandPass, Notch, Peak, Allpass };

struct SvfMix { double m0, m1, m2; };
struct SvfCoeffs { double g = 1.0, k = 2.0, m0 = 1.0, m1 = 0.0, m2 = 0.0; }; // default: H = 1

inline constexpr double kSvfMinCutoffHz = 5.0;
inline constexpr double kSvfMaxCutoffRatio = 0.49;          // of the sample rate
inline constexpr double kSvfFallbackSampleRate = 48000.0;
inline constexpr double kSvfMinK = 0.02, kSvfMaxK = 2.0;
inline constexpr double kSvfMagnitudeFloor = 1.0e-10;
inline constexpr double kSvfMagnitudeFloorDb = -200.0;

double clampCutoffHz(double cutoffHz, double sampleRate) noexcept;
double cutoffHzFromOctaves(double baseHz, double octOffset) noexcept; // no cutoff clamp
double resonanceToQ(double resonance) noexcept;                       // 0.5 * 50^clamp(res, 0, 1)
SvfMix svfMix(SvfMode mode, double k) noexcept;
SvfCoeffs makeSvfCoeffs(double cutoffHz, double resonance, SvfMode mode, double sampleRate) noexcept;

std::complex<double> svfResponse(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept;
double svfMagnitude(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept;
double svfMagnitudeDb(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept;
double svfPhase(const SvfCoeffs& c, double freqHz, double sampleRate) noexcept; // radians, (-pi, pi]
```

Note: `SvfCoeffs` has default member initialisers (still an aggregate in C++14+, so brace-init works as in REQ-1), and `SvfMix` is a public type returned by `svfMix`.

### Numeric robustness

The spec fixes the fallbacks. How they are met:

| Case | Mechanism |
|---|---|
| Invalid `fs` (valid = finite and `>= 1.0` Hz; else fallback 48000) | One private `effectiveSampleRate`, called by every function taking a rate |
| Cutoff clamp | Explicit NaN test, then `min(max(fc, 5), 0.49*fs)`. Not `std::clamp`, which is undefined when the bounds cross |
| `k` | Clamped to [0.02, 2] in `svfMix` and `makeSvfCoeffs` through one helper |
| `f <= 0`, NaN, `f >= fs/2` | Return `m0 + m2` or `m0` directly, never evaluating `tan(pi/2)` |
| Just below Nyquist | No special case: `tan` stays finite |
| `Omega > 1e100` (absurd `fs` or tiny hand-built `g`) | Return `m0`, the limit, before `Omega^2` can overflow |
| Non-finite result (e.g. NaN in `m0..m2`) | Final guard on every return path gives `(1, 0)` |
| Finite but extreme hand-built coefficients (e.g. `m0 = 1e308`, or tiny `g`) | The sums or `m0*Omega^2` can overflow, so the same catch-all guard returns `(1, 0)`. Not an error: a documented limit of hand-built input |
| Phase of exactly -1 | Add `0.0` to the imaginary part, so `-0.0` cannot yield -pi |
| dB | `!(mag > floor)` returns -200 exactly; this also catches NaN |

MSVC `/W4 /WX`: `pi` is a local constant (no `M_PI`); the mode `switch` lists every enumerator, with the LowPass return after it. No float enters this API, so callers narrow explicitly.

## Data Flow

```
base Hz + octaves -> cutoffHzFromOctaves -+
resonance, mode, fs ----------------------+-> makeSvfCoeffs -> SvfCoeffs -+-> SvfFilter (slice 2)
                                                                          +-> svfMagnitudeDb -> chart
```

- **SvfFilter**: the engine calls `makeSvfCoeffs` once per control-grid cell and passes the result to `setTarget`. The filter derives `a1..a3` and ramps all five fields linearly. Every mix is affine in `k`, so a same-mode ramp equals the mix of the interpolated `k` up to rounding; only mode changes differ. This refines the exploration's note.
- **Chart**: on the UI thread, build one `SvfCoeffs` from the published effective values, then evaluate one point per pixel column.

## File Changes

| File | Action | Description |
|---|---|---|
| `Source/core/include/nisyandan/SvfDesign.h` | Create | API above |
| `Source/core/src/SvfDesign.cpp` | Create | Implementation |
| `Source/core/CMakeLists.txt` | Modify | Add `src/SvfDesign.cpp` |
| `tests/test_svf_design.cpp` | Create | REQ-1 to REQ-7 |
| `tests/test_svf_response.cpp` | Create | REQ-8, REQ-9 and the local reference |
| `tests/CMakeLists.txt` | Modify | Add both test files to `nisyandan_tests` |

## Testing Strategy

Unit only. Scenarios, grids and tolerances come from the spec. The reference sits in the response test's anonymous namespace, with its own `g`, `k` and literal mix table so that it shares no production code:

```
D(z) = (1 + kg + g^2)z^2 + (2g^2 - 2)z + (1 - kg + g^2)
N(z) = m0*D(z) + m1*g(z^2 - 1) + m2*g^2(z + 1)^2       z = e^(j*2*pi*f/fs)
```

| Layer | What | Approach |
|---|---|---|
| Unit | Mappings, mixes, coefficients | Exact or 1e-12 relative, plus the invalid-input product |
| Unit | Response against reference | `abs(err) <= 1e-9 * max(1, abs(ref))`; track the worst error per case and assert once |
| Unit | DC, cutoff, Nyquist, clamps | Closed forms from the Maths table |
| Unit | Extra checks beyond the spec | LP + HP + BP = 1; at fc = fs/4 and Q = 0.5, LP magnitude is `cos^2(pi*f/fs)` |
| Unit | Extra guards | `Omega` overflow and NaN mix fields stay finite |

At resonance `abs(D(z))` is about `4*g^2*k`, so the reference loses precision at low cutoff. The spec grid's worst corner (fc 100 Hz, fs 96 kHz, Q 10) has an estimated worst-case error near 3e-10, inside 1e-9. Q = 25 there would reach about 7e-10, so add Q = 25 only from 1 kHz upward.

## Threat Matrix

N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout

No migration required. Nothing consumes the API yet.

## Line Forecast

| Part | Lines |
|---|---|
| Header / source | ~75 / ~130 |
| Design / response tests | ~170 / ~220 |
| CMake | ~7 |
| **Code total** | **~600** |
| SDD artifacts (proposal and exploration ~195, spec ~230, this ~165, tasks ~60 assumed) | ~650 |

Code alone fits the 800-line budget. With all artifacts in the same PR the total is about 1250; the docs-only commit is covered by the recorded size exception.

## Open Questions

- [x] Do SDD artifacts count toward the 800-line budget? Resolved by the user: two commits in one PR. The docs-only commit carries a recorded size exception; the budget applies to code and tests.
- [x] Subnormal sample rates: resolved in the spec. A valid rate is finite and `>= 1.0` Hz; anything else falls back to 48000, so `0.49 * fs` can no longer round to 0.
