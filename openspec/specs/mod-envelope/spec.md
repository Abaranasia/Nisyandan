# Spec: mod-envelope

Capability: `mod-envelope`. Namespace `nisyandan`, header-only `Source/core/include/nisyandan/Adsr.h`, types `Adsr` and `AdsrStage`. Keywords as in RFC 2119.

## Purpose

Real-time-safe, JUCE-free, deterministic control-rate ADSR producing a level in [0, 1].

## Conventions

`cr` is the control rate, `N = t * cr` for a segment time `t`, `S` the sustain level, `y` the level at segment start, `n` the advances since then. Models MUST NOT call `Adsr`; tolerance is 1e-6. "Exact" and "bit-exact" mean equal bit patterns, within one build.

## Requirements

### Requirement: ENV-1 API and build constraints

`Adsr` MUST provide `prepare(double)`, `reset()`, `setAttackSeconds`, `setDecaySeconds`, `setSustain`, `setReleaseSeconds` (each `double`), `gateOn()`, `gateOff()`, `float tick()`, `process(float*, int)`, `float value() const`, `double level() const` and `AdsrStage stage() const` (`Idle`, `Attack`, `Decay`, `Sustain`, `Release`). Members MUST be `noexcept`. The type MUST be trivially copyable, MUST NOT allocate, lock, log, throw or depend on JUCE, and MUST compile under `/W4 /WX`.

`tick()` MUST return the current level, then advance. `value()` MUST equal the next `tick()` without changing state. `level()` MUST return the current level in double precision without changing state, and `value()` MUST be that level converted to `float`. Exact arrival at 1, `S` (as sanitised) and 0 is judged on `level()`, because `value()` may round to the end level earlier.

#### Scenario: Static and purity checks
- GIVEN a running `Adsr`
- WHEN `level()` and `value()` are each read twice, then `tick()`; and traits are `static_assert`ed
- THEN repeated reads are bit-exact, `value()`, `float(level())` and `tick()` are bit-exact, and the constraints hold

### Requirement: ENV-2 Lifecycle and defaults

A fresh `Adsr` MUST behave as after `prepare(1500)`: A 0.01 s, D 0.2 s, S 0.5, R 0.3 s, idle at 0. `prepare` and `reset` MUST go to idle at 0 and keep settings. An unusable `cr` (non-finite or outside [1, 1e9]) MUST become 1500.

#### Scenario: Prepare and reset
- GIVEN custom settings and a mid-attack envelope
- WHEN `reset()` or `prepare` is called and the gate reopens
- THEN it starts idle at 0 and matches a fresh instance with those settings

### Requirement: ENV-3 Segments

With `e` = 0.5 (attack) or 0.001 (decay, release), a nonzero-time segment MUST follow:

| Segment | Level after `n` advances | Ends at |
|---|---|---|
| Attack | `1.5 - (1.5 - y) * 3^(-n/N)` | 1, to Decay |
| Decay | `T + (y - T) * (e/(1+e))^(n/N)`, `T = S - e` (`S + e` if rising) | `S`, to Sustain |
| Release | `-e + (y + e) * (e/(1+e))^(n/N)` | 0, to Idle |

The end level MUST be clamped and reached exactly, judged on `level()`. A segment time is a full-scale travel time; shorter moves finish sooner.

The ideal arrival is the real-valued `n` at which the model reaches the end level. The transition MUST happen on the first whole advance at or after it. Exception: if the ideal arrival is within 1e-3 of a whole number `m`, rounding decides, and the transition MAY happen on advance `m` or `m + 1`. Every comparison with the model MUST then restart the model from the actual transition tick. The exact-tick rule applies to segments of at most 6e7 ticks (60 s at 1 MHz); beyond that, rounding may move the arrival tick.

If decay starts with the level already equal to `S`, the stage MUST become `Sustain` on the next advance.

#### Scenario: Full cycle
- GIVEN nonzero A, D, R at `cr` in {1500, 1378.125}
- WHEN gated on, held, then gated off
- THEN every tick matches the model within tolerance and `level()` reaches 1, `S`, 0 exactly
- AND each transition is on the model's exact tick where the ideal arrival is not within 1e-3 of a whole number `m`
- AND otherwise it is on advance `m` or one tick late, with the model restarted from the actual transition tick

#### Scenario: Full-scale timing
- GIVEN attack from 0, decay with `S` = 0, release from 1
- WHEN each runs
- THEN it ends within one tick of `N`

### Requirement: ENV-4 Zero times

A segment with time 0 MUST reach its end level in one advance, however far. This level step is intended and exempt from every no-jump rule, including a sustain change with decay 0.

#### Scenario: All zero
- GIVEN A = D = R = 0, `S` = 0.3
- WHEN `gateOn()`, three ticks, `gateOff()`, two ticks
- THEN they return 0, 1, 0.3, then 0.3, 0

### Requirement: ENV-5 Gates

Gate calls MUST change the stage immediately and MUST NOT change the level. `gateOn()` MUST start attack from the current level in any stage. `gateOff()` MUST start release from the current level, and MUST do nothing when idle. A gate on and off with no tick between is not guaranteed to be heard.

#### Scenario: Retrigger and early release
- GIVEN an envelope in attack, decay, sustain or release
- WHEN `gateOn()` or `gateOff()` is called
- THEN `value()` is bit-exact unchanged and later ticks follow that segment from there

#### Scenario: Idle and lost pulse
- GIVEN an idle envelope
- WHEN `gateOff()`, or `gateOn()` then `gateOff()`, then ticks
- THEN output stays 0 and the stage ends `Idle`

### Requirement: ENV-6 Live edits

Setters MUST NOT change the level by themselves. A new time MUST apply from the current level at the next advance. A sustain change while sustaining MUST glide at the decay rate, up or down, per the decay model, with the stage remaining `Sustain`. A change during decay MUST retarget it.

#### Scenario: Edit mid-segment
- GIVEN each active stage with nonzero times
- WHEN its time or `S` is changed
- THEN `value()` is unchanged and later ticks match the model restarted from that level

#### Scenario: Sustain glide
- GIVEN sustaining at 0.5 with nonzero decay
- WHEN `S` becomes 0.9, later 0.2
- THEN `level()` glides monotonically and reaches each exactly, with `stage()` `Sustain` throughout

### Requirement: ENV-7 Sanitising

Times MUST be clamped to [0, 60] s and `S` to [0, 1]: NaN, negative and `-inf` become 0; `+inf` becomes the maximum. Output MUST always be finite and in [0, 1].

#### Scenario: Bad input
- GIVEN NaN, ±inf, -1, 1e308 for every setter and `prepare`
- WHEN gated and ticked
- THEN output is valid and, for setters, bit-exact with the clamped value

### Requirement: ENV-8 Block-size independence

`process(out, n)` MUST equal `n` calls to `tick()`; `out == nullptr` or `n <= 0` MUST do nothing.

#### Scenario: Arbitrary split
- GIVEN gate and setter calls at fixed absolute ticks
- WHEN rendered per tick and in chunks of 1, 7, 64, 512
- THEN outputs, final level and stage are bit-exact

## Out of scope

Plugin wiring, parameters, MIDI, mod matrix, depth, polarity, grid driver, envelope follower, delay/hold, looping, velocity, curve selection, tempo sync.
