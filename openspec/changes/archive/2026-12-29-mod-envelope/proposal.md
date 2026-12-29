# Proposal: Control-Rate ADSR Envelope Core

## Intent

The core has a filter and an LFO, but no gated modulator, so cutoff and resonance cannot follow a note. Add a deterministic ADSR on the same control grid as `Lfo`. It succeeds when segments match their closed form and output does not depend on block size.

## Scope

### In Scope
- Header-only `Adsr`: attack, decay, sustain, release; `gateOn()`, `gateOff()`, stage and level inspection
- Input sanitising, `ENV-n` tests written first, README lines

### Out of Scope
- Plugin wiring, parameters, MIDI, mod matrix, depth and polarity, grid driver
- Envelope follower and threshold gating
- Delay/hold stages, looping, velocity, selectable curves, tempo sync

## Capabilities

### New Capabilities
- `mod-envelope`: ADSR segments, gate behaviour, lifecycle, sanitising

### Modified Capabilities
None

## Approach

Conventions from `Lfo`: `prepare(controlRate)` with the 1500 Hz fallback, `reset`, `value`, `tick` (return, then advance), `process`; `double` state, `float` output, `noexcept`, trivially copyable.

Each segment solves `dy/dt = (T - y) / tau`. The target `T` lies `e` beyond the goal, in the direction of travel, so the level reaches the goal in finite time and is clamped exactly onto it. For a full-scale move of duration `t`: `tau = t / ln((1 + e) / e)`.

### Assumptions (automatic mode, not user-confirmed)

| # | Topic | Default |
|---|---|---|
| 1 | Rate | Control rate; gates take effect on ticks |
| 2 | Output | Unipolar [0, 1] |
| 3 | Curve | Fixed exponential. Attack `e = 0.5` (`tau = A / ln 3`, gently curved); decay/release `e = 0.001` (-60 dB) |
| 4 | Time meaning | Full-scale travel time; shorter moves finish sooner |
| 5 | Time range | 0 to 60 s; 0 completes in one tick |
| 6 | Retrigger | `gateOn()` always restarts attack from the current level; legato is the caller's choice |
| 7 | Gate off | Releases from the current level in any stage; no-op when idle |
| 8 | Live edits | Never jump the level; a sustain change glides at the decay rate |
| 9 | Defaults | A 10 ms, D 200 ms, S 0.5, R 300 ms |
| 10 | Bad input | NaN or negative becomes 0; `+inf` becomes the maximum |
| 11 | Lifecycle | `prepare` and `reset` go to idle at 0 and keep settings |

## Affected Areas

| Area | Impact | Description |
|---|---|---|
| `Source/core/include/nisyandan/Adsr.h` | New | Envelope |
| `tests/test_adsr.cpp` | New | Tests |
| `tests/CMakeLists.txt` | Modified | Register tests |
| `README.md` | Modified | Status, core contents |

## Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Gate on and off between two ticks is lost | Med | Document; the future gate source must hold one tick |
| Curve feels wrong by ear | Med | Constants isolated; tune before parameters ship |
| README conflict with unmerged `feat/mod-lfo-sample-hold` | Med | Small edits; rebase |

## Rollback Plan

Revert the PR. It is additive: no callers, parameters or saved state.

## Dependencies

None.

## Success Criteria

- [ ] Segments match an independent closed-form model; full-scale times are accurate within one tick
- [ ] Peak, sustain and idle levels are reached exactly
- [ ] Retrigger, early release and live edits cause no level jump
- [ ] `process` is bit-exact for any split
- [ ] Output is finite and in [0, 1] for all inputs
- [ ] No JUCE, allocation or `/W4 /WX` warnings
