# Proposal: Plugin LFO Wiring

Slice 1 of 2; `plugin-env-wiring` follows.

## Intent

The filter only moves through host automation; the tested core `Lfo` is unreachable. Add two free-running LFOs on cutoff and resonance, leaving existing sessions unchanged.

## Scope

### In Scope
- JUCE-free modulation class, used by `FilterEngine`
- Eight permanent parameters (N = 1, 2), appended, `versionHint` 2:

| ID | Range | Default |
|---|---|---|
| `lfoNRate` | 0.01 to 50 Hz, log | 1 |
| `lfoNShape` | Sine, Triangle, Saw Up, Saw Down, Square, Sample & Hold | Sine |
| `lfoNCutoffDepth` | -8 to +8 octaves | 0 |
| `lfoNResonanceDepth` | -1 to +1, shown as percent | 0 |

- State schema 3, v3 golden blob
- README and `openspec/config.yaml` status

### Out of Scope
- Envelope (next slice), MIDI
- Mod matrix, tempo sync, retrigger, pulse width, phase offset
- Custom UI, bypass

## Capabilities

### New Capabilities
- `filter-modulation`: LFO sources, depths, limits, reset, determinism

### Modified Capabilities
- `filter-engine`: modulated control, zero-depth equivalence
- `plugin-filter`: parameters (PF-1), editor (PF-4)
- `plugin-state`: schema 3, migration, goldens (PS-1, PS-2)

## Approach

- `FilterEngine` owns the class and ticks it once per 32-sample cell.
- Cell order: smooth base, tick, add offsets (octaves, linear resonance), clamp, design.
- Smooth depths (10 ms), not LFO outputs; LFOs run even at depth 0.
- All depths settled at 0: keep today's exact path.
- Limit modulated cutoff to 20..20000 Hz (and the core sample-rate limit), resonance to 0..1.
- Fixed, distinct Sample & Hold seeds.
- Never write modulated values back to parameters.
- v2 to v3 needs no data step; missing parameters take defaults.

## Affected Areas

| Area | Impact | Description |
|---|---|---|
| `Source/core/` | New/Modified | Modulation class, `FilterEngine` |
| `Source/plugin/` | Modified | Layout, atomics, schema |
| `tests/` | New/Modified | Core, plugin, golden |

## Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Permanent IDs and ranges | Med | Layout test |
| Square/S&H clicks | Med | One-cell ramp; step test |
| Loud resonance sweeps | Med | Bounded tests; document |
| Renders not song-locked | High | Document; sync later |
| Over 800 lines (forecast 500-750) | Med | Re-forecast in tasks |

## Rollback Plan

Revert the PR. Unreleased; schema 2 builds load v3 states best-effort, ignoring LFO values.

## Dependencies

- None

## Success Criteria

- [ ] Zero depths: bit-identical to current output
- [ ] Modulated output bit-exact for blocks 1/7/512/4096 at 44.1/48/96 kHz
- [ ] Extreme settings stay finite and within limits
- [ ] v1, v2, v3 goldens load; v1/v2 depths are 0
- [ ] Core and plugin suites pass; core stays JUCE-free
