# Spec: filter-engine

Capability: `filter-engine` (new). JUCE-free `FilterEngine` driving the SVF. RFC 2119 keywords.

## Purpose

Block-size independent, smoothed, real-time-safe control of the filter.

## Requirements

"Reference" means an `SvfFilter` with constant `makeSvfCoeffs` of the same parameters.

### Requirement: FE-1 Real-time safety and channels

The engine MUST be JUCE-free, and processing MUST NOT allocate, lock, log or throw. It MUST process one or two channels of any length, including longer than the prepared block. Empty or null arguments MUST be a safe no-op. Output MUST stay finite for any input or parameter value.

#### Scenario: Hostile input
- GIVEN NaN/Inf samples, NaN or out-of-range parameters and random automation
- WHEN blocks of 0, 1 and 8192 samples are processed, mono and stereo
- THEN every output is finite

### Requirement: FE-2 Snap on first block

The first processed block after `prepare` or `reset` MUST use the current parameters immediately, with no glide or mode ramp. `reset` MUST clear all signal history and control timing. Equality with the constant-coefficient reference applies only at zero modulation depth (see `filter-modulation`).

#### Scenario: Fresh or reset engine
- GIVEN non-default parameters and zero depths on a prepared, or used then reset, engine
- WHEN noise is processed
- THEN output is bit-exact with the reference

### Requirement: FE-3 Smoothed control on a fixed grid

Parameter updates MUST take effect on a 32-sample grid carried across blocks. Cutoff MUST glide in octaves and resonance linearly, monotonically, settling within 500 ms. These glides apply to base values; equality with the constant-coefficient reference applies only at zero modulation depth.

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

### Requirement: FE-4 Mode change ramp

A mode change MUST crossfade without a click over about 5 ms. The bound of 4 to 10 ms applies to each crossfade. A change requested during a crossfade MAY queue until it ends, and MUST then finish within two crossfades of the request (about 11 ms). Cutoff and resonance changes made during it MUST keep taking effect: they MUST NOT freeze until the ramp ends and then jump. The last requested mode MUST win.

#### Scenario: Click bound
- GIVEN a settled 1 kHz sine (amplitude 0.5, 48 kHz), cutoff 1000 Hz
- WHEN mode changes Low Pass to High Pass
- THEN the largest sample step is <= 0.15 and <= half that of an instant switch

#### Scenario: Automation during a mode change
- GIVEN two runs starting the same mode change
- WHEN one also moves cutoff at the next grid boundary
- THEN their outputs differ within the next 2 ms
- AND the moving run has no sample-step jump at ramp end

#### Scenario: Rapid switching
- GIVEN mode changes every 32 samples
- WHEN switching stops
- THEN output stayed finite and settles to the last mode's reference
