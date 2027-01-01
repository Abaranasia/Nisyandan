# Proposal: LFO Sample-and-Hold and Seed

## Intent

`LfoShape::SampleAndHold` outputs a sine and `setSeed` does nothing. Implement both before the plugin exposes LFO shapes. Success: stepped random modulation, reproducible from seed and cycle.

## Scope

### In Scope
- S&H output from `(seed, effective cycle)`; working seed
- Tests first; replace the reserved-as-Sine test
- Main spec, header comments and README no longer say "reserved"

### Out of Scope
- Plugin, parameters, UI, matrix, driver
- Smoothed random, tempo sync, cycle setter, automatic seeding
- API changes; other shapes' output

## Capabilities

### New Capabilities
None.

### Modified Capabilities
- `mod-lfo`:
  - LFO-10, LFO-11: reserved stubs become requirements
  - LFO-1, 2, 5, 8, 9, 12, 13: add S&H and seed behaviour, keep existing scenarios
  - Scope, Purpose, Conventions, Reserved, Test files, Out of scope: remove deferral text

## Approach

- `value()` also derives the effective cycle: `cycle + 1` when `phase + offset >= 1`, else `cycle`.
- Counter-form SplitMix64 (Steele, Lea, Flood, 2014), implemented from the published algorithm; no third-party code.
- Top 24 hash bits map to [-1, 1 - 2^-23], exact in float.
- No new state: S&H stays recomputable and independent of block size. A stateful generator would depend on call history.

## Assumptions (automatic mode, not put to the user)

1. `retrigger()` moves to the next cycle; `reset()` and `prepare()` replay from cycle 0. Documented: with an offset one value can repeat; right after a completed cycle an unheard one is skipped.
2. `value()` equals the next `tick()`: `tick()` returns `value()`, so both use the same index.
3. Any `uint64_t` seed is valid, including 0. `setSeed` applies to the next evaluated value, even mid-hold, keeping phase and cycle.
4. The caller gives each LFO a distinct seed; defaults are equal.

## Affected Areas

| Area | Impact |
|---|---|
| `Source/core/include/nisyandan/Lfo.h` | Modified |
| `tests/test_lfo.cpp` | Modified |
| `openspec/specs/mod-lfo/spec.md` | Modified at archive |
| `README.md` | Modified |

## Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Seeds differing by a small multiple of the SplitMix64 increment give the same sequence, shifted | Low | Document; small distinct integers are safe |
| Draft says different seeds MUST differ; 24-bit values can coincide | Med | Spec requires it only for tested seeds |
| Draft is not a proper delta; merging could drop scenarios | Med | Spec phase rewrites it with full MODIFIED blocks |
| Only the first seed 0 hash was matched to a published source | Low | Check vectors against a sequential test model |

## Rollback Plan

Revert the PR: S&H returns to Sine. No callers, parameters or saved state.

## Dependencies

None; `mod-lfo-core` is on `main`.

## Success Criteria

- [ ] S&H matches the vectors and sequential model bit-exactly, including wrap, offset, `retrigger()` and extreme seeds
- [ ] Value holds for each effective cycle; any `process` split is bit-exact
- [ ] Seed survives `reset()` and `prepare()`
- [ ] Existing tests for other shapes pass unchanged
- [ ] Debug and Release pass without warnings; `core_links_no_juce` passes
