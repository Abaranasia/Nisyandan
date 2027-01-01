# Spec: filter-modulation

Capability: `filter-modulation` (new). RFC 2119 keywords.

## Purpose

Two free-running LFOs modulate filter cutoff and resonance in the JUCE-free engine. "Modulating" applies per destination: cutoff (or resonance) is modulating while either of its two depths is non-zero or still gliding to zero. "Base" is the unmodulated setting.

## Requirements

### Requirement: FM-1 Sources and depths

The engine MUST provide two LFOs, each with rate, shape, cutoff depth (-8..+8 octaves) and resonance depth (-1..+1). With `v` the LFO output, effective cutoff MUST be `base * 2^(d1*v1 + d2*v2)` and resonance `base + r1*v1 + r2*v2`. Values MUST update once per 32-sample cell, with no smoothing of LFO outputs. Both LFOs MUST run even at zero depth. Sample & Hold sequences MUST differ between the LFOs. Modulation MUST NOT alter base values or plugin parameters.

#### Scenario: Trajectory
- GIVEN settled non-zero depths
- WHEN audio is processed
- THEN cell `n` after reset follows the formula, using the `n`th tick of an independent core LFO at `sampleRate / 32`

#### Scenario: Late depth
- GIVEN zero depths for some time
- WHEN a depth is raised
- THEN the LFO phase reflects all time since reset

#### Scenario: Parameters untouched
- GIVEN a modulating plugin
- WHEN blocks are processed
- THEN every parameter value is unchanged

### Requirement: FM-2 Limits and hostile input

Limits apply per destination. While cutoff modulation is active, effective cutoff MUST stay within 20..20000 Hz, further limited by the core sample-rate limit. While resonance modulation is active, resonance MUST stay within 0..1, applied to the sum. A destination that is not modulating MUST keep its unmodulated limits, even while the other one is modulating. Non-finite rates or depths MUST be rejected, keeping the last valid value; finite out-of-range ones MUST be clamped. Processing MUST stay real-time safe and JUCE-free.

#### Scenario: Extremes
- GIVEN maximum depths and rates, extreme bases, and NaN/Inf settings
- WHEN audio is processed at 8, 48 and 96 kHz
- THEN output is finite and effective values stay within limits

### Requirement: FM-3 Depth changes

Depth changes MUST glide (10 ms time constant). After all depths return to 0, effective values MUST return to exactly the base values and output MUST converge to the unmodulated reference.

#### Scenario: Back to zero
- GIVEN a modulating engine
- WHEN all depths are set to 0
- THEN within 500 ms effective cutoff equals base cutoff exactly
- AND later output matches the reference within `1e-5 * max(1, peak)`

### Requirement: FM-4 Reset and determinism

`prepare` and `reset` MUST restart both LFOs and their sequences. The first cell afterwards MUST use current bases, depths, rates and shapes immediately. Output MUST NOT depend on block size.

#### Scenario: Reset repeats
- GIVEN a used, modulating engine
- WHEN reset and fed the same input
- THEN output is bit-exact with a fresh engine, with no depth glide

#### Scenario: Block sizes
- GIVEN 44.1, 48 and 96 kHz, every shape, changes at identical grid-aligned samples
- WHEN processed in blocks of 1, 7, 512 and 4096
- THEN outputs are bit-exact

### Requirement: FM-5 Stepped shapes

Square and Sample & Hold steps MUST be ramped across one cell, not applied instantly.

#### Scenario: Step bound
- GIVEN a 1 kHz sine and Square cutoff modulation
- WHEN an LFO step occurs
- THEN the largest sample step does not exceed that of an instant coefficient switch
