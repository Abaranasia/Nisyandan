# Proposal: SVF Design Maths and Analytic Response

## Intent

The core has no filter maths. The audio filter and the response chart need the same coefficients and curve, so define them once, tested before any audio code depends on them.

## Scope

### In Scope
- `SvfMode`, `SvfCoeffs{g,k,m0,m1,m2}`, `svfMix`, `makeSvfCoeffs`
- Cutoff clamp `[5 Hz, 0.49 fs]`, octave mapping, resonance-to-Q mapping
- `svfResponse` (complex) with magnitude, dB and phase wrappers
- Tests against an independent z-domain reference

### Out of Scope
- **Planned next change, `svf-filter`**: `SvfFilter.h` per-sample processing (ramp, stereo, guards, bit-exact and stability tests)
- LFO, envelope, matrix, UI, plugin wiring

## Capabilities

### New Capabilities
- `svf-design`: parameter mappings, coefficients, mode mixes, analytic response

### Modified Capabilities
None

## Approach

Pure functions in a `.cpp`, exploration approach 1. `g = tan(pi*fc/fs)`, `k = 1/Q`.

| Mode | (m0, m1, m2) |
|---|---|
| LowPass | (0, 0, 1) |
| BandPass | (0, k, 0) |
| HighPass | (1, -k, -1) |
| Notch | (1, -k, 0) |
| Peak | (-1, k, 2) |
| Allpass | (1, -2k, 0) |

Decisions:
- **Peak = LP - HP**: +1 at DC, -1 at Nyquist, so lows keep their polarity. Same magnitude as the exploration's HP - LP; `2/k` at cutoff.
- **BandPass = unity peak**: gain 1 at cutoff for any Q, avoiding level jumps between modes.
- **Q = 0.5 * 50^res**, `res` clamped to 0..1: Q 0.5 to 25. The `k >= 0.02` floor is a safety net this mapping never reaches.

Sources: Zavalishin, *The Art of VA Filter Design*; Simper, *SvfLinearTrapOptimised2*. No third-party code.

## Affected Areas

| Area | Impact |
|---|---|
| `Source/core/include/nisyandan/SvfDesign.h` | New |
| `Source/core/src/SvfDesign.cpp` | New |
| `Source/core/CMakeLists.txt` | Modified |
| `tests/test_svf_design.cpp`, `tests/test_svf_response.cpp` | New |
| `tests/CMakeLists.txt` | Modified |

## Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Reference loses precision at very low cutoff | Med | Compare from 100 Hz; closed-form checks at the clamp |
| Notch null gives -inf dB | High | Spec defines a finite dB floor |
| Invalid sample rate or non-finite input | Low | Spec defines behaviour |

## Rollback Plan

Revert the PR. Nothing consumes the API; no parameters or saved state change.

## Dependencies

None.

## Success Criteria

- [ ] All modes match the reference within 1e-9 (relative above unity, absolute below) at 44.1/48/96 kHz
- [ ] DC, cutoff and Nyquist values match closed forms
- [ ] Mapping endpoints and clamps tested
- [ ] Core suite passes, including `core_links_no_juce`, without warnings

## Review Workload Forecast

- Code and tests: ~600 lines (commit 2); SDD artifacts: ~650 lines (commit 1, docs-only, already committed)
- Whole PR ~1250 lines; against the 800-line review budget only code and tests count (~75% of it)
- 800-line budget risk: Medium for code and tests, size exception recorded for the docs-only commit
- Chained PRs needed: No. Delivery: one PR, two commits (docs-only, then code and tests)
- Decision needed before apply: No (resolved by the user: two commits, one PR)

> **Correction (2026-12-28):** the code + tests estimates above (~450-470, ~600 lines, ~780 worst case) are superseded. Actual changed lines for code, tests, README and CMake were 818 (804 in the four new source and test files). A recorded size exception was accepted by the user on 2026-12-28.
