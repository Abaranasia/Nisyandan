# Delta for filter-engine

## MODIFIED Requirements

### Requirement: FE-2 Snap on first block

The first processed block after `prepare` or `reset` MUST use the current parameters immediately, with no glide or mode ramp. `reset` MUST clear all signal history and control timing. Equality with the constant-coefficient reference applies only at zero modulation depth (see `filter-modulation`).
(Previously: the reference applied unconditionally.)

#### Scenario: Fresh or reset engine
- GIVEN non-default parameters and zero depths on a prepared, or used then reset, engine
- WHEN noise is processed
- THEN output is bit-exact with the reference

### Requirement: FE-3 Smoothed control on a fixed grid

Parameter updates MUST take effect on a 32-sample grid carried across blocks. Cutoff MUST glide in octaves and resonance linearly, monotonically, settling within 500 ms. These glides apply to base values; equality with the constant-coefficient reference applies only at zero modulation depth.
(Previously: no modulation existed, so the rules covered all control.)

#### Scenario: Block-size independence
- GIVEN 44.1, 48 and 96 kHz, with constant parameters or changes at the same grid-aligned samples
- WHEN processed in blocks of 1, 7, 512 and 4096
- THEN outputs are bit-exact

#### Scenario: Octave glide
- GIVEN settled zero-depth engines at 100 Hz and 6400 Hz
- WHEN each is set to the other value
- THEN at equal elapsed times their effective log2 cutoffs sum to log2(100) + log2(6400)

#### Scenario: Settled response
- GIVEN zero depths and a parameter change followed by 500 ms of noise
- WHEN later output is compared with the reference
- THEN they match within `1e-5 * max(1, peak)`
