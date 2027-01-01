# Proposal: Plugin Filter Wiring

## Intent

The plugin passes audio through; its tested filter core is unreachable. Make it a playable, automatable, recallable filter, and fix the permanent parameter contract that modulation will build on.

## Scope

### In Scope
- Three parameters, `versionHint` 1:

| ID | Range | Default |
|---|---|---|
| `filterCutoff` | 20-20000 Hz, exact log | 1000 |
| `filterResonance` | 0-1 linear, shown as percent | 0.0886 (Q 0.707) |
| `filterMode` | Low Pass, High Pass, Band Pass, Notch, Peak, All Pass; index = `SvfMode`; frozen list | Low Pass |

- JUCE-free `FilterEngine`
- Mono and stereo, `reset()`, tail of about 3 s
- State schema 2, v1->v2 migration, v1/v2 golden blobs
- `juce::GenericAudioProcessorEditor`
- Build guard against fast-math and floating-point contraction

### Out of Scope
- Output gain, slope, modulation, custom UI, mono-to-stereo
- Bypass parameter: later, but **before first release**
- pluginval, CI

## Capabilities

### New Capabilities
- `filter-engine`: grid, smoothing, mode ramp, lifecycle
- `plugin-filter`: parameters, layouts, audio, tail, editor
- `plugin-state`: schema, migration, goldens, hostile input
- `core-fp-guard`: required floating-point semantics

### Modified Capabilities
None.

## Approach

- The adapter reads atomics once per block and calls the engine.
- The engine carries a 32-sample grid across blocks: smooth log2(cutoff) and resonance, design once per cell, ramp with `SvfFilter::setTarget`.
- Mode changes ramp over about 5 ms.
- The first block after prepare or reset snaps.
- Rejected: `juce::SmoothedValue` in the adapter; not testable without JUCE, and modulation would redo it.
- Capture the v1 blob from the current build **before** adding parameters.

## Affected Areas

| Area | Impact |
|---|---|
| `Source/core/**/FilterEngine.*` | New |
| `Source/plugin/{ParameterLayout,PluginProcessor}.*` | Modified |
| `Source/plugin/PluginEditor.*` | Removed |
| `tests/`, `tests/plugin/` | New/Modified; pass-through tests replaced |
| CMake files, `.gitattributes`, `README.md` | Modified |

## Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Exceeds 800 lines | High | See forecast; stop and ask |
| Loud resonance (LP/HP +28 dB, Peak +34 dB) | High | Document in README |
| Cutoff moves during a mode ramp | Med | Design defines retargeting; test it |
| Guard misses header-only code compiled in plugin or tests | Med | Cover every consumer |
| v1 sessions change from pass-through to low-pass | Certain | Accepted: v1 unreleased |

## Rollback Plan

Revert the PR; pass-through returns. Before release only: schema 2 states then load best-effort. After release, IDs cannot be withdrawn.

## Dependencies

None new.

## Success Criteria

- [ ] Settled engine output matches `SvfFilter`
- [ ] Constant-parameter output is bit-exact for blocks 1/7/512/4096 at 44.1/48/96 kHz
- [ ] Automation and mode switches stay finite and within a click bound
- [ ] Both goldens load the expected values
- [ ] Fast-math builds fail
- [ ] Manual host check: controls, automation, recall

## Forecast

Exploration itemised 815 lines, without a guard line. If tests (470) overshoot by the 65% seen before: about 1,120. Decision needed before apply: Yes.
