# Spec: plugin-filter

Capability: `plugin-filter` (new). RFC 2119 keywords.

## Purpose

The plugin is a playable, automatable filter.

## Requirements

### Requirement: PF-1 Permanent parameters

The plugin MUST expose exactly these, in this order. The `filter*` parameters keep `versionHint` 1; the `lfo*` parameters MUST use 2.

| ID | Range | Default |
|---|---|---|
| `filterCutoff` | 20-20000 Hz, exact logarithmic | 1000 |
| `filterResonance` | 0-1 linear, shown as percent | 0.0886 (Q 0.707) |
| `filterMode` | Low Pass, High Pass, Band Pass, Notch, Peak, All Pass | Low Pass |
| `lfo1Rate` | 0.01-50 Hz, exact logarithmic | 1 |
| `lfo1Shape` | Sine, Triangle, Saw Up, Saw Down, Square, Sample & Hold | Sine |
| `lfo1CutoffDepth` | -8 to +8 octaves, linear | 0 |
| `lfo1ResonanceDepth` | -1 to +1 linear, shown as percent | 0 |
| `lfo2Rate`, `lfo2Shape`, `lfo2CutoffDepth`, `lfo2ResonanceDepth` | as `lfo1*` | as `lfo1*` |

The `filterMode` and shape lists are frozen; each index MUST equal the `SvfMode` or `LfoShape` value.

#### Scenario: Layout
- GIVEN a new processor
- WHEN parameters are inspected
- THEN IDs, order, version hints, ranges, defaults and choices match the table
- AND normalised cutoff 0.5 is about 632.5 Hz

### Requirement: PF-2 Audio and layouts

Audio MUST be filtered per the current parameter values, as `filter-engine` defines. Only mono-to-mono and stereo-to-stereo layouts MUST be accepted. Added latency MUST be reported as zero.

#### Scenario: Parameters drive audio
- GIVEN non-default parameters, mono or stereo
- WHEN a block is processed, including one larger than prepared
- THEN output is bit-exact with the core engine

#### Scenario: Unsupported layouts
- WHEN mono-to-stereo, stereo-to-mono or surround is requested
- THEN it is rejected

### Requirement: PF-3 Reset and tail

Host reset MUST clear filter history. The reported tail MUST be 3 seconds.

#### Scenario: Reset
- GIVEN a ringing high-resonance filter
- WHEN reset is called and silence processed
- THEN output is silent
- AND the reported tail is 3.0

### Requirement: PF-4 Editor

The editor MUST offer a control for each of the eleven parameters (JUCE generic editor).

#### Scenario: Open and close
- WHEN the editor is created and destroyed
- THEN it is a generic parameter editor and nothing fails
