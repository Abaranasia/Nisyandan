# Delta for plugin-filter

## MODIFIED Requirements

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
(Previously: only the three `filter*` parameters.)

#### Scenario: Layout
- GIVEN a new processor
- WHEN parameters are inspected
- THEN IDs, order, version hints, ranges, defaults and choices match the table
- AND normalised cutoff 0.5 is about 632.5 Hz

### Requirement: PF-4 Editor

The editor MUST offer a control for each of the eleven parameters (JUCE generic editor).
(Previously: three parameters.)

#### Scenario: Open and close
- WHEN the editor is created and destroyed
- THEN it is a generic parameter editor and nothing fails
