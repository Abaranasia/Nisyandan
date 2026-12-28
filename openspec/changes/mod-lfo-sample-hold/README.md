# mod-lfo-sample-hold (seed, not yet proposed)

This folder is a seed for a future change, not an active change. There is no proposal, design or tasks yet.

Origin: `mod-lfo-core` shipped without sample-and-hold (S&H) and without the seed, by maintainer decision (size budget). `specs/mod-lfo/spec.md` here carries over the removed requirements (LFO-10, LFO-11 and the S&H scenarios of LFO-2, LFO-8, LFO-9, LFO-12, LFO-13) as a DRAFT.

State of the code left by `mod-lfo-core` (`Source/core/include/nisyandan/Lfo.h`): `LfoShape::SampleAndHold = 5` exists and evaluates as Sine; `setSeed(uint64_t)` stores a reserved seed (kept by `reset()` and `prepare()`) with no effect.

## Verified

Only the seed 0 first output `0xE220A8397B1DCDAF` was matched to the published SplitMix64 reference. The other hash vectors in the draft spec were computed with an independent Python implementation of the same algorithm, not matched to a published source. The mapping `v = (double)(hash >> 40) * 2^-23 - 1` is exact in float and never reaches +1.0f. The mapped floats have not been re-run against any `Lfo` code.

## Open questions inherited from the `mod-lfo-core` proposal

1. Should `retrigger()` replay the same S&H value on each note, or move to the next value? The core default was: move to the next cycle; `reset()` replays.
2. Does the `value()` contract ("equals the next `tick()`") still hold for S&H when the effective cycle changes with a phase offset or `retrigger()`? (`value()` already exists in core; check that the S&H index it uses matches the one the next `tick()` uses in those cases.)
3. Seed semantics: is any `uint64_t` valid including 0; does `setSeed` apply to the next evaluated value and keep phase and cycle (as drafted)?
4. Per-LFO seeds: equal seeds give equal sequences, so two LFOs (cutoff and resonance) must be seeded differently. Decide where that is enforced (caller, or derived per instance).

Also carry: with an offset, `retrigger()` can repeat the S&H value once, and `retrigger()` right after a tick that completed a cycle skips an index that was never heard; both are documented in the core header.
